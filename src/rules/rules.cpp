#include "rules/rules.h"

#include <algorithm>
#include <utility>

#include "audio/background.h"
#include "core/log.h"
#include "core/tr.h"
#include "core/ui_thread.h"
#include "rules/power.h"
#include "rules/volume_keys.h"

namespace soundhud::rules {

namespace {

constexpr wchar_t kSection[] = L"rules";
constexpr wchar_t kLimits[] = L"volumeLimits", kKeep[] = L"keepAppVolumes", kNew[] = L"newAppVolume", kUnplug[] = L"pauseOnUnplug",
                  kKeys[] = L"volumeKeys";
constexpr wchar_t kPercent[] = L"percent", kName[] = L"name";  // of a limit
constexpr wchar_t kVolumes[] = L"volumes", kForNow[] = L"forNow", kKnown[] = L"known";  // in state.json

constexpr wchar_t kMuteGlyph = 0xE74F, kSpeakersGlyph = 0xE7F5;
constexpr double kPlayersTake = 5;  // seconds

// A limit as settings.json has it; nothing when it makes no sense, or is none.
std::optional<VolumeLimit::Limit> ReadLimit(const json::Value& value) {
    const int percent = (value.IsObject() ? value[kPercent] : value).AsInt();
    if (percent <= 0 || percent >= VolumeLimit::kNone) return std::nullopt;
    return VolumeLimit::Limit{percent, value.IsObject() ? value[kName].AsString() : L""};
}

}  // namespace

// The sessions as they are; and the rules are told of every volume that is set through this, and how it is meant.
class Rules::Door : public audio::Sessions {
public:
    enum class Meant { ForGood, ForNow };
    Door(std::shared_ptr<audio::Sessions> sessions, Rules& rules, Meant meant)
        : sessions_(std::move(sessions)), rules_(rules), alive_(rules.alive_), meant_(meant) {}

    void Read(HWND front, Handler done) override { sessions_->Read(front, std::move(done)); }
    uint64_t Apply(std::vector<audio::Change> changes, Handler done) override {
        const std::vector<audio::Change> same = changes;
        // Nobody knows these sessions then, nor what they are before this.
        if (Unfollowed())
            sessions_->Read(nullptr, [same, rules = &rules_, alive = alive_](const audio::Listing& before) {
                if (!alive.expired() && rules->apps_.ForNow(same, before)) rules->Remember();
            });
        const uint64_t ticket = sessions_->Apply(std::move(changes), std::move(done));
        Tell(same, ticket);
        return ticket;
    }
    std::optional<audio::Listing> ApplyAndWait(std::vector<audio::Change> changes, DWORD ms) override {
        std::optional<audio::Listing> list = sessions_->ApplyAndWait(changes, ms);
        if (list && Unfollowed() && rules_.apps_.ForNow(changes, *list)) rules_.Remember();
        if (list) Tell(changes, list->applied);
        return list;
    }
    std::unique_ptr<audio::Subscription> Subscribe(Handler changed) override { return sessions_->Subscribe(std::move(changed)); }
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
    bool Unfollowed() const { return !alive_.expired() && meant_ == Meant::ForNow && !rules_.listening_; }
    void Tell(const std::vector<audio::Change>& changes, uint64_t ticket) {
        if (alive_.expired() || Unfollowed()) return;
        const double now = rules_.parts_.system->Awake();
        if (meant_ == Meant::ForNow ? rules_.apps_.ForNow(changes, ticket, now) : rules_.apps_.ByHand(changes, ticket, now)) rules_.Remember();
    }

