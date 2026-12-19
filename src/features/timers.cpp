#include "features/timers.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>

#include "audio/levels.h"
#include "core/log.h"
#include "core/tr.h"

namespace soundhud {

namespace {

using Tone = ui::Notice::Tone;

constexpr wchar_t kSection[] = L"timers";  // in state.json
constexpr wchar_t kVolumeGlyph = 0xE767;

constexpr double kFade = 30;        // seconds in which the volume falls
constexpr double kStep = 0.1;       // between two steps of it
constexpr float kNoticed = 0.004f;  // a change of the volume that is somebody's and no rounding: the flyout goes by 0.01
// A timer that is this late was held up by a computer that slept, or the clock was set. Nobody wants music paused, or the
// volume falling, in the morning because of last night's timer.
constexpr double kLate = 60;
// How long the players may take to answer, what a paused one may still have in its buffers, and how long and how often the
// programs are listened to after that. A quiet passage must not pass for silence, and the volume is at nothing meanwhile.
constexpr double kPlayersTake = 3, kBuffers = 1, kLookEvery = 0.25;
constexpr int kLooks = 12;

// How long exiting may take to give the sound back. It takes a few milliseconds unless the audio service hangs, and then
// the next start does it.
constexpr unsigned kExitMs = 2000;

const wchar_t* IdOf(TimerKind kind) { return kind == TimerKind::Mute ? L"mute" : L"sleep"; }

bool CanBeChosen(int minutes) { return std::find(std::begin(kTimerMinutes), std::end(kTimerMinutes), minutes) != std::end(kTimerMinutes); }

// A program that can be heard once the device can. The meters show what it plays before the volume and the mute of the
// device.
bool PlaysOn(const std::wstring& device, const audio::Listing& list) {
    return std::any_of(list.sessions.begin(), list.sessions.end(), [&](const audio::Session& s) {
        return !s.system && !s.muted && s.device == device && s.peak * s.volume > audio::kAudible;
    });
}

}  // namespace

const std::wstring& NameOf(TimerKind kind) { return Tr(kind == TimerKind::Mute ? Str::TimedMute : Str::SleepTimer); }

// ---- the time, as it is shown

// The nearest minute: a timer of 30 min says so for its first half minute.
TimeShown Shown(double seconds) {
    const double whole = std::ceil(std::max(0.0, seconds));
    if (whole < 60) return {static_cast<int>(whole), false};
    return {std::max(1, static_cast<int>(std::ceil(seconds / 60 - 0.5))), true};
}

std::wstring Words(const TimeShown& time) { return Tr(time.minutes ? Str::Minutes : Str::Seconds, time.count); }

TimeParts PartsOf(const TimeShown& time) {
    const std::wstring all = Words(time), number = std::to_wstring(time.count);
    const size_t unit = all.find_first_not_of(L' ', all.find(number) + number.size());
    return {number, unit == std::wstring::npos ? L"" : all.substr(unit)};
}

double ShownFor(double seconds) {
    const TimeShown now = Shown(seconds);
    if (!now.minutes) return seconds - (now.count - 1);
    return seconds - std::max(59.0, (now.count - 1) * 60 + 30.0);
}

// ---- state.json

Timers::Timers(Services& services, Parts parts) : services_(services), parts_(std::move(parts)) { Load(); }

Timers::~Timers() { Close(); }

void Timers::Load() {
    const json::Value* all = services_.state.Root().Find(kSection);
    if (!all) return;
    for (const TimerKind kind : {TimerKind::Mute, TimerKind::Sleep})
        if (const int minutes = (*all)[IdOf(kind)][L"minutes"].AsInt(); CanBeChosen(minutes)) minutes_[Index(kind)] = minutes;
    bool fading = false;
    for (const json::Value& v : (*all)[L"owed"].Items()) {
        Owed o{.device = v[L"device"].AsString(), .muted = v[L"muted"].AsBool()};
        if (const double volume = v[L"volume"].AsNumber(-1); volume >= 0 && volume <= 1) o.volume = static_cast<float>(volume);
        fading |= o.volume.has_value();
        if (!o.device.empty() && (o.muted || o.volume)) owed_.push_back(std::move(o));
    }
    if (!owed_.empty()) {
        Log(L"timers: %zu devices are still to get back what an earlier run took", owed_.size());
        Listen();
    }
    const json::Value& sleep = (*all)[L"sleep"];
    const double ends = sleep[L"ends"].AsNumber(), length = sleep[L"length"].AsNumber();
    if (ends > 0 && length > 0) {
        // The time in the file is rounded.
        if (const double left = ends - parts_.system->Now(); !fading && left > kFade && left <= length + 1) {
            stage_ = Stage::Counting;
            sleep_ = {true, ends, length};
            Log(L"timers: the sleep timer goes on, %.0f s left", left);
            Arm();
        } else {
            Log(L"timers: the sleep timer has run out while SoundHUD was not there");
        }
    }
    Write();
}

bool Timers::Write() {
    Put();
    return services_.state.Save();
}

void Timers::Put() {
    unsaved_ = false;
    json::Value mute = json::Value::Object(), sleep = json::Value::Object();
    mute.Set(L"minutes", minutes_[0]);
    sleep.Set(L"minutes", minutes_[1]);
    if (stage_ == Stage::Counting) {
        sleep.Set(L"ends", std::round(sleep_.ends));
        sleep.Set(L"length", sleep_.length);
    }
    json::Value& all = services_.state.Section(kSection);
    all = json::Value::Object();
    all.Set(L"mute", std::move(mute));
    all.Set(L"sleep", std::move(sleep));
    if (!owed_.empty()) {
        json::Value owed = json::Value::Array();
        for (const Owed& o : owed_) {
            json::Value v = json::Value::Object();
            v.Set(L"device", o.device);
            if (o.muted) v.Set(L"muted", true);
            if (o.volume) v.Set(L"volume", *o.volume);
            owed.Append(std::move(v));
        }
        all.Set(L"owed", std::move(owed));
    }
}

Timers::Owed& Timers::OwedOf(const std::wstring& device) {
    for (Owed& o : owed_)
        if (o.device == device) return o;
    return owed_.emplace_back(Owed{.device = device});
}

bool Timers::Owe(const std::wstring& device, bool muted, std::optional<float> volume) {
    Owed& o = OwedOf(device);
    const Owed before = o;
    if (muted) o.muted = true, o.unmute = Owed::Try::None;
    if (volume) o.louder = Owed::Try::None;
    // One that is still owed from before is the true one.
    if (volume && !o.volume) o.volume = volume;
    if (Write()) return true;
    Log(L"timers: state.json could not be written, so nothing is taken from a device");
    o = before;
    std::erase_if(owed_, [](const Owed& e) { return !e.muted && !e.volume; });
    unsaved_ = true;
    return false;
}

// ---- from outside

TimerState Timers::Now(TimerKind kind) const {
    const Run& run = kind == TimerKind::Mute ? mute_ : sleep_;
    if (!run.on) return {};
    if (kind == TimerKind::Sleep && stage_ != Stage::Counting) {
        if (stage_ == Stage::Muted) return {.on = true, .muted = true, .length = run.length};
        const double gone = stage_ == Stage::Fading ? parts_.system->Awake() - fadeFrom_ : kFade;
        return {.on = true, .left = std::clamp(kFade - gone, 0.0, kFade), .length = run.length};
    }
    return {.on = true, .left = std::clamp(run.ends - parts_.system->Now(), 0.0, run.length), .length = run.length};
}

void Timers::SetMinutes(TimerKind kind, int minutes) {
    if (closed_ || !CanBeChosen(minutes) || minutes_[Index(kind)] == minutes) return;
    minutes_[Index(kind)] = minutes;
    services_.state.Section(kSection).At(IdOf(kind)).Set(L"minutes", minutes);
    services_.state.SaveSoon();
    Tell();
}

void Timers::Start(TimerKind kind, int minutes, HWND window) {
    if (closed_ || !CanBeChosen(minutes)) return;
    minutes_[Index(kind)] = minutes;
    const double length = minutes * parts_.minute;
    Log(L"timers: %ls for %.0f s", IdOf(kind), length);
    if (kind == TimerKind::Sleep) {
        EndSleep();  // one that is at its end gives back what it has taken
        stage_ = Stage::Counting;
        sleep_ = {true, parts_.system->Now() + length + kFade, length + kFade};
        Say(kind, Tr(Str::Minutes, minutes), Tone::Plain, window);
    } else if (mute_.on) {
        mute_ = {true, parts_.system->Now() + length, length};
        Say(kind, Tr(Str::Minutes, minutes), Tone::Off, window);
    } else {
        // What the devices are doing at the moment decides whether there is anything to mute.
        request_ = {length, window};
        Listen();
    }
    Changed();
}

void Timers::Stop(TimerKind kind, HWND window) {
    if (closed_) return;
    if (kind == TimerKind::Mute) {
        request_.reset();
        if (!mute_.on) return;
        mute_ = {};
        Say(kind, Tr(stage_ == Stage::Muted ? Str::TurnedOff : Str::Unmuted), Tone::Plain, window);
    } else {
        if (stage_ == Stage::Off) return;
        const bool heard = stage_ == Stage::Muted && !mute_.on;
        EndSleep();
        Say(kind, Tr(heard ? Str::Unmuted : Str::TurnedOff), Tone::Plain, window);
    }
    Log(L"timers: %ls ended by hand", IdOf(kind));
    Changed();
}

std::optional<float> Timers::VolumeToCome(const std::wstring& device) const {
    for (const Owed& o : owed_)
        if (o.device == device && o.louder == Owed::Try::None) return o.volume;
    return std::nullopt;
}

bool Timers::SetVolumeToCome(const std::wstring& device, float volume) {
    if (closed_ || !VolumeToCome(device)) return false;
    OwedOf(device).volume = volume;
    Put();
    return true;
}

void Timers::Close() {
    if (std::exchange(closed_, true)) return;
    alive_.reset();
    muteEnd_.reset(), sleepEnd_.reset(), next_.reset(), tick_.reset(), players_.reset(), devices_.reset();
    request_.reset();
    mute_ = {};
    if (stage_ != Stage::Counting) EndSleep();
    for (Owed& o : owed_) o.unmute = o.louder = Owed::Try::None;
    // Nothing can come back to the UI thread any more, so this waits.
    std::vector<SoundChange> changes;
    while (!owed_.empty()) {
        const std::optional<DeviceSounds> now = parts_.system->ApplyAndWait(std::move(changes), kExitMs);
        if (!now) {
            Log(L"timers: the audio service does not answer; the devices get back the rest at the next start");
            break;
        }
        changes.clear();
        sounds_ = *now;
        GiveBack(&changes);
        if (changes.empty()) break;  // done, or what is left is not plugged in
    }
    Write();
}

// ---- the devices

void Timers::Listen() {
    if (devices_) return;
    known_ = false;
    devices_ = parts_.system->Watch(Alive([this](const DeviceSounds& sounds) {
        sounds_ = sounds;
        known_ = true;
        Step();
    }));
}

// Compares what the devices are doing with what they should, and changes that. Asked for again whenever either is
// another, so that no order in which things may happen needs a thought of its own.
void Timers::Step() {
    if (stepping_) return;
    // Read before our last change was carried out: in it, what we have just muted looks as if somebody had unmuted it.
    // One that has the change in it follows.
    if (!known_ || sounds_.applied < applied_) return Report();
    stepping_ = true;
    std::vector<SoundChange> changes;
    const DeviceSound* now = sounds_.Current();
    if (request_) Begin(now);
    Hold(now, &changes);
    Lower(now, &changes);
    GiveBack(&changes);
    if (unsaved_) Write();
    if (!changes.empty()) {
        applied_ = parts_.system->Apply(std::move(changes));
        if (Lowered()) lowering_ = applied_;
    } else if (!WantsSilence() && !Lowered() && owed_.empty()) {
        devices_.reset();
        known_ = false;
    }
    stepping_ = false;
    Report();
}

// Somebody wants the device muted for a while.
void Timers::Begin(const DeviceSound* now) {
    const Request request = *std::exchange(request_, std::nullopt);
    if (!now) return Say(TimerKind::Mute, Tr(Str::NoOutputDevices), Tone::Quiet, request.window);
    const bool ours = std::any_of(owed_.begin(), owed_.end(), [&](const Owed& o) { return o.device == now->id && o.muted; });
    // It would be unmuted at the end, which is not what whoever muted it had in mind; and left muted, the timer would do
    // nothing.
    if (now->muted && !ours) return Say(TimerKind::Mute, Tr(Str::AlreadyMuted), Tone::Quiet, request.window);
    mute_ = {true, parts_.system->Now() + request.length, request.length};
    sayMute_ = request.window;
    Changed();
}

void Timers::Hold(const DeviceSound* now, std::vector<SoundChange>* changes) {
    if (!WantsSilence()) {
        held_.clear();
        return;
    }
    if (!now) return;  // nothing to be heard from, until there is a device again
    const bool another = held_ != now->id;
    if (another) {
        held_ = now->id;
        silent_ = false;
    }
    if (now->muted) {
        // If that was not us, it stays muted in the end: nothing is owed then.
        silent_ = true;
        if (sayMute_) Say(TimerKind::Mute, Tr(Str::Minutes, minutes_[0]), Tone::Off, *std::exchange(sayMute_, std::nullopt));
        if (std::exchange(saySleep_, false)) Say(TimerKind::Sleep, Tr(Str::Muted), Tone::Off, nullptr);
        return;
    }
    if (another && Owe(now->id, true, {})) {
        changes->push_back({.device = now->id, .muted = true});
        return;
    }
    // It can be heard: somebody has unmuted it, and that is that. Or it could not be muted in the first place.
    Log(silent_ ? L"timers: somebody has unmuted the device, so that is over" : L"timers: the device could not be muted");
    if (!silent_) Say(mute_.on ? TimerKind::Mute : TimerKind::Sleep, Tr(Str::CouldNotMute), Tone::Quiet, sayMute_.value_or(nullptr));
    sayMute_.reset();
    mute_ = {};
    if (stage_ == Stage::Muted) EndSleep();
    held_.clear();
    Changed();
}

void Timers::Lower(const DeviceSound* now, std::vector<SoundChange>* changes) {
    if (!Lowered() || !now) return;
    if (lowered_ != now->id) {
        // The first, or another that has become the default one.
        lowered_ = now->id;
        last_ = now->volume;
        wasMuted_ = now->muted;
        if (!Owe(now->id, false, now->volume)) canLower_ = false;
    } else if (now->volume > last_ + kNoticed || (wasMuted_ && !now->muted)) {
        Log(L"timers: somebody wants to hear something, so the sleep timer is over");
        EndSleep();
        Say(TimerKind::Sleep, Tr(Str::TurnedOff), Tone::Plain, nullptr);
        Changed();
        return;
    } else {
        last_ = now->volume;
        wasMuted_ = now->muted;
        if (sounds_.failed && sounds_.applied == lowering_) canLower_ = false;
    }
    if (!canLower_) return;
    const float to = std::min(OwedOf(now->id).volume.value_or(last_) * level_, last_);
    if (last_ - to > 0.0005f || (to <= 0 && last_ > 0)) changes->push_back({.device = now->id, .volume = to, .from = last_});
}

void Timers::GiveBack(std::vector<SoundChange>* changes) {
    using Try = Owed::Try;
    // Whether what was asked for the last time has been done. It has been tried by now.
    const auto done = [this](Try& t) {
        if (t == Try::Asked && sounds_.failed) t = Try::Failed;
        return t == Try::Asked;
    };
    for (Owed& o : owed_) {
        const DeviceSound* d = sounds_.Find(o.device);
        if (!d) {
            // Windows keeps the mute and the volume of a device that is unplugged. So this waits until it is back.
            o.unmute = o.louder = Try::None;
            continue;
        }
        const bool held = WantsSilence() && o.device == held_;
        if (o.muted && !held) {
            const bool tried = o.unmute != Try::None, waiting = o.unmute == Try::Asked;
            if (!d->muted || done(o.unmute)) {
                o.muted = false;
                unsaved_ = true;
            } else if (waiting) {
                if (!closed_) Say(TimerKind::Mute, Tr(Str::CouldNotUnmute), Tone::Quiet, nullptr);
            } else if (!tried) {
                o.unmute = Try::Asked;
                changes->push_back({.device = o.device, .muted = false});
                if (o.device == lowered_) wasMuted_ = false;  // that will not be somebody who wants to hear something
            }
        }
        // First silent, then as loud as before.
        const bool low = (Lowered() && o.device == lowered_) || (stage_ == Stage::Muted && held && !silent_);
        if (o.volume && !low) {
            const bool tried = o.louder != Try::None;
            if (d->volume > *o.volume - kNoticed || done(o.louder)) {
                o.volume.reset();
                unsaved_ = true;
            } else if (!tried) {
                o.louder = Try::Asked;
                changes->push_back({.device = o.device, .volume = o.volume});
            }
        }
    }
    std::erase_if(owed_, [](const Owed& o) { return !o.muted && !o.volume; });
}

// ---- the ends

void Timers::Arm() {
    muteEnd_ = mute_.on ? parts_.system->At(mute_.ends, Alive([this] { MuteIsUp(); })) : nullptr;
    sleepEnd_ = stage_ == Stage::Counting ? parts_.system->At(sleep_.ends - kFade, Alive([this] { SleepIsUp(); })) : nullptr;
}

void Timers::MuteIsUp() {
    if (!mute_.on) return;
    if (parts_.system->Now() < mute_.ends - 0.5) return Arm();  // the clock has been set back
    Log(L"timers: the mute is over");
    mute_ = {};
    // The sleep timer may have muted the device by now, and that is until somebody unmutes it.
    if (stage_ != Stage::Muted) Say(TimerKind::Mute, Tr(Str::Unmuted), Tone::Plain, nullptr);
    Changed();
}

void Timers::SleepIsUp() {
    if (stage_ != Stage::Counting) return;
    const double late = parts_.system->Now() - (sleep_.ends - kFade);
    if (late < -0.5) return Arm();
    if (late > kLate) {
        Log(L"timers: the sleep timer is over without a word, %.0f s late", late);
        EndSleep();
        return Changed();
    }
    Log(L"timers: the volume falls");
    stage_ = Stage::Fading;
    lowered_.clear();
    level_ = 1;
    canLower_ = true;
    lowering_ = 0;
    fadeFrom_ = parts_.system->Awake();
    clock_ = parts_.system->Now() - fadeFrom_;
    Listen();
    next_ = parts_.system->After(kStep, Alive([this] { Fade(); }));
    Changed();
}

void Timers::Fade() {
    if (stage_ != Stage::Fading) return;
    const double awake = parts_.system->Awake();
    if (std::fabs(parts_.system->Now() - awake - clock_) > kLate) {
        Log(L"timers: the computer slept while the volume fell; the sleep timer is over");
        EndSleep();
        return Changed();
    }
    const double left = kFade - (awake - fadeFrom_);
    level_ = static_cast<float>(std::clamp(left / kFade, 0.0, 1.0));
    Step();
    if (stage_ != Stage::Fading) return;
    if (left <= 0) return PausePlayers();
    // Without a volume to take down there is only the end to wait for.
    next_ = parts_.system->After(canLower_ ? std::min(kStep, left) : left, Alive([this] { Fade(); }));
}

void Timers::PausePlayers() {
    stage_ = Stage::Settling;
    asked_ = false;
    waiting_ = paused_ = 0;
    looks_ = -1;
    next_ = parts_.system->After(kPlayersTake, Alive([this] { ListenForOthers(); }));
    players_ = parts_.players->Subscribe(media::Detail::Basic, Alive([this](const media::State& state) {
        if (!state.known || std::exchange(asked_, true)) return;
        std::vector<media::PlayerRef> playing;
        for (const media::Player& p : state.players)
            if (p.playback == media::Playback::Playing || p.playback == media::Playback::Changing) playing.push_back(p.ref);
        Log(L"timers: %zu players to pause", playing.size());
        waiting_ = static_cast<int>(playing.size());
        for (const media::PlayerRef& p : playing)
            parts_.players->Send(&p, media::Command::Pause, {}, Alive([this](const media::Outcome& outcome) {
                if (outcome.kind == media::Outcome::Kind::Done) ++paused_;
                if (--waiting_ == 0) ListenForOthers();
            }));
        if (!waiting_) ListenForOthers();
    }));
    Changed();
}

// Every player has answered, or had the time to.
void Timers::ListenForOthers() {
    if (stage_ != Stage::Settling || looks_ >= 0) return;
    looks_ = 0;
    players_.reset();
    next_ = parts_.system->After(kBuffers, Alive([this] { LookForOthers(); }));
}

void Timers::LookForOthers() {
    parts_.sessions->Read(nullptr, Alive([this](const audio::Listing& list) {
        if (stage_ != Stage::Settling) return;
        if (PlaysOn(sounds_.current, list)) return Silence();
        if (++looks_ < kLooks) {
            next_ = parts_.system->After(kLookEvery, Alive([this] { LookForOthers(); }));
            return;
        }
        Log(L"timers: the sleep timer is over, %d players paused", paused_);
        const bool paused = paused_ > 0;
        EndSleep();
        if (paused) Say(TimerKind::Sleep, Tr(Str::PlaybackPaused), Tone::Plain, nullptr);
        Changed();
    }));
}

// Something plays on that cannot be paused.
void Timers::Silence() {
    const DeviceSound* now = sounds_.Current();
    if (now && now->muted && !mute_.on) {
        Log(L"timers: something still plays, but the device is muted already; the sleep timer is over");
        EndSleep();
        return Changed();
    }
    Log(L"timers: something still plays, so the device is muted");
    next_.reset();
    stage_ = Stage::Muted;
    saySleep_ = true;
    Changed();
}

// Giving back is left to the next Step.
void Timers::EndSleep() {
    if (stage_ == Stage::Off) return;
    stage_ = Stage::Off;
    sleep_ = {};
    saySleep_ = false;
    sleepEnd_.reset(), next_.reset(), players_.reset();
    unsaved_ = true;
}

void Timers::Say(TimerKind kind, const std::wstring& text, Tone tone, HWND window) {
    const bool heard = kind == TimerKind::Mute && tone == Tone::Plain;
    services_.notices.Show({.title = NameOf(kind), .text = text, .glyph = heard ? kVolumeGlyph : GlyphOf(kind), .tone = tone, .window = window});
}

// A timer has gone on or off, or is at another point of its way. Inside a Step, that one sees to the rest.
void Timers::Changed() {
    news_ = unsaved_ = true;
    Step();
}

void Timers::Report() {
    if (unsaved_) Write();
    if (!std::exchange(news_, false)) return;
    Arm();
    Tell();
}

// ---- for whoever looks

std::shared_ptr<void> Timers::Watch(std::function<void()> changed) {
    auto watcher = std::make_shared<std::function<void()>>(std::move(changed));
    watchers_.push_back(watcher);
    if (!tick_) Tick();
    return {watcher.get(), [watcher, alive = std::weak_ptr<int>(alive_), this](void*) mutable {
                watcher.reset();
                if (alive.expired()) return;
                std::erase_if(watchers_, [](const auto& w) { return w.expired(); });
                if (watchers_.empty()) tick_.reset();
            }};
}

void Timers::Tell() {
    const auto all = watchers_;  // a call may add one, or end one
    for (const auto& weak : all)
        if (const auto watcher = weak.lock()) (*watcher)();
    Tick();
}

void Timers::Tick() {
    tick_.reset();
    if (closed_ || watchers_.empty()) return;
    double next = std::numeric_limits<double>::infinity();
    for (const TimerKind kind : {TimerKind::Mute, TimerKind::Sleep}) {
        const TimerState s = Now(kind);
        if (s.on && s.left > 0) next = std::min({next, ShownFor(s.left), std::max(1.0, s.length / 240)});
    }
    // A moment later, or it would show the same once more. By the clock, so that it is right as soon as the computer wakes.
    if (std::isfinite(next)) tick_ = parts_.system->At(parts_.system->Now() + next + 0.005, Alive([this] { Tell(); }));
}

// ---- the sectors

namespace {

constexpr wchar_t kMuteSector[] = L"mute.timed", kSleepSector[] = L"sleep.timer";

class TimerSector : public SectorAction {
public:
    // What both sectors hold. When the last of them goes, SoundHUD exits.
    struct Open {
        explicit Open(std::shared_ptr<Timers> t) : timers(std::move(t)) {}
        ~Open() { timers->Close(); }
        const std::shared_ptr<Timers> timers;
    };

