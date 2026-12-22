#include "features/silencer.h"

#include <algorithm>

#include "core/as_user.h"
#include "core/log.h"
#include "core/tr.h"

namespace soundhud {

namespace {

constexpr wchar_t kVolume = 0xE767, kSilent = 0xE992;  // Segoe Fluent Icons
constexpr wchar_t kSection[] = L"solo";   // in state.json: what both owe
constexpr wchar_t kGroups[] = L"ab";      // in settings.json

// How long exiting may take to give the sound back. It takes a few milliseconds unless the audio service
// hangs, and then the next start does it.
constexpr DWORD kExitMs = 2000;

// " mute Music (12), Chat (34)"
std::wstring Summary(const std::vector<audio::Change>& changes, const std::vector<audio::Session>& sessions) {
    std::wstring mute, unmute;
    for (const audio::Change& c : changes)
        for (const audio::Session& s : sessions)
            if (s.instance == c.instance) {
                std::wstring& to = *c.muted ? mute : unmute;
                to += (to.empty() ? L" " : L", ") + s.name + L" (" + std::to_wstring(s.pid) + L")";
            }
    return (mute.empty() ? L"" : L" mute" + mute) + (unmute.empty() ? L"" : L" unmute" + unmute);
}

// "Music, Chat"
std::wstring Together(const std::vector<std::wstring>& names) {
    std::wstring out;
    for (const std::wstring& name : names) out += (out.empty() ? L"" : Tr(Str::ListSeparator)) + name;
    return out;
}

// Several programs as one, for who shows whom something is for: the process that answers for the first of them, all their
// names, and the executable if there is only one. None if none of them uses audio.
template <typename Which>
std::optional<audio::Target> Standing(const std::vector<audio::Session>& sessions, Which which) {
    std::optional<audio::Target> out;
    std::vector<std::wstring> programs, names;
    for (const audio::Session& s : sessions) {
        if (!which(s)) continue;
        if (!out) out = audio::Target{s.owner, s.ownerPath, {}};
        if (std::find(programs.begin(), programs.end(), s.program) != programs.end()) continue;
        programs.push_back(s.program);
        names.push_back(s.name);
    }
    if (!out) return out;
    if (programs.size() > 1) out->path.clear();
    out->name = Together(names);
    return out;
}

}  // namespace

Silencer::Silencer(Services& services, std::shared_ptr<audio::Sessions> sessions, std::function<bool(const std::wstring&)> exists)
    : services_(services), sessions_(std::move(sessions)) {
    solo_->SetControl(this);
    ab_->SetControl(this);
    rules_.SetGroups(AbGroups::Read(services_.settings.Root()[kGroups]));
    Tell();
    if (!services_.state.Root().Find(kSection)) return;
    rules_.Load(services_.state.Root()[kSection], exists ? exists : as_user::MayExist);
    Store();  // without what Load dropped
    if (!rules_.Owes()) return;
    Log(L"solo: %zu sessions are still to be put back from an earlier run", rules_.Records());
    Listen();
}

Silencer::~Silencer() {
    alive_.reset();
    targetEnd_.reset();
    groupEnds_.clear();
    rules_.EndAb();
    rules_.Stop();
    solo_->SetControl(nullptr);
    ab_->SetControl(nullptr);
    Tell();
    std::vector<audio::Change> changes;
    while (rules_.Owes()) {
        const std::optional<audio::Listing> now = sessions_->ApplyAndWait(std::move(changes), kExitMs);
        if (!now) {
            Log(L"solo: the audio service does not answer; the sound is restored at the next start");
            break;
        }
        changes = rules_.Step(now->sessions);
        if (changes.empty()) break;  // done, or what is left is not running
    }
    Store();
}

// ---------------------------------------------------------------- Solo

void Silencer::ToggleSolo(HWND foreground) {
    if (rules_.On() || startingSolo_) {
        End(foreground, Tr(Str::SoloOff));
        return;
    }
    Ask(startingSolo_, foreground, [this, foreground](const audio::Listing& l) {
        if (l.front) {
            Begin(foreground, l, l.front, {});
            return;
        }
        Log(L"solo: no program in front (%ls)", DescribeWindow(foreground).c_str());
        services_.notices.Show({Tr(Str::NoAppInFront), {}, {}, kSilent, ui::Notice::Tone::Quiet, foreground});
        Act(l);
    });
}

void Silencer::Start(const std::wstring& program, HWND window) {
    Ask(startingSolo_, nullptr, [this, program, window](const audio::Listing& l) {
        for (const audio::Program& p : l.programs)
            if (p.key == program) {
                Begin(window, l, {p.pid, p.path, p.name}, program);
                return;
            }
        Act(l);
    });
}
void Silencer::End(HWND window) { End(window, Tr(Str::SoloOff)); }

// Goes on with a list from now, unless the same is ended or asked for again before that. `waiting` is the member that
// tells.
void Silencer::Ask(int& waiting, HWND window, std::function<void(const audio::Listing&)> begin) {
    waiting = ++requests_;
    // Subscribed first, so that nothing that starts to play from here on is missed.
    Listen();
    sessions_->Read(window, Alive([&waiting, begin = std::move(begin), request = waiting](const audio::Listing& l) {
        if (request != waiting) return;
        waiting = 0;
        begin(l);
    }));
}

void Silencer::Listen() {
    if (!listening_) listening_ = sessions_->Subscribe(Alive([this](const audio::Listing& l) {
        if (Act(l)) WatchGroup(l);
    }));
}

// For `target`, or for all of `program` if that is given. Solo may be on for somebody else.
void Silencer::Begin(HWND window, const audio::Listing& l, const audio::Target& target, const std::wstring& program) {
    audio::Target whom = target;
    bool forGroup = false;
    if (rules_.Active()) {
        std::wstring key = program;
        for (const size_t i : audio::SessionsOf(target, l.sessions))
            if (key.empty()) key = l.sessions[i].program;
        const std::optional<AbGroup> group = rules_.Groups().Of(key.empty() ? target.path : key);
        // Whoever asks for Solo for somebody who is silent wants to hear them.
        if (group && group != rules_.Active()) return GoOver(*group, true, window, l);
        forGroup = group.has_value();
        if (forGroup) whom = Standing(l.sessions, [this](const audio::Session& s) { return rules_.OfTheGroup(s); }).value_or(target);
    }
    const bool was = rules_.On();
    if (forGroup) rules_.StartForGroup(whom);
    else rules_.Start(whom, program);
    news_ = Fmt(L" on for %ls (pid %u);", whom.path.empty() ? whom.name.c_str() : whom.path.c_str(), whom.pid);
    const bool started = Act(l, [this] {
        rules_.Stop();  // forgets the new records: those sessions can all be heard
        news_ = L" not started, because state.json could not be written;";
    });
    if (started) {
        if (forGroup) targetEnd_.reset();
        else WatchTarget();
        WatchGroup(l);
        services_.notices.Show({.title = whom.name,
                                .text = Tr(Str::Solo),
                                .iconPath = whom.path,
                                .tone = ui::Notice::Tone::Plain,
                                .window = window,
                                .iconText = kSoloIcon});
    } else {
        // Without a record of what to restore, a crash would leave every program silent.
        targetEnd_.reset();
        services_.notices.Show({whom.name, Tr(Str::CouldNotTurnOnSolo), whom.path, kSilent, ui::Notice::Tone::Quiet, window});
        if (!was) return;
    }
    services_.sectorsChanged();
    Tell();
}

void Silencer::End(HWND window, const std::wstring& text) {
    startingSolo_ = 0;
    targetEnd_.reset();
    const audio::Target target = rules_.Target();
    const bool wasOn = rules_.On();
    rules_.Stop();
    if (!rules_.Active()) groupEnds_.clear();
    // A list from now: the last one we had may be from before the latest mutes.
    sessions_->Read(nullptr, Alive([this](const audio::Listing& l) { Act(l); }));
    if (!wasOn) return;
    services_.notices.Show({target.name, text, target.path, kVolume, ui::Notice::Tone::Plain, window});
    services_.sectorsChanged();
    news_ = L" off;";
    Tell();
}

void Silencer::WatchTarget() {
    targetEnd_.reset();
    if (!rules_.Target().pid) return;  // the system sounds
    targetEnd_ = sessions_->WhenProcessEnds(rules_.Target().pid, [this] {
        // The program may have another window, or have started itself again.
        sessions_->Read(nullptr, Alive([this](const audio::Listing& l) {
            if (!rules_.On() || rules_.ForGroup()) return;
            if (rules_.GoOnWithAnother(l.sessions)) {
                WatchTarget();
                Tell();
            } else {
                End(nullptr, Tr(Str::ClosedSoloOff));
            }
        }));
    });
}

// ---------------------------------------------------------------- A/B

void Silencer::SwitchTo(AbGroup group, HWND window) {
    if (rules_.Active()) {
        if (group != *rules_.Active()) GoOver(group, false, window, last_);
        return;
    }
    if (!rules_.Groups().Complete()) return;  // there is nothing to switch between
    Ask(startingAb_, nullptr, [this, group, window](const audio::Listing& l) { GoOver(group, false, window, l); });
    next_ = Other(group);  // whoever asks again before there is an answer means that one
    Tell();
}

// This group is heard and the other one silent, whichever was before; with Solo, or with Solo if that is on already.
void Silencer::GoOver(AbGroup group, bool solo, HWND window, const audio::Listing& l) {
    const std::optional<audio::Target> whom =
        Standing(l.sessions, [&](const audio::Session& s) { return rules_.Groups().Of(s.program) == group; });
    const auto failed = [&](const std::wstring& title, const std::wstring& text) {
        services_.notices.Show(
            {.title = title, .text = text, .tone = ui::Notice::Tone::Quiet, .window = window, .iconText = LetterOf(group)});
        if (!rules_.Active()) next_ = group;
        Tell();
    };
    if (!whom) {
        std::vector<std::wstring> names;
        for (const AbApp& app : rules_.Groups().Apps(group)) names.push_back(app.name);
        Log(L"solo: A/B stays as it is, nobody in %ls uses audio", LetterOf(group));
        failed(Together(names), Tr(Str::NotUsingAudio));
        Act(l);
        return;
    }
    const SoloRules before = rules_;
    solo |= rules_.On();
    rules_.SwitchTo(group);
    if (solo) rules_.StartForGroup(*whom);
    news_ = Fmt(L" A/B: %ls (%ls) is heard%ls;", LetterOf(group), whom->name.c_str(), solo ? L", and nobody else" : L"");
    if (!Act(l, [&] {
            rules_ = before;
            news_ = L" A/B stays as it is, because state.json could not be written;";
        }))
        return failed(whom->name, Tr(Str::CouldNotSwitch));
    // Everybody is as they are to be. What follows is for those who look.
    next_ = Other(group);
    if (solo) targetEnd_.reset();
    groupEnds_.clear();
    WatchGroup(last_);
    services_.notices.Show({.title = whom->name, .text = solo ? Tr(Str::Solo) : L"", .window = window, .iconText = LetterOf(group)});
    services_.sectorsChanged();
    Tell();
}

void Silencer::TurnOff(HWND window) { EndAb(window, Tr(Str::Ab), Tr(Str::TurnedOff)); }

void Silencer::EndAb(HWND window, const std::wstring& title, const std::wstring& text) {
    if (!rules_.Active()) return;
    next_ = Other(*rules_.Active());
    rules_.EndAb();
    news_ = L" A/B off;";
    Act(last_);
    last_ = {};
    if (!rules_.ForGroup()) groupEnds_.clear();
    services_.notices.Show({.title = title, .text = text, .glyph = kVolume, .window = window});
    services_.sectorsChanged();
    Tell();
}

void Silencer::Put(const AbApp& app, std::optional<AbGroup> group) {
    AbGroups groups = rules_.Groups();
    if (!groups.Put(app, group)) return;
    groups.Write(&services_.settings.Section(kGroups));
    services_.settings.SaveSoon();
    rules_.SetGroups(std::move(groups));
    if (rules_.Active()) {
        const bool heard = std::any_of(last_.sessions.begin(), last_.sessions.end(), [this](const audio::Session& s) { return rules_.OfTheGroup(s); });
        if (!rules_.Groups().Complete() || !heard) return EndAb(nullptr, Tr(Str::Ab), Tr(Str::TurnedOff));
        Act(last_);
        groupEnds_.clear();
        WatchGroup(last_);
    }
    services_.sectorsChanged();
    Tell();
}

// A/B is on for as long as somebody in the group that is heard runs, whether they have a session at the moment or not.
// The same for Solo that has gone on for a group.
void Silencer::WatchGroup(const audio::Listing& l) {
    if (!rules_.Active() && !rules_.ForGroup()) return;
    const std::optional<audio::Target> whom = Standing(l.sessions, [this](const audio::Session& s) { return rules_.OfTheGroup(s); });
    if (!whom) return;
    heard_ = whom->name;
    for (const audio::Session& s : l.sessions)
        if (s.owner && rules_.OfTheGroup(s) && !groupEnds_.count(s.owner))
            groupEnds_[s.owner] = sessions_->WhenProcessEnds(s.owner, [this, pid = s.owner] { GroupProcessEnded(pid); });
    if (!rules_.ForGroup()) return;
    rules_.SetTarget(*whom);
    Tell();
}

void Silencer::GroupProcessEnded(DWORD pid) {
    // Another process of the same program may play, or it may have started itself again.
    sessions_->Read(nullptr, Alive([this, pid](const audio::Listing& l) {
        if (!groupEnds_.erase(pid) || !groupEnds_.empty()) return;
        for (const audio::Session& s : l.sessions)
            if (rules_.OfTheGroup(s) && s.owner != pid) return;
        NobodyLeft();
    }));
}

void Silencer::NobodyLeft() {
    if (!rules_.Active()) return End(nullptr, Tr(Str::ClosedSoloOff));
    if (rules_.ForGroup()) rules_.Stop();
    EndAb(nullptr, heard_, Tr(Str::ClosedAbOff));
}

// ---------------------------------------------------------------- both

void Silencer::Tell() {
    // Windows ends programs one after the other when it logs off, and the sound of one that has ended cannot be given
    // back: it would be silent in the next session. So as long as others are muted, SoundHUD's turn comes before theirs.
    // Not otherwise, because who comes first is gone already when somebody else stops the log-off.
    constexpr DWORD kFirst = 0x3FF, kAsUsual = 0x280;
    SetProcessShutdownParameters(rules_.On() || rules_.Active() ? kFirst : kAsUsual, 0);
    solo_->Set(rules_.On(), rules_.On() ? rules_.Target() : audio::Target{});
    ab_->Set(rules_.Groups(), rules_.Active(), next_);
}

// Does what the rules say about these sessions. With `refuse`, somebody is being started or gone over to: if what to
// restore cannot be written down, `refuse` takes that back, nothing else comes of it, and this returns false.
bool Silencer::Act(const audio::Listing& l, const std::function<void()>& refuse) {
    // Read before our last change was carried out: in it, what we have just muted looks as if the
    // user had unmuted it. A list that has the change in it follows.
    if (l.applied < applied_) return true;
    if (&l != &last_) asked_.clear();
    std::vector<audio::Change> changes = rules_.Step(l.sessions, asked_);
    // In the file before the first of them is muted.
    bool stored = Store();
    const bool refused = !stored && refuse;
    if (refused) {
        refuse();
        changes = rules_.Step(l.sessions, asked_);
        stored = Store();
    }
    // The disk has become full since. Whoever starts to play now is heard: better than silent for good, should SoundHUD not
    // get to give the sound back.
    if (!stored) rules_.TakeBack(&changes);
    if (&l != &last_ && rules_.Active()) last_ = l;
    if (!changes.empty()) {
        const std::wstring what = Summary(changes, l.sessions);
        if (rules_.Active())
            for (const audio::Change& c : changes)
                for (audio::Session& s : last_.sessions)
                    if (s.instance == c.instance) s.muted = *c.muted, asked_.insert(c.instance);
        applied_ = sessions_->Apply(std::move(changes));
        if (rules_.Active()) last_.applied = applied_;
        news_ += what;
    }
    // One line, and after the sound has been seen to.
    if (!news_.empty()) Log(L"solo:%ls", news_.c_str());
    news_.clear();
    if (!rules_.On() && !rules_.Active() && !startingSolo_ && !startingAb_ && !rules_.Owes()) listening_.reset();
    return !refused;
}

bool Silencer::Store() {
    services_.state.Section(kSection) = rules_.Save();
    return services_.state.Save();
}

// ---------------------------------------------------------------- what lies underneath

void Silencer::Uncover(audio::Listing* l) {
    // Whoever asks may have this list before the silencer has it, and is not to change a session of a group that nothing is
    // on record of yet.
    if (rules_.Active() && Act(*l)) WatchGroup(*l);
    rules_.TakeOver(l->sessions);
    bool other = false;
    for (audio::Session& s : l->sessions)
        if (rules_.Raised(s)) s.muted = other = true;
    if (other) l->programs = audio::GroupByProgram(l->sessions);
}

void Silencer::KeepUnderneath(std::vector<audio::Change>* changes) {
    bool kept = false;
    for (audio::Change& c : *changes)
        if (c.muted && rules_.MuteUnderneath(c.instance, *c.muted)) c.muted.reset(), kept = true;
    std::erase_if(*changes, [](const audio::Change& c) { return !c.muted && !c.volume; });
    if (kept) Store();
}

namespace {

class UnderneathAb : public audio::Sessions {
public:
    UnderneathAb(std::weak_ptr<Silencer> silencer, std::shared_ptr<audio::Sessions> sessions)
        : silencer_(std::move(silencer)), sessions_(std::move(sessions)) {}

