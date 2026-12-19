#include "features/scenes.h"

#include <algorithm>
#include <map>
#include <set>

#include "core/as_user.h"
#include "core/log.h"
#include "core/tr.h"

namespace soundhud {

using audio::Listing;
using ui::Notice;

namespace {

constexpr wchar_t kSection[] = L"scenes";  // in settings.json, and in state.json
constexpr wchar_t kComing[] = L"on", kGoing[] = L"off";

// How long a device is held at no volume, at most, while programs move to it: most are there within a tenth of this.
constexpr double kMoving = 0.6;
// How long exiting may take to give a device its volume back. The next start does it otherwise.
constexpr DWORD kExitMs = 2000;

std::wstring Percent(float volume) { return std::to_wstring(static_cast<int>(volume * 100 + 0.5f)) + L"%"; }

std::wstring And(const std::wstring& text, const std::wstring& more) { return Tr(Str::AndAlso, text, more); }

std::wstring Describe(const SceneDevices::Plan& plan) {
    std::wstring text;
    if (plan.mute) text += *plan.mute ? L" microphone muted;" : L" microphone opened;";
    for (const SoundChange& c : plan.down) text += L" " + c.device + L" down to " + Percent(*c.volume) + L";";
    if (plan.output) text += L" output " + plan.output->device + L";";
    if (plan.input) text += L" input " + plan.input->device + L";";
    for (const SoundChange& c : plan.up) text += L" " + c.device + L" up to " + Percent(*c.volume) + L";";
    return text;
}

}  // namespace

// A change that is going on.
struct Scenes::Going {
    std::optional<SoundScene> to;  // none: the scene that is on goes
    SoundScene about;              // that is said
    HWND window = nullptr;

    // It was cut short while the device that plays was at no volume, by the end of the SoundHUD before this one.
    bool resumed = false;

    // Nothing has been changed yet: it waits for devices that are missing.
    bool waiting = false;
    SceneDevices::Needs missing;
    std::vector<std::shared_ptr<void>> watches;

    SceneDevices::Plan plan;
    Present now;  // at first as it was before, and then with what has been changed
    std::vector<std::wstring> failed;
    std::optional<audio::MicOutcome> microphone;  // what came of it