    const std::shared_ptr<audio::Sessions> sessions_;
    Rules& rules_;
    const std::weak_ptr<int> alive_;
    const Meant meant_;
};

Rules::Parts Rules::WindowsParts() {
    Parts parts;
    parts.sleep = WatchSleep;
    parts.shift = [] { return GetAsyncKeyState(VK_SHIFT) < 0; };
    parts.heard = [] { return ProgramsWindowsHasHeard(HKEY_CURRENT_USER); };
    parts.work = audio::RunInBackground;
    return parts;
}

Rules::Rules(Services& services, Parts parts) : services_(services), parts_(std::move(parts)), volume_(parts_.find) {
    const json::Value& set = services_.settings.Root()[kSection];
    for (const auto& [device, value] : set[kLimits].Members())
        if (const auto limit = ReadLimit(value)) limit_.Set(device, limit->percent, limit->name);
    const json::Value& state = services_.state.Root()[kSection];
    apps_.Keep(set[kKeep].AsBool());
    if (apps_.Keeps()) apps_.kept.Load(state[kVolumes]);
    apps_.forNow.Load(state[kForNow]);
    if (const int percent = set[kNew].AsInt(AppVolumes::kAsIs); percent > 0) apps_.StartAt(percent);
    apps_.known.Load(state[kKnown]);
    FollowDevices();
    FollowSessions();
    unplug_ = set[kUnplug].AsBool();
    takeKeys_ = set[kKeys].AsBool();
    FollowOutputs();
    FollowKeys();
}

Rules::~Rules() = default;

void Rules::Write(const wchar_t* name, json::Value value) {
    json::Value& section = services_.settings.Section(kSection);
    if (value.IsNull()) section.Remove(name);
    else section.Set(name, std::move(value));
    services_.settings.SaveSoon();
}

// ---------------------------------------------------------------- the limit

void Rules::SetLimit(const std::wstring& device, int percent) {
    if (device.empty() || percent == limit_.Of(device)) return;
    limit_.Choose(device, percent, names_);
    WriteLimits();
    FollowDevices();
    Enforce();
}

void Rules::WriteLimits() {
    json::Value all = json::Value::Object();
    // What is not understood stays as it is.
    for (const auto& [id, value] : services_.settings.Root()[kSection][kLimits].Members())
        if (!limit_.All().contains(id) && !ReadLimit(value)) all.Set(id, value);
    for (const auto& [id, limit] : limit_.All()) {
        json::Value entry = json::Value::Object();
        entry.Set(kPercent, limit.percent);
        if (!limit.name.empty()) entry.Set(kName, limit.name);
        all.Set(id, std::move(entry));
    }
    Write(kLimits, all.Members().empty() ? json::Value() : std::move(all));
}

void Rules::Recognise() {
    if (!limit_.Recognise(names_)) return;
    WriteLimits();
    Enforce();
    if (const auto changed = limitsChanged_.lock()) (*changed)();
}

std::shared_ptr<void> Rules::WatchLimits(std::function<void()> changed) {
    auto listener = std::make_shared<std::function<void()>>(std::move(changed));
    limitsChanged_ = listener;
    return listener;
}

std::shared_ptr<void> Rules::Trying() {
    if (std::shared_ptr<void> already = trying_.lock()) return already;
    limit_.SetTrying(true);
    const auto over = Alive([this] {
        limit_.SetTrying(false);
        FollowDevices();
    });
    std::shared_ptr<void> trying(static_cast<void*>(this), [over](void*) { over(); });
    trying_ = trying;
    return trying;
}

void Rules::FollowDevices() {
    if (!limit_.Busy()) {
        devicesAgain_.reset();
        devices_.reset();
        sounds_ = {};
        named_.reset();
        names_.clear();
    } else if (!devices_) {
        devices_ = parts_.system->Watch(Alive([this](const DeviceSounds& now) {
            sounds_ = now;
            Enforce();
            FollowDevices();
        }));
        named_ = parts_.outputs->Watch(Alive([this](const audio::OutputList& devices) {
            names_ = devices;
            Recognise();
        }));
    }
}

void Rules::Enforce() {
    if (!devices_) return;
    const VolumeLimit::Step step = limit_.Look(sounds_, parts_.system->Awake());
    if (!step.changes.empty()) limit_.Asked(step, parts_.system->Apply(step.changes));
    devicesAgain_ = step.again > 0 ? parts_.system->After(step.again, Alive([this] { Enforce(); })) : nullptr;
    if (step.overridden.empty()) return;
    Log(L"rules: somebody keeps turning %ls up", step.overridden.c_str());
    services_.notices.Show({Tr(Str::VolumeLimit), Tr(Str::KeepsBeingTurnedUp), {}, kSpeakersGlyph, ui::Notice::Tone::Quiet});
}

// ---------------------------------------------------------------- what programs are set to

void Rules::KeepAppVolumes(bool on) {
    if (on == apps_.Keeps()) return;
    apps_.Keep(on);
    Write(kKeep, on ? json::Value(true) : json::Value());
    if (!on) Remember();
    FollowSessions();
}

void Rules::SetNewAppVolume(int percent) {
    if (percent == apps_.StartsAt()) return;
    const bool was = apps_.StartsAt() < AppVolumes::kAsIs;
    apps_.StartAt(percent);
    const bool on = apps_.StartsAt() < AppVolumes::kAsIs;
    Write(kNew, on ? json::Value(apps_.StartsAt()) : json::Value());
    if (on == was) return;
    readAll_ = false;     // others may have been heard while this was off
    listening_.reset();  // the first list of the next one has the programs that are there already
    FollowSessions();
}

void Rules::FollowSessions() {
    if (!apps_.On()) {
        appsAgain_.reset();
        listening_.reset();
        list_ = {};
        apps_.Forget();
        return;
    }
    if (listening_ || reading_) return;
    // Which programs are not new has to be known before the first one can be.
    if (apps_.StartsAt() < AppVolumes::kAsIs && !readAll_ && parts_.heard) {
        reading_ = true;
        parts_.work([this, heard = parts_.heard, alive = std::weak_ptr<int>(alive_)] {
            ui_thread::Post([this, alive, all = heard()] {
                if (alive.expired()) return;
                reading_ = false;
                readAll_ = true;
                const size_t before = apps_.known.Size();
                apps_.known.Add(all);
                Log(L"rules: Windows has heard %zu programs, %zu of them news", all.size(), apps_.known.Size() - before);
                if (apps_.known.Size() != before) Remember();
                FollowSessions();
            });
        });
        return;
    }
    apps_.Forget();
    listening_ = parts_.sessions->Subscribe(Alive([this](const audio::Listing& list) { Look(list); }));
}

void Rules::Look(const audio::Listing& list) {
    const AppVolumes::Step step = apps_.Look(list, parts_.system->Awake());
    if (!step.changes.empty()) apps_.Asked(step, parts_.sessions->Apply(step.changes));
    if (step.news) Remember();
    if (step.again <= 0) {
        appsAgain_.reset();
        list_ = {};
        return;
    }
    if (&list != &list_) list_ = list;
    appsAgain_ = parts_.system->After(step.again, Alive([this] {
        const audio::Listing last = std::move(list_);
        Look(last);
    }));
}

void Rules::Remember() {
    json::Value& section = services_.state.Section(kSection);
    if (apps_.kept.Size()) section.Set(kVolumes, apps_.kept.Save());
    else section.Remove(kVolumes);
    if (apps_.forNow.Size()) section.Set(kForNow, apps_.forNow.Save());
    else section.Remove(kForNow);
    if (apps_.known.Size()) section.Set(kKnown, apps_.known.Save());
    else section.Remove(kKnown);
    services_.state.SaveSoon();
}

std::shared_ptr<audio::Sessions> Rules::ByHand() { return std::make_shared<Door>(parts_.sessions, *this, Door::Meant::ForGood); }
std::shared_ptr<audio::Sessions> Rules::ForNow() { return std::make_shared<Door>(parts_.sessions, *this, Door::Meant::ForNow); }

// ---------------------------------------------------------------- headphones

struct Rules::Pausing {
    std::shared_ptr<void> players, end;
    bool asked = false;
    int waiting = 0, paused = 0;
};

void Rules::PauseWhenUnplugged(bool on) {
    if (on == std::exchange(unplug_, on)) return;
    Write(kUnplug, on ? json::Value(true) : json::Value());
    FollowOutputs();
}

void Rules::FollowOutputs() {
    unplugged_ = {};
    outputsAgain_.reset();
    sleep_.reset();
    outputs_.reset();
    outputList_.clear();
    pausing_.reset();
    if (!unplug_) return;
    if (parts_.sleep)
        sleep_ = parts_.sleep(Alive([this](bool awake) {
            if (awake) unplugged_.Woke(parts_.system->Awake());
            else unplugged_.FallingAsleep();
        }));
    outputs_ = parts_.outputs->Watch(Alive([this](const audio::OutputList& devices) {
        outputList_ = devices;
        LookAtOutputs();
    }));
}

void Rules::LookAtOutputs() {
    const Unplugged::Step step = unplugged_.Look(outputList_, parts_.system->Awake());
    outputsAgain_ = step.again > 0 ? parts_.system->After(step.again, Alive([this] { LookAtOutputs(); })) : nullptr;
    if (step.gone) Pause(audio::OutputName(*step.gone, outputList_), audio::Glyph(step.gone->form));
}

// Everything that plays at this moment. What begins later was meant to be heard.
void Rules::Pause(const std::wstring& device, wchar_t glyph) {
    Log(L"rules: %ls has been unplugged", device.c_str());
    const auto pausing = std::make_shared<Pausing>();
    pausing_ = pausing;
    const auto over = Alive([this, device, glyph, weak = std::weak_ptr(pausing)] {
        const auto p = weak.lock();
        if (!p || pausing_ != p) return;
        if (p->paused) services_.notices.Show({device, Tr(Str::PlaybackPaused), {}, glyph});
        pausing_.reset();
    });
    pausing->end = parts_.system->After(kPlayersTake, over);
    pausing->players = parts_.players->Subscribe(media::Detail::Basic, Alive([this, over, weak = std::weak_ptr(pausing)](const media::State& state) {
        const auto p = weak.lock();
        if (!p || !state.known || std::exchange(p->asked, true)) return;
        std::vector<media::PlayerRef> playing;
        for (const media::Player& player : state.players)
            if (player.playback == media::Playback::Playing || player.playback == media::Playback::Changing) playing.push_back(player.ref);
        Log(L"rules: %zu players to pause", playing.size());
        p->waiting = static_cast<int>(playing.size());
        for (const media::PlayerRef& player : playing)
            parts_.players->Send(&player, media::Command::Pause, {}, [over, weak](const media::Outcome& outcome) {
                const auto still = weak.lock();
                if (!still) return;
                if (outcome.kind == media::Outcome::Kind::Done) ++still->paused;
                if (--still->waiting == 0) over();
            });
        if (playing.empty()) over();
    }));
}

// ---------------------------------------------------------------- notifications

void Rules::ReadSounds(std::function<void(std::vector<AppSound>)> done) {
    parts_.work([read = parts_.sounds, done = Alive(std::move(done))] {
        ui_thread::Post([done, sounds = read()] { done(sounds); });
    });
}

void Rules::SwitchSound(const AppSound& app, bool on, std::function<void(bool worked)> done) {
    parts_.work([flip = parts_.switchSound, ids = app.ids, on, done = Alive(std::move(done))] {
        ui_thread::Post([done, worked = flip(ids, on)] { done(worked); });
    });
}

// ---------------------------------------------------------------- the volume keys

void Rules::TakeVolumeKeys(bool on) {
    if (on == std::exchange(takeKeys_, on)) return;
    Write(kKeys, on ? json::Value(true) : json::Value());
    FollowKeys();
}

void Rules::FollowKeys() {
    if (!takeKeys_) {
        keys_.reset();
        volume_.Release();
        return;
    }
    volume_.Watch([] {});
    keys_ = services_.keys.Take({VK_VOLUME_UP, VK_VOLUME_DOWN, VK_VOLUME_MUTE}, [this](uint32_t key, bool repeat) { OnKey(key, repeat); });
}

void Rules::OnKey(uint32_t key, bool repeat) {
    if (!volume_.Known() || (repeat && key == VK_VOLUME_MUTE)) return;
    if (!volume_.Ok()) {
        if (!repeat) services_.notices.Show({Tr(Str::NoOutputDevices), {}, {}, kSpeakersGlyph, ui::Notice::Tone::Quiet});
        return;
    }
    const int limit = limit_.Of(volume_.DeviceId());
    const KeyChange change = ChangeFor({key, repeat, parts_.shift && parts_.shift()}, volume_.Percent(), volume_.Muted(), limit);
    if (change.percent) volume_.Set(*change.percent);
    if (change.muted && *change.muted != volume_.Muted()) volume_.SetMuted(*change.muted);
    const bool muted = volume_.Muted();
    ui::Notice notice{volume_.ShortDeviceName(), {}, {}, muted ? kMuteGlyph : audio::Glyph(volume_.Form()),
                      muted ? ui::Notice::Tone::Off : ui::Notice::Tone::Plain};
    notice.level = ui::Notice::Level{std::max(0, volume_.Percent()), limit};
    services_.notices.Show(notice);
}

}  // namespace soundhud::rules