    void Read(HWND front, Handler done) override { sessions_->Read(front, Uncovered(std::move(done))); }
    // Also when nothing is left of it: whoever asks waits for a list with the ticket in it.
    uint64_t Apply(std::vector<audio::Change> changes, Handler done) override {
        if (const auto silencer = silencer_.lock()) silencer->KeepUnderneath(&changes);
        return sessions_->Apply(std::move(changes), Uncovered(std::move(done)));
    }
    std::optional<audio::Listing> ApplyAndWait(std::vector<audio::Change> changes, DWORD ms) override {
        const auto silencer = silencer_.lock();
        if (silencer) silencer->KeepUnderneath(&changes);
        std::optional<audio::Listing> l = sessions_->ApplyAndWait(std::move(changes), ms);
        if (l && silencer) silencer->Uncover(&*l);
        return l;
    }
    std::unique_ptr<audio::Subscription> Subscribe(Handler changed) override { return sessions_->Subscribe(Uncovered(std::move(changed))); }
    std::unique_ptr<audio::Subscription> SubscribeLevels(std::function<void(const audio::Levels&)> heard) override {
        return sessions_->SubscribeLevels(std::move(heard));
    }
    std::unique_ptr<audio::Subscription> WhenProcessEnds(DWORD pid, std::function<void()> ended) override {
        return sessions_->WhenProcessEnds(pid, std::move(ended));
    }
    std::unique_ptr<audio::Subscription> WhenAllEnd(DWORD pid, std::function<void()> ended) override {
        return sessions_->WhenAllEnd(pid, std::move(ended));
    }

private:
    Handler Uncovered(Handler handler) const {
        if (!handler) return {};
        return [silencer = silencer_, handler = std::move(handler)](const audio::Listing& l) {
            const auto there = silencer.lock();
            if (!there) return handler(l);
            audio::Listing uncovered = l;
            there->Uncover(&uncovered);
            handler(uncovered);
        };
    }

    const std::weak_ptr<Silencer> silencer_;
    const std::shared_ptr<audio::Sessions> sessions_;
};

}  // namespace

std::shared_ptr<audio::Sessions> Underneath(const std::shared_ptr<Silencer>& silencer, std::shared_ptr<audio::Sessions> sessions) {
    return std::make_shared<UnderneathAb>(silencer, std::move(sessions));
}

}  // namespace soundhud