    // The programs, from the moment on when the devices have been switched.
    bool apps = false, appsDone = false;
    std::set<DWORD> moving;  // the processes that play on the device before
    std::set<DWORD> silent;  // those of them that SoundHUD keeps silent for a while
    bool expects = false;    // and some of them may come up on the other device with what a scene has given them
    bool late = false;       // they have had their time
    std::shared_ptr<void> timeout;
};

Scenes::Scenes(Services& services, Parts parts)
    : services_(services), parts_(std::move(parts)),
      silenced_([solo = parts_.solo](const audio::Session& s) { return solo->Silenced(s); }) {
    // Who is to be heard again may have waited for the end of Solo. That changes no session where everybody was muted anyway.
    soloWatch_ = parts_.solo->Watch(Alive([this] {
        if (listening_ && !parts_.solo->On()) ReadSessions();
    }));
    Load();
}

Scenes::~Scenes() { Close(); }

// ---------------------------------------------------------------- which there are

std::vector<SoundScene> Scenes::All() const {
    std::vector<SoundScene> all = ReadScenes(services_.settings.Root()[kSection]);
    const std::wstring on = On();
    if (on_ && on_->id == on && std::none_of(all.begin(), all.end(), [&](const SoundScene& s) { return s.id == on; })) {
        all.push_back(*on_);
        all.back().place = SIZE_MAX;
    }
    return all;
}

std::optional<SoundScene> Scenes::Find(const std::wstring& id) const {
    for (SoundScene& s : All())
        if (s.id == id) return std::move(s);
    return std::nullopt;
}

std::wstring Scenes::On() const {
    if (next_) return next_->first;
    if (going_) return going_->to ? going_->to->id : L"";
    return on_ ? on_->id : L"";
}

std::wstring Scenes::Last() const {
    const std::vector<SoundScene> all = All();
    for (const SoundScene& s : all)
        if (s.id == last_) return last_;
    return all.empty() ? L"" : all.front().id;
}

// ---------------------------------------------------------------- one change after the other

void Scenes::TurnOn(const std::wstring& id, HWND window) {
    if (id != On()) Turn(id, window);
}

void Scenes::TurnOff(HWND window) {
    if (!On().empty()) Turn({}, window);
}

void Scenes::Turn(std::wstring to, HWND window) {
    if (closed_) return;
    if (going_ && going_->waiting) {
        // Only what was wished last counts.
        going_.reset();
        if (to == On()) return Next();
    }
    if (going_) {
        next_.emplace(std::move(to), window);
        Tell();
        return;
    }
    std::optional<SoundScene> scene = to.empty() ? std::nullopt : Find(to);
    if (!scene && (!to.empty() || !on_)) return;
    going_ = std::make_unique<Going>();
    going_->about = scene ? *scene : *on_;
    going_->to = std::move(scene);
    going_->window = window;
    const bool microphone = devices_.HasMicrophone() || (going_->to && going_->to->muted);
    Look(microphone, [this, microphone](const Present& now) { Await(now, microphone); });
    Tell();
}

void Scenes::Await(const Present& now, bool microphone) {
    outputsThere_.Look(now.outputs, Now(), outputWatch_ != nullptr);
    inputsThere_.Look(now.inputs, Now(), inputWatch_ != nullptr);
    going_->missing = devices_.NeedsFor(going_->to ? &*going_->to : nullptr);
    double wait = 0;
    std::wstring ids;
    const auto look = [&](std::vector<SoundScene::Device>& needs, const Presence& there) {
        std::erase_if(needs, [&](const SoundScene::Device& d) {
            const double more = there.Wait(d.id, Now());
            wait = std::max(wait, more);
            if (more > 0) ids += L" " + d.id;
            return more <= 0;
        });
    };
    look(going_->missing.outputs, outputsThere_);
    look(going_->missing.inputs, inputsThere_);
    if (wait <= 0) return Begin(now);

    Log(L"scenes: missing:%ls; that has %.1f s to come back", ids.c_str(), wait);
    going_->waiting = true;
    const auto goOn = [this, microphone] {
        going_->waiting = false;
        Look(microphone, [this](const Present& then) {
            going_->watches.clear();
            going_->timeout.reset();
            outputsThere_.Look(then.outputs, Now(), false);
            inputsThere_.Look(then.inputs, Now(), false);
            Begin(then);
        });
    };
    const auto changed = [this, goOn](std::vector<SoundScene::Device> SceneDevices::Needs::*which) {
        return Alive([this, goOn, which](const audio::DeviceList& devices) {
            if (!going_ || !going_->waiting) return;
            SceneDevices::Needs& missing = going_->missing;
            std::erase_if(missing.*which, [&](const SoundScene::Device& d) { return audio::Meant(d.id, d.name, devices) != nullptr; });
            if (missing.outputs.empty() && missing.inputs.empty()) goOn();
        });
    };
    going_->timeout = parts_.system->After(wait, Alive([this, goOn] {
        if (going_ && going_->waiting) goOn();
    }));
    going_->watches = {parts_.outputs->Watch(changed(&SceneDevices::Needs::outputs)), parts_.microphone.inputs->Watch(changed(&SceneDevices::Needs::inputs))};
}

void Scenes::Resume(bool on) {
    going_ = std::make_unique<Going>();
    going_->resumed = true;
    going_->about = *on_;
    if (on) going_->to = on_;
    Look(false, [this](const Present& now) {
        going_->now = now;
        going_->plan.up = devices_.ToRaise();
        const std::wstring output = DefaultsIn(now.outputs).device;
        const bool plays = std::any_of(going_->plan.up.begin(), going_->plan.up.end(), [&](const SoundChange& c) { return c.device == output; });
        Log(L"scenes: SoundHUD ended while %ls was on its way, with a device at no volume%ls", on_->id.c_str(), plays ? L"" : L" that does not play");
        if (!plays) return Raise();
        apps_.Want(going_->to ? on_->apps : std::nullopt);
        SetApps();
    });
}

void Scenes::Begin(const Present& now) {
    going_->now = now;
    const SoundScene* to = going_->to ? &*going_->to : nullptr;

    // Programs that play move to another output device with the volumes they had there the last time, and nobody can set
    // those before they are there. The same goes for whatever Solo or a timer keeps silent.
    const std::wstring output = DefaultsIn(now.outputs).device;
    for (const audio::Session& s : now.sessions.sessions)
        if (s.active && s.device == output && s.pid) (s.muted && silenced_(s) ? going_->silent : going_->moving).insert(s.pid);
    going_->moving.insert(going_->silent.begin(), going_->silent.end());
    const bool others = (to && to->apps) || apps_.Owes() || !going_->silent.empty() || parts_.timers->Now(TimerKind::Mute).on ||
                        parts_.timers->Now(TimerKind::Sleep).muted;

    const SceneDevices devices = devices_;
    const SceneApps apps = apps_;
    const std::optional<SoundScene> on = on_;
    const bool unfinished = unfinished_;
    going_->plan = devices_.Turn(
        to, now, {.limit = [this](const std::wstring& id) { return Limit(id); }, .now = Now(), .hold = others && !going_->moving.empty()});
    apps_.Want(to ? to->apps : std::nullopt);
    going_->expects = parts_.carries && going_->plan.output && going_->plan.output->device != output &&
                      apps_.Expect(now.sessions.sessions, silenced_, output, going_->plan.output->device);
    apps_.Known(now.sessions.sessions);
    unfinished_ = false;
    if (to) on_ = *to;
    Log(L"scenes: %ls%ls", to ? (to->id + L" comes on;").c_str() : (on_->id + L" goes;").c_str(), Describe(going_->plan).c_str());
    // In the file before anything is changed. A scene that goes does so all the same: what is in the file then is what it
    // was to give back before, and that is right until it has.
    if (!Write() && to) {
        Log(L"scenes: not turned on, because state.json could not be written");
        devices_ = devices;
        apps_ = apps;
        on_ = on;
        unfinished_ = unfinished;
        Say(Tr(Str::CouldNotTurnOnScene), Notice::Tone::Quiet);
        return Next();
    }
    if (going_->expects) expecting_.reset();  // these get a time of their own

    if (!going_->plan.mute.value_or(false)) return Lower();
    const auto done = Alive([this](audio::MicOutcome outcome) {
        going_->microphone = outcome;
        Lower();
    });
    if (going_->plan.forNow) parts_.microphone.microphone->MuteForNow(done);
    else parts_.microphone.microphone->SetMuted(true, done);
}

void Scenes::Lower() {
    // No scene has the microphone open any more.
    if (!going_->to || going_->to->muted.value_or(true)) parts_.microphone.microphone->Return();
    SetVolumes(going_->plan.down, [this] {
        SceneDevices::Plan& plan = going_->plan;
        if (plan.output) {
            // One that cannot be turned down does not get to play.
            const std::wstring id = plan.output->device;
            const DeviceSounds now = AsSet(sounds_);
            const auto same = [&](const SoundChange& c) { return c.device == id; };
            const auto down = std::find_if(plan.down.begin(), plan.down.end(), same);
            const DeviceSound* d = now.Find(id);
            if (down != plan.down.end() && d && d->volume > *down->volume + 0.01f) {
                Log(L"scenes: %ls cannot be turned down, and is not switched to", id.c_str());
                for (const audio::Device& one : going_->now.outputs)
                    if (one.id == id) going_->failed.push_back(audio::OutputName(one, going_->now.outputs));
                std::erase_if(plan.up, same);
                plan.output.reset();
                plan.held = false;
            }
        }
        Switch();
    });
}

void Scenes::Switch() {
    const auto input = [this] {
        if (!going_->plan.input) return Switched();
        parts_.microphone.inputs->Set(going_->plan.input->device, going_->plan.input->calls, Alive([this](const audio::InputList& after) {
            going_->now.inputs = after;
            Switched();
        }));
    };
    if (!going_->plan.output) return input();
    parts_.outputs->Set(going_->plan.output->device, going_->plan.output->calls, Alive([this, input](const audio::OutputList& after) {
        going_->now.outputs = after;
        input();
    }));
}

void Scenes::Switched() {
    const SceneDevices::Plan& plan = going_->plan;
    const auto check = [this](const std::optional<Defaults>& wanted, const audio::DeviceList& devices) {
        if (!wanted || DefaultsIn(devices).device == wanted->device) return;
        for (const audio::Device& d : devices)
            if (d.id == wanted->device) going_->failed.push_back(audio::OutputName(d, devices));
    };
    check(plan.output, going_->now.outputs);
    check(plan.input, going_->now.inputs);

    // Now, and not once everything is done: it is as good as done, and whoever has asked for it is waiting.
    std::wstring text = Tr(going_->to ? Str::SceneOn : Str::SceneOff);
    if (plan.mute && !*plan.mute && !parts_.microphone.microphone->TalkKey()) text = And(text, Tr(Str::MicrophoneUnmutedInSentence));
    for (const std::wstring& name : going_->failed) text = And(text, Tr(Str::CouldNotSwitchToInSentence, name));
    for (const std::wstring& name : plan.away) text = And(text, Tr(Str::DisconnectedInSentence, name));
    std::vector<std::wstring> names = going_->failed;
    names.insert(names.end(), plan.away.begin(), plan.away.end());
    Say(text, Notice::Tone::Plain, std::move(names));
    if (plan.mute.value_or(false)) parts_.microphone.microphone->SayIfNot(true, *going_->microphone, going_->window);
    SetApps();
}

void Scenes::SetApps() {
    if (going_->expects) WaitForApps();
    if (!apps_.Wants() && !apps_.Owes() && !going_->plan.held) {
        going_->appsDone = true;
        return Raise();
    }
    going_->apps = true;
    if (going_->plan.held)
        going_->timeout = parts_.system->After(kMoving, Alive([this] {
            going_->late = true;
            ReadSessions();
        }));
    if (!listening_) listening_ = parts_.sessions->Subscribe(Alive([this](const Listing& l) { OnSessions(l); }));
    ReadSessions();
}

void Scenes::AppsMaybeSet(const Listing& list) {
    if (going_->plan.held && !going_->late) {
        const std::wstring& device = going_->plan.output->device;
        std::set<DWORD> moving = going_->moving;
        for (const audio::Session& s : list.sessions) {
            if (s.device != device) continue;
            if (!s.muted && going_->silent.count(s.pid)) return;
            moving.erase(s.pid);
        }
        if (!moving.empty()) return;
        const DeviceSound* d = sounds_.Find(device);
        if ((parts_.timers->Now(TimerKind::Mute).on || parts_.timers->Now(TimerKind::Sleep).muted) && d && !d->muted) return;
    }
    going_->apps = false;
    going_->appsDone = true;
    going_->timeout.reset();
    Raise();
}

void Scenes::WaitForApps() {
    Log(L"scenes: apps may come to the other device with what the scene has given them, for %.0f s", SceneApps::kComes);
    expecting_ = parts_.system->After(SceneApps::kComes, Alive([this] {
        expecting_.reset();
        Log(L"scenes: not every app has come to the other device");
        apps_.ExpectNobody();
        Write();
        Settle();
    }));
}

void Scenes::Raise() {
    SetVolumes(going_->plan.up, [this] { Open(); });
}

void Scenes::Open() {
    const SceneDevices::Plan& plan = going_->plan;
    if (plan.rest) parts_.microphone.microphone->GiveBackRest();
    if (plan.mute.value_or(true)) return End();
    const auto done = Alive([this](audio::MicOutcome outcome) {
        going_->microphone = outcome;
        parts_.microphone.microphone->SayIfNot(false, outcome, going_->window);
        End();
    });
    if (plan.asBefore) parts_.microphone.microphone->GiveBack(done);
    else parts_.microphone.microphone->Lend(done);
}

void Scenes::End() {
    if (going_->resumed) {
        // The rest of the scene before counts as what it is: on, or on its way back. What is still to be given back is so
        // when it goes.
        if (heard_) devices_.Raised(sounds_);
        unfinished_ = !going_->appsDone || !going_->to;
        going_.reset();
        Write();
        return Next();
    }
    const SoundScene* to = going_->to ? &*going_->to : nullptr;
    Present& now = going_->now;
    if (heard_) now.sounds = AsSet(sounds_);
    if (going_->microphone == audio::MicOutcome::Done) now.muted = going_->plan.mute;
    devices_.Turned(to, now);
    on_ = going_->to;
    if (on_) last_ = on_->id;
    outputs_ = now.outputs;
    going_.reset();
    Write();
    Log(L"scenes: %ls", on_ ? (on_->id + L" is on").c_str() : L"as before");
    Next();
}

void Scenes::Next() {
    going_.reset();
    if (const auto next = std::exchange(next_, {}); next && next->first != On()) Turn(next->first, next->second);
    if (going_) return;
    Settle();
    // Nobody has looked at the programs while the devices got their volumes.
    if (listening_) ReadSessions();
    Tell();
    for (const std::function<void()>& then : std::exchange(whenStill_, {})) WhenStill(then);
}

void Scenes::Say(const std::wstring& text, Notice::Tone tone, std::vector<std::wstring> names) {
    services_.notices.Show({.title = going_->about.Label(),
                            .text = text,
                            .glyph = going_->about.Glyph(),
                            .tone = tone,
                            .window = going_->window,
                            .names = std::move(names)});
}

void Scenes::SetVolumes(std::vector<SoundChange> changes, std::function<void()> then) {
    bool put = false;
    std::erase_if(changes, [&](SoundChange& c) {
        c.volume = std::min(*c.volume, Limit(c.device));
        // A timer has it down at the moment, and gives it back later: then it gives this back.
        const bool later = parts_.timers->SetVolumeToCome(c.device, *c.volume);
        put |= later;
        return later;
    });
    if (put) services_.state.Save();
    if (changes.empty()) return then();
    WhenHeard([this, changes = std::move(changes), then = std::move(then)] {
        then_ = then;
        asked_ = parts_.system->Apply(changes);
    });
}

// ---------------------------------------------------------------- what is there

void Scenes::Look(bool microphone, std::function<void(const Present&)> done) {
    const auto now = std::make_shared<Present>();
    const auto sessions = Alive([this, now, done = std::move(done)] {
        now->sounds = AsSet(sounds_);
        parts_.sessions->Read(nullptr, Alive([now, done](const Listing& l) {
            now->sessions = l;
            done(*now);
        }));
    });
    const auto sounds = Alive([this, now, microphone, sessions] {
        if (microphone) now->muted = MicrophoneMuted();
        WhenHeard(sessions);
    });
    parts_.outputs->Look(Alive([this, now, microphone, sounds](const audio::OutputList& outputs) {
        now->outputs = outputs;
        parts_.microphone.inputs->Look(Alive([this, now, microphone, sounds](const audio::InputList& inputs) {
            now->inputs = inputs;
            Follow(&now->outputs, &now->inputs);
            if (microphone) parts_.microphone.microphone->WhenKnown(sounds);
            else sounds();
        }));
    }));
}

bool Scenes::Follow(const audio::OutputList* outputs, const audio::InputList* inputs) {
    static const audio::DeviceList kNone;
    for (SoundScene* scene : {on_ ? &*on_ : nullptr, going_ && going_->to ? &*going_->to : nullptr})
        if (scene) soundhud::Follow(outputs ? *outputs : kNone, inputs ? *inputs : kNone, scene);
    bool any = outputs && devices_.FollowOutputs(*outputs);
    any |= outputs && apps_.Follow(*outputs);
    any |= inputs && devices_.FollowInputs(*inputs);
    return any;
}

void Scenes::WhenHeard(std::function<void()> then) {
    if (hearing_ && heard_) return then();
    onHeard_.push_back(std::move(then));
    if (!hearing_) hearing_ = parts_.system->Watch(Alive([this](const DeviceSounds& now) { OnSounds(now); }));
}

void Scenes::OnSounds(const DeviceSounds& sounds) {
    sounds_ = sounds;
    heard_ = true;
    for (const std::function<void()>& then : std::exchange(onHeard_, {})) then();
    if (then_) {
        if (sounds_.applied < asked_) return;
        std::exchange(then_, {})();
        return;
    }
    if (going_) {
        // What AppsMaybeSet waits for may be this.
        if (going_->apps) ReadSessions();
        return;
    }
    // What is owed to a device that was not there.
    if (!hearing_ || !devices_.OwesVolumes()) return;
    std::vector<SoundChange> changes = devices_.GiveBack(AsSet(sounds_), on_.has_value());
    for (const SoundChange& c : changes) Log(L"scenes: %ls gets back %ls", c.device.c_str(), Percent(*c.volume).c_str());
    Write();
    if (changes.empty()) return Settle();
    SetVolumes(std::move(changes), [this] { OnSounds(DeviceSounds(sounds_)); });
}

DeviceSounds Scenes::AsSet(DeviceSounds sounds) const {
    for (DeviceSound& d : sounds.devices) d.volume = parts_.timers->VolumeToCome(d.id).value_or(d.volume);
    return sounds;
}

std::optional<bool> Scenes::MicrophoneMuted() const {
    switch (parts_.microphone.microphone->Now()) {
    case Microphone::State::Muted: return true;
    // With a key to talk it is open whenever somebody wants it to be.
    case Microphone::State::Open:
    case Microphone::State::Waiting:
    case Microphone::State::Talking: return false;
    default: return std::nullopt;
    }
}

// ---------------------------------------------------------------- while a scene is on

void Scenes::Settle() {
    if (closed_ || going_) return;
    const auto keep = [](auto& watch, bool wanted, auto start) {
        if (!wanted) watch.reset();
        else if (!watch) watch = start();
    };
    // What is owed to a device that is away may be owed to one with another id by the time it is back.
    keep(outputWatch_, on_ ? devices_.HasOutput() || apps_.Wants() : devices_.OwesVolumes() || apps_.Owes(), [this] {
        return parts_.outputs->Watch(Alive([this](const audio::OutputList& devices) {
            const bool another = DefaultsIn(devices).device != DefaultsIn(outputs_).device;
            outputs_ = devices;
            outputsThere_.Look(devices, Now(), true);
            if (going_) return;
            const bool moved = Follow(&devices, nullptr);
            devices_.LookAtOutputs(devices, Now());
            Keep();
            // Which sessions count depends on the device.
            if ((another || moved) && listening_) ReadSessions();
            if (moved && hearing_ && heard_ && !then_) OnSounds(DeviceSounds(sounds_));
        }));
    });
    keep(inputWatch_, on_ && devices_.HasInput(), [this] {
        return parts_.microphone.inputs->Watch(Alive([this](const audio::InputList& devices) {
            inputsThere_.Look(devices, Now(), true);
            if (going_) return;
            Follow(nullptr, &devices);
            devices_.LookAtInputs(devices, Now());
            Keep();
        }));
    });
    keep(microphoneWatch_, on_ && devices_.HasMicrophone(), [this] {
        return parts_.microphone.microphone->Watch(Alive([this] {
            if (going_) return;
            devices_.LookAtMicrophone(MicrophoneMuted());
            Keep();
        }));
    });
    keep(hearing_, devices_.Holds() || (!on_ && devices_.OwesVolumes()),
         [this] { return parts_.system->Watch(Alive([this](const DeviceSounds& now) { OnSounds(now); })); });
    if (!hearing_) heard_ = false;
    keep(listening_, !unfinished_ && (apps_.Wants() || apps_.Owes()),
         [this] { return parts_.sessions->Subscribe(Alive([this](const Listing& l) { OnSessions(l); })); });
}

void Scenes::ReadSessions() {
    parts_.sessions->Read(nullptr, Alive([this](const Listing& l) { OnSessions(l); }));
}

void Scenes::OnSessions(const Listing& list) {
    // Read before our last change was carried out: one that has it follows.
    if (list.applied < applied_ || !listening_) return;
    if (going_ && !going_->apps) return;
    // SoundHUD has only just started, and does not know yet which device plays.
    if (!going_ && apps_.Wants() && outputs_.empty()) return;
    if (Act(list)) return;
    if (going_) AppsMaybeSet(list);
    else if (!apps_.Wants() && !apps_.Owes()) Settle();
}

// Returns whether something is being changed; a list follows then.
bool Scenes::Act(const Listing& list) {
    std::vector<audio::Change> changes =
        apps_.Look(list.sessions, silenced_,
                   {.output = DefaultsIn(going_ ? going_->now.outputs : outputs_).device, .now = Now(), .startsAt = parts_.startsAt, .moving = going_ ? &going_->moving : nullptr,
                    .solo = parts_.solo->On(), .carries = parts_.carries});
    apps_.Follow(going_ ? going_->now.outputs : outputs_);  // the new records get the names of their devices
    if (!apps_.Expects()) expecting_.reset();
    if (!Write()) {
        Log(L"scenes: %zu apps are left as they are, because state.json could not be written", changes.size());
        apps_.TakeBack();
        return false;
    }
    if (changes.empty()) return false;
    std::wstring what;
    for (const audio::Change& c : changes)
        for (const audio::Session& s : list.sessions)
            if (s.instance == c.instance)
                what += L" " + s.name + L" (" + std::to_wstring(s.pid) + L") " +
                        (c.volume ? Percent(*c.volume) : std::wstring(*c.muted ? L"muted" : L"unmuted")) + L";";
    Log(L"scenes:%ls", what.c_str());
    // In this order, though not all through the same door.
    for (auto next = changes.begin(); next != changes.end();) {
        const bool forGood = parts_.forGood && apps_.ForGood(*next);
        const auto end = std::find_if(next, changes.end(), [&](const audio::Change& c) { return (parts_.forGood && apps_.ForGood(c)) != forGood; });
        applied_ = (forGood ? parts_.forGood : parts_.sessions)->Apply({next, end});
        next = end;
    }
    // The rules have put down now what is for now and nobody's wish. If that were missing after a crash, they would take a
    // volume of the scene's for one.
    services_.state.Save();
    return true;
}

// ---------------------------------------------------------------- making them

namespace {

void CopyPart(const SoundScene& from, ScenePart part, SoundScene* to) {
    switch (part) {
    case ScenePart::Output: to->output = from.output; return;
    case ScenePart::Volume: to->volume = from.volume; return;
    case ScenePart::Input: to->input = from.input; return;
    case ScenePart::Microphone: to->muted = from.muted; return;
    case ScenePart::Apps: to->apps = from.apps; return;
    }
}

}  // namespace

void Scenes::WhenStill(std::function<void()> then) {
    if (going_) whenStill_.push_back(std::move(then));
    else then();
}

void Scenes::Add(const SceneIcon& icon, std::function<void()> done) {
    if (closed_) return;
    WhenStill([this, &icon, done = std::move(done)] {
        Look(true, [this, &icon, done](const Present& now) {
            const SoundScene from = SceneOf(now, silenced_);
            SoundScene scene = NewScene(All(), icon);
            for (const ScenePart part : kSceneParts) CopyPart(from, part, &scene);
            Log(L"scenes: %ls is new", scene.id.c_str());
            Change(AddScene(services_.settings.Root()[kSection], scene));
            if (done) done();
        });
    });
}

void Scenes::Update(const std::wstring& id, std::function<void()> done) {
    const std::optional<SoundScene> scene = Find(id);
    if (!scene) return;
    std::vector<ScenePart> parts;
    for (const ScenePart part : kSceneParts)
        if (scene->Has(part)) parts.push_back(part);
    Take(id, std::move(parts), std::move(done));
}

void Scenes::AddPart(const std::wstring& id, ScenePart part, std::function<void()> done) { Take(id, {part}, std::move(done)); }

void Scenes::Take(const std::wstring& id, std::vector<ScenePart> parts, std::function<void()> done) {
    if (closed_) return;
    WhenStill([this, id, parts = std::move(parts), done = std::move(done)] {
        const bool microphone = std::find(parts.begin(), parts.end(), ScenePart::Microphone) != parts.end();
        Look(microphone, [this, id, parts, microphone, done](const Present& now) {
            const std::optional<SoundScene> scene = Find(id);
            if (!scene) return;
            SoundScene from = SceneOf(now, silenced_);
            if (microphone) AddMicrophone(now, &from);
            json::Value all = services_.settings.Root()[kSection];
            const bool on = on_ && on_->id == id && !going_;
            for (const ScenePart part : parts) {
                // There is none of it at the moment, so what the scene has stays.
                if (!from.Has(part)) continue;
                all = SetScenePart(all, *scene, from, part);
                if (!on) continue;
                devices_.Renew(*on_, now, part);
                if (part == ScenePart::Microphone && devices_.OpensMicrophone()) parts_.microphone.microphone->BecomesForNow();
                if (part == ScenePart::Apps) {
                    if (on_->apps) apps_.Renew(*from.apps, now.sessions.sessions, silenced_);
                    else apps_.Want(from.apps);
                }
                CopyPart(from, part, &*on_);
            }
            if (on) {
                Write();
                Settle();
            }
            Change(std::move(all));
            if (done) done();
        });
    });
}

void Scenes::RemovePart(const std::wstring& id, ScenePart part) { PutBack(id, {}, part); }

void Scenes::PutBack(const std::wstring& id, const SoundScene& from, ScenePart part) {
    if (const std::optional<SoundScene> scene = Find(id)) Change(SetScenePart(services_.settings.Root()[kSection], *scene, from, part));
}

void Scenes::SetIcon(const std::wstring& id, const SceneIcon& icon) {
    const std::optional<SoundScene> scene = Find(id);
    if (!scene) return;
    services_.settings.Set(kSection, SetSceneIcon(services_.settings.Root()[kSection], *scene, icon));
    if (const std::optional<SoundScene> now = Find(id); now && on_ && on_->id == id) {
        on_->icon = now->icon;
        on_->number = now->number;
        Keep();
    }
    Change(services_.settings.Root()[kSection]);
}

void Scenes::Remove(const std::wstring& id, HWND window) {
    const std::optional<SoundScene> scene = Find(id);
    if (!scene) return;
    if (id == On()) TurnOff(window);
    Log(L"scenes: %ls is removed", id.c_str());
    Change(RemoveScene(services_.settings.Root()[kSection], scene->place));
}

// ---------------------------------------------------------------- what is kept

void Scenes::Load() {
    const json::Value* all = services_.state.Root().Find(kSection);
    if (!all) return;
    last_ = (*all)[L"last"].AsString();
    if (const std::vector<SoundScene> on = ReadScenes((*all)[L"on"]); !on.empty()) on_ = on.front();
    unfinished_ = on_ && all->Find(L"turning");
    const bool coming = (*all)[L"turning"].AsString() != kGoing;
    devices_.Load(*all);
    if (on_) apps_.Want(on_->apps);
    apps_.Load(*all, parts_.exists ? parts_.exists : as_user::MayExist);
    if (on_) Log(L"scenes: %ls is still on%ls", on_->id.c_str(), unfinished_ ? L", as far as it had come" : L"");
    else if (devices_.OwesVolumes() || apps_.Owes()) Log(L"scenes: devices or apps that were not there are still to get back what they had");
    if (unfinished_ && devices_.Holds()) return Resume(coming);
    Write();  // without what has been dropped
    Settle();
}

void Scenes::Put() {
    json::Value all = json::Value::Object();
    if (on_) {
        all.Set(L"on", AddScene({}, *on_).Items().front());
        if (going_ || unfinished_) all.Set(L"turning", going_ && !going_->to ? kGoing : kComing);
    }
    if (!last_.empty()) all.Set(L"last", last_);
    devices_.Save(&all);
    apps_.Save(&all);
    if (all.Members().empty() && !services_.state.Root().Find(kSection)) return;
    services_.state.Section(kSection) = std::move(all);
}

bool Scenes::Write() {
    Put();
    return services_.state.Save();
}

void Scenes::Keep() {
    Put();
    services_.state.SaveSoon();
}

void Scenes::Change(json::Value scenes) {
    services_.settings.Set(kSection, std::move(scenes));
    services_.settings.SaveSoon();
    Tell();
}

std::shared_ptr<void> Scenes::Watch(std::function<void()> changed) {
    auto watcher = std::make_shared<std::function<void()>>(std::move(changed));
    std::erase_if(watchers_, [](const auto& w) { return w.expired(); });
    watchers_.push_back(watcher);
    return watcher;
}

void Scenes::Tell() {
    const auto all = watchers_;  // a call may add one, or end one
    for (const auto& weak : all)
        if (const auto watcher = weak.lock()) (*watcher)();
    services_.sectorsChanged();
}

void Scenes::Close() {
    if (std::exchange(closed_, true)) return;
    alive_.reset();
    outputWatch_.reset(), inputWatch_.reset(), microphoneWatch_.reset(), soloWatch_.reset(), hearing_.reset(), listening_.reset(), expecting_.reset();
    if (!going_) return;
    Log(L"scenes: SoundHUD exits while %ls", going_->to ? L"a scene comes on" : L"a scene goes");
    going_->timeout.reset();
    // Nothing can come back to the UI thread any more, so this waits.
    std::vector<SoundChange> changes = devices_.ToRaise();
    for (SoundChange& c : changes) c.volume = std::min(*c.volume, Limit(c.device));
    if (changes.empty()) {
        Write();
    } else if (const std::optional<DeviceSounds> now = parts_.system->ApplyAndWait(std::move(changes), kExitMs)) {
        devices_.Raised(*now);
        Write();
    } else {
        Log(L"scenes: the audio service does not answer; the device gets its volume at the next start");
    }
}

// ---------------------------------------------------------------- in words

std::wstring WordsFor(const SoundScene& scene, ScenePart part) {
    switch (part) {
    case ScenePart::Output: return scene.output ? scene.output->device.name : L"";
    case ScenePart::Volume: return scene.volume ? Percent(scene.volume->volume) : L"";
    case ScenePart::Input: return scene.input ? scene.input->device.name : L"";
    case ScenePart::Microphone: return scene.muted ? Tr(*scene.muted ? Str::MutedValue : Str::NotMuted) : L"";
    case ScenePart::Apps:
        if (!scene.apps || scene.apps->empty()) return L"";
        return scene.apps->size() == 1 ? Tr(Str::OneApp) : Tr(Str::SomeApps, scene.apps->size());
    }
    return {};
}

std::wstring WordsFor(const SoundScene& scene) {
    std::wstring text;
    const auto add = [&](const std::wstring& more) {
        if (!more.empty()) text += (text.empty() ? L"" : Tr(Str::ListSeparator)) + more;
    };
    add(WordsFor(scene, ScenePart::Output));
    if (scene.volume) {
        const bool same = scene.output && scene.output->device.id == scene.volume->device.id;
        const std::wstring percent = WordsFor(scene, ScenePart::Volume);
        if (same) text += L" " + percent;
        else add(scene.volume->device.name + L" " + percent);
    }
    add(WordsFor(scene, ScenePart::Input));
    if (scene.muted) add(Tr(Str::MicrophoneIs, Tr(Str::Microphone), WordsFor(scene, ScenePart::Microphone)));
    add(WordsFor(scene, ScenePart::Apps));
    return text;
}

// ---------------------------------------------------------------- the sectors

namespace {

constexpr wchar_t kSector[] = L"scene", kPanel[] = L"scenes";
constexpr wchar_t kUnknown = 0xE9CE, kAdd = 0xE710;

// What all the sectors hold. When the last of them goes, SoundHUD exits.
struct Shared {
    explicit Shared(std::shared_ptr<Scenes> s) : scenes(std::move(s)) {}
    ~Shared() { scenes->Close(); }
    const std::shared_ptr<Scenes> scenes;
};

// The one used last, or whichever was scrolled to.
class ChooseScene : public SectorAction {
public:
    ChooseScene(Services& services, std::shared_ptr<Shared> shared) : services_(services), shared_(std::move(shared)), scenes_(*shared_->scenes) {}