    TimerSector(Services& services, std::shared_ptr<Open> open, TimerKind kind)
        : services_(services), open_(std::move(open)), timers_(*open_->timers), kind_(kind) {}

    const std::shared_ptr<Timers>& Shared() const { return open_->timers; }

    wheel::Item Describe(HWND) override {
        // The time goes on while the wheel is held open.
        if (!watch_) watch_ = timers_.Watch([this] { services_.sectorsChanged(); });
        const TimerState now = timers_.Now(kind_);
        wheel::Item item{.label = Label(), .glyph = GlyphOf(kind_), .on = now.on};
        if (!now.on) item.detail = Tr(Str::Minutes, timers_.Minutes(kind_));
        else item.detail = now.muted ? Tr(Str::MutedValue) : Tr(Str::TimeLeft, Words(Shown(now.left)));
        return item;
    }

    // From what it was started with the last time: away from the user for longer, as far as there is.
    bool Scroll(int steps, wheel::Center* center) override {
        if (steps) {
            const int minutes = picked_.value_or(timers_.Minutes(kind_));
            const int last = static_cast<int>(std::size(kTimerMinutes)) - 1;
            const int at = static_cast<int>(std::find(std::begin(kTimerMinutes), std::end(kTimerMinutes), minutes) - std::begin(kTimerMinutes));
            picked_ = kTimerMinutes[std::clamp(at + steps, 0, last)];
        }
        if (!picked_) return false;
        // The middle is too small for "120 min" in the size of its value.
        const TimeParts parts = PartsOf({*picked_, true});
        *center = {parts.number, parts.unit};
        return true;
    }

