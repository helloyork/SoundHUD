#include "features/silencer.h"

#include "core/as_user.h"
#include "core/log.h"
#include "core/tr.h"

namespace mixbar {

namespace {

constexpr wchar_t kVolume = 0xE767, kSilent = 0xE992;  // Segoe Fluent Icons
constexpr wchar_t kSection[] = L"solo";  // in state.json

// How long exiting may take to give the sound back. It takes a few milliseconds unless the audio service
// hangs, and then the next start does it.
constexpr DWORD kExitMs = 2000;

// A file on a drive that is not there at the moment may come back with it, and so may one that cannot be looked at. The
// path is from state.json, which is the user's (core/as_user.h).
bool MayExist(const std::wstring& path) {
    const as_user::Scope user;
    if (!user) return true;
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
    const DWORD error = GetLastError();
    if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) return true;
    return GetFileAttributesW(path.substr(0, 3).c_str()) == INVALID_FILE_ATTRIBUTES;
}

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

}  // namespace

Silencer::Silencer(Services& services, std::shared_ptr<audio::Sessions> sessions, std::function<bool(const std::wstring&)> exists)
    : services_(services), sessions_(std::move(sessions)) {
    status_->SetControl(this);
    if (!services_.state.Root().Find(kSection)) return;
    rules_.Load(services_.state.Root()[kSection], exists ? exists : MayExist);
    Store();  // without what Load dropped
    if (!rules_.Owes()) return;
    Log(L"solo: %zu sessions are still to be unmuted from an earlier run", rules_.Records());
    Listen();
}

Silencer::~Silencer() {
    alive_.reset();
    targetEnd_.reset();
    rules_.Stop();
    status_->SetControl(nullptr);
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

void Silencer::ToggleSolo(HWND foreground) {
    if (rules_.On() || starting_) {
        End(foreground, Tr(Str::SoloOff));
        return;
    }
    Ask(foreground, [this, foreground](const audio::Listing& l) {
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
    Ask(nullptr, [this, program, window](const audio::Listing& l) {
        for (const audio::Program& p : l.programs)
            if (p.key == program) {
                Begin(window, l, {p.pid, p.path, p.name}, program);
                return;
            }
        Act(l);
    });
}
void Silencer::End(HWND window) { End(window, Tr(Str::SoloOff)); }

// Goes on with a list from now, unless Solo is ended or asked for again before that.
void Silencer::Ask(HWND window, std::function<void(const audio::Listing&)> begin) {
    starting_ = ++requests_;
    // Subscribed first, so that nothing that starts to play from here on is missed.
    Listen();
    sessions_->Read(window, Alive([this, begin = std::move(begin), request = starting_](const audio::Listing& l) {
        if (request != starting_) return;
        starting_ = 0;
        begin(l);
    }));
}

void Silencer::Listen() {
    if (!listening_) listening_ = sessions_->Subscribe(Alive([this](const audio::Listing& l) { Act(l); }));
}

// For `target`, or for all of `program` if that is given. Solo may be on for somebody else.
void Silencer::Begin(HWND window, const audio::Listing& l, const audio::Target& target, const std::wstring& program) {
    const bool was = rules_.On();
    rules_.Start(target, program);
    news_ = Fmt(L" on for %ls (pid %u);", target.path.empty() ? target.name.c_str() : target.path.c_str(), target.pid);
    if (Act(l, true)) {
        WatchTarget();
        services_.notices.Show({.title = target.name,
                                .text = Tr(Str::Solo),
                                .iconPath = target.path,
                                .tone = ui::Notice::Tone::Plain,
                                .window = window,
                                .iconText = kSoloIcon});
    } else {
        // Without a record of what to restore, a crash would leave every program silent.
        targetEnd_.reset();
        services_.notices.Show({target.name, Tr(Str::CouldNotTurnOnSolo), target.path, kSilent, ui::Notice::Tone::Quiet, window});
        if (!was) return;
    }
    services_.sectorsChanged();
    Tell();
}

void Silencer::End(HWND window, const std::wstring& text) {
    starting_ = 0;
    targetEnd_.reset();
    const audio::Target target = rules_.Target();
    const bool wasOn = rules_.On();
    rules_.Stop();
    // A list from now: the last one we had may be from before the latest mutes.
    sessions_->Read(nullptr, Alive([this](const audio::Listing& l) { Act(l); }));
    if (!wasOn) return;
    services_.notices.Show({target.name, text, target.path, kVolume, ui::Notice::Tone::Plain, window});
    services_.sectorsChanged();
    news_ = L" off;";
    Tell();
}

void Silencer::Tell() {
    // Windows ends programs one after the other when it logs off, and the sound of one that has ended cannot be given
    // back: it would be silent in the next session. So as long as others are muted, Mixbar's turn comes before theirs.
    // Not otherwise, because who comes first is gone already when somebody else stops the log-off.
    constexpr DWORD kFirst = 0x3FF, kAsUsual = 0x280;
    SetProcessShutdownParameters(rules_.On() ? kFirst : kAsUsual, 0);
    status_->Set(rules_.On(), rules_.On() ? rules_.Target() : audio::Target{});
}

// Does what the rules say about these sessions. False if Solo is starting and did not, because what
// to restore could not be written down.
bool Silencer::Act(const audio::Listing& l, bool starting) {
    // Read before our last change was carried out: in it, what we have just muted looks as if the
    // user had unmuted it. A list that has the change in it follows.
    if (l.applied < applied_) return true;
    std::vector<audio::Change> changes = rules_.Step(l.sessions);
    // In the file before the first of them is muted.
    const bool stored = Store();
    const bool refused = !stored && starting;
    if (refused) {
        rules_.Stop();
        changes = rules_.Step(l.sessions);  // forgets the new records: those sessions can all be heard
        news_ = L" not started, because state.json could not be written;";
    } else if (!stored) {
        // The disk has become full since. Whoever starts to play now is heard: better than silent for good, should
        // Mixbar not get to give the sound back.
        rules_.TakeBackMutes(&changes);
    }
    if (!changes.empty()) {
        const std::wstring what = Summary(changes, l.sessions);
        applied_ = sessions_->Apply(std::move(changes));
        news_ += what;
    }
    // One line, and after the sound has been seen to.
    if (!news_.empty()) Log(L"solo:%ls", news_.c_str());
    news_.clear();
    if (!rules_.On() && !starting_ && !rules_.Owes()) listening_.reset();
    return !refused;
}

bool Silencer::Store() {
    services_.state.Section(kSection) = rules_.Save();
    return services_.state.Save();
}

void Silencer::WatchTarget() {
    targetEnd_.reset();
    if (!rules_.Target().pid) return;  // the system sounds
    targetEnd_ = sessions_->WhenProcessEnds(rules_.Target().pid, [this] {
        // The program may have another window, or have started itself again.
        sessions_->Read(nullptr, Alive([this](const audio::Listing& l) {
            if (!rules_.On()) return;
            if (rules_.GoOnWithAnother(l.sessions)) {
                WatchTarget();
                Tell();
            } else {
                End(nullptr, Tr(Str::ClosedSoloOff));
            }
        }));
    });
}

}  // namespace mixbar