    wheel::Item Describe(HWND) override {
        const std::wstring on = scenes_.On();
        const std::optional<SoundScene> scene = scenes_.Find(on.empty() ? scenes_.Last() : on);
        if (!scene) return {Tr(Str::AddScene), kAdd};
        return {.label = Tr(Str::WheelScene), .glyph = scene->Glyph(), .on = !on.empty(), .detail = scene->Label()};
    }

    // Away from the user goes up the list, as everywhere.
    bool Scroll(int steps, wheel::Center* center) override {
        const std::vector<SoundScene> all = scenes_.All();
        if (all.empty()) return false;
        if (steps) {
            const std::wstring on = scenes_.On();
            const std::wstring from = !picked_.empty() ? picked_ : on.empty() ? scenes_.Last() : on;
            const int count = static_cast<int>(all.size());
            int at = 0;
            for (int i = 0; i < count; ++i)
                if (all[i].id == from) at = i;
            picked_ = all[((at - steps) % count + count) % count].id;
        }
        for (size_t i = 0; i < all.size(); ++i)
            if (all[i].id == picked_) {
                *center = {std::to_wstring(i + 1) + L"/" + std::to_wstring(all.size()), all[i].Label()};
                return true;
            }
        return false;
    }

    void Dismiss() override { picked_.clear(); }