    void Dismiss() override {
        picked_.reset();
        watch_.reset();
    }

    void Run(HWND foreground) override {
        const std::optional<int> picked = picked_;
        Dismiss();
        if (picked) timers_.Start(kind_, *picked, foreground);
        else if (timers_.Now(kind_).on) timers_.Stop(kind_, foreground);
        else timers_.Start(kind_, timers_.Minutes(kind_), foreground);
    }

private:
    const std::wstring& Label() const { return NameOf(kind_); }

    Services& services_;
    const std::shared_ptr<Open> open_;
    Timers& timers_;
    const TimerKind kind_;
    std::optional<int> picked_;
    std::shared_ptr<void> watch_;
};

}  // namespace

std::shared_ptr<Timers> RegisterTimers(Services& services, Actions& actions, Timers::Parts parts) {
    const auto open = std::make_shared<TimerSector::Open>(std::make_shared<Timers>(services, std::move(parts)));
    actions.Add(kMuteSector, std::make_unique<TimerSector>(services, open, TimerKind::Mute));
    actions.Add(kSleepSector, std::make_unique<TimerSector>(services, open, TimerKind::Sleep));
    return open->timers;
}

std::shared_ptr<Timers> RegisterTimers(Services& services, Actions& actions, const std::shared_ptr<audio::Sessions>& sessions) {
    const bool shortMinutes = wcsstr(GetCommandLineW(), L" --short-minutes") != nullptr;
    if (shortMinutes) Log(L"--short-minutes: a minute of a timer lasts a second");
    return RegisterTimers(services, actions, {WindowsTimersSystem(), WindowsPlayers(), sessions, shortMinutes ? 1.0 : 60.0});
}

std::shared_ptr<Timers> TimersOf(const Actions& actions) {
    const auto* sector = dynamic_cast<const TimerSector*>(actions.Find(kMuteSector));
    return sector ? sector->Shared() : nullptr;
}

}  // namespace soundhud