    void Run(HWND foreground) override {
        const std::wstring picked = std::exchange(picked_, {});
        const std::wstring on = scenes_.On(), last = scenes_.Last();
        if (!picked.empty()) scenes_.TurnOn(picked, foreground);
        else if (!on.empty()) scenes_.TurnOff(foreground);
        else if (!last.empty()) scenes_.TurnOn(last, foreground);
        else services_.shell.ShowPanel(kPanel);
    }

private:
    Services& services_;
    const std::shared_ptr<Shared> shared_;
    Scenes& scenes_;
    std::wstring picked_;
};

class OneScene : public SectorAction {
public:
    OneScene(std::shared_ptr<Shared> shared, std::wstring id) : shared_(std::move(shared)), id_(std::move(id)) {}

    wheel::Item Describe(HWND) override {
        const std::optional<SoundScene> scene = shared_->scenes->Find(id_);
        if (!scene) return {std::wstring(kSector) + L"." + id_, kUnknown};
        return {.label = scene->Label(), .glyph = scene->Glyph(), .on = id_ == shared_->scenes->On()};
    }
    void Run(HWND foreground) override { shared_->scenes->Toggle(id_, foreground); }

private:
    const std::shared_ptr<Shared> shared_;
    const std::wstring id_;
};

// The sector of each scene there is when somebody asks for it, also of one that was made a moment ago.
class EachScene {
public:
    explicit EachScene(std::shared_ptr<Shared> shared) : shared_(std::move(shared)) {}

    SectorAction* Find(const std::wstring& sector) {
        constexpr std::wstring_view kBefore = L"scene.";
        if (!sector.starts_with(kBefore)) return nullptr;
        const std::wstring id = sector.substr(kBefore.size());
        if (!shared_->scenes->Find(id)) return nullptr;
        std::unique_ptr<OneScene>& one = sectors_[id];
        if (!one) one = std::make_unique<OneScene>(shared_, id);
        return one.get();
    }

private:
    const std::shared_ptr<Shared> shared_;
    std::map<std::wstring, std::unique_ptr<OneScene>> sectors_;
};

}  // namespace

std::shared_ptr<Scenes> RegisterScenes(Services& services, Actions& actions, Scenes::Parts parts) {
    const auto shared = std::make_shared<Shared>(std::make_shared<Scenes>(services, std::move(parts)));
    actions.Add(kSector, std::make_unique<ChooseScene>(services, shared));
    actions.AddFinder([each = std::make_shared<EachScene>(shared)](const std::wstring& id) { return each->Find(id); });
    return shared->scenes;
}

}  // namespace soundhud
