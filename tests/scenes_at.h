// Scenes on a computer that does not exist: devices, programs, a microphone and a clock made up for the purpose, which hang
// together as the real ones do. For the tests of everything that shows or changes scenes, and for the tools that draw it.
//
// It has the properties of Windows that matter here. A program that plays moves to another default device and has the volume
// and the mute there that it had on that device the last time. Both are remembered for the next process of that program.
// With `carries` it does as Windows 11 does: the program has what it had on the device before.
//
// A UiThread (posted.h) has to be there.
#pragma once

#include <windows.h>

#include <algorithm>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/store.h"
#include "fake_mics.h"
#include "fake_outputs.h"
#include "fake_players.h"
#include "fake_sessions.h"
#include "fake_timers.h"
#include "features/ab.h"
#include "features/microphone.h"
#include "features/scenes.h"
#include "features/silencer.h"
#include "features/solo.h"
#include "features/timers.h"
#include "posted.h"
#include "rules/rules.h"

inline constexpr wchar_t kGame[] = L"C:\\Games\\game.exe", kMusic[] = L"C:\\Music\\music.exe", kChat[] = L"C:\\Chat\\chat.exe";

class ScenesAt {
public:
    // A program on its way to another device: what it had on the one before, and when it is there.
    struct Coming {
        soundhud::audio::Session was;
        std::wstring to;
        double at = 0;
    };
    // Everything at one moment: the computer, and state.json.
    struct Moment {
        std::string state;
        std::vector<soundhud::audio::Session> world;
        std::map<std::wstring, bool> muted;
        std::map<std::wstring, float> volumes;
        std::map<std::wstring, soundhud::DeviceSound> sounds;
        std::wstring current;
        soundhud::audio::DeviceList outputs, inputs;
        std::map<std::wstring, bool> microphones;
        std::vector<Coming> comings;

        // How loud a program is at this moment, as it gets out of the device that plays.
        float Loudness(const std::wstring& path) const {
            const auto device = sounds.find(current);
            if (device == sounds.end() || device->second.muted) return 0;
            float most = 0;
            for (const soundhud::audio::Session& s : world)
                if (s.device == current && s.path == path && s.active && !s.muted) most = std::max(most, s.volume * device->second.volume);
            return most;
        }
    };

    // `state` is that of the services, and gets a file. The speakers play at 50 %, and there are headphones at 80 %. The
    // microphone of a headset is the default one, and there is another on the desk.
    ScenesAt(soundhud::Services& services, soundhud::Store& state) : services_(services), state_(state) {
        using soundhud::audio::DeviceForm;
        wchar_t folder[MAX_PATH] = L"", file[MAX_PATH] = L"";
        GetTempPathW(MAX_PATH, folder);
        GetTempFileNameW(folder, L"mxs", 0, file);
        file_ = file;
        DeleteFileW(file);
        state_.Load(file_);
        outputs->Set({{L"speakers", L"Speakers", L"Realtek(R) Audio", DeviceForm::Speakers},
                      {L"headphones", L"Headphones", L"WH-1000XM5", DeviceForm::Headphones}},
                     L"speakers");
        system->Plug(L"speakers", 0.5f, true);
        system->Plug(L"headphones", 0.8f);
        inputs->Set({{L"headset", L"Microphone", L"WH-1000XM5", DeviceForm::Microphone}, {L"desk", L"Microphone", L"Realtek(R) Audio", DeviceForm::Microphone}},
                    L"headset");
        mics->Add(L"headset", true, false, L"WH-1000XM5");
        mics->Add(L"desk", false, false, L"Realtek(R) Audio");
        outputs->beforeSwitch = [this](const std::wstring&, unsigned) { Note(); };
        outputs->afterSwitch = [this](const std::wstring& id, unsigned roles) {
            if (roles & soundhud::audio::kConsole) MoveTo(id);
            Note();
        };
        inputs->beforeSwitch = [this](const std::wstring& id, unsigned roles) {
            if (roles & soundhud::audio::kConsole) mics->MakeMain(id);
        };
        // Each change by itself.
        sessions->beforeApply = [this](const std::vector<soundhud::audio::Change>& changes) {
            if (changesSeen) changesSeen(changes);
            Moment m = Now();
            Note(m);
            for (const soundhud::audio::Change& c : changes)
                for (soundhud::audio::Session& s : m.world) {
                    if (s.instance != c.instance) continue;
                    if (c.volume) m.volumes[s.identifier] = s.volume = *c.volume, Note(m);
                    if (c.muted) m.muted[s.identifier] = s.muted = *c.muted, Note(m);
                }
        };
        system->beforeApply = [this](const std::vector<soundhud::SoundChange>& changes) {
            Moment m = Now();
            Note(m);
            if (system->refuses) return;
            for (const soundhud::SoundChange& c : changes) {
                if (!m.sounds.count(c.device)) continue;
                if (c.volume) m.sounds[c.device].volume = *c.volume, Note(m);
                if (c.muted) m.sounds[c.device].muted = *c.muted, Note(m);
            }
        };
    }
    ~ScenesAt() {
        Exit();
        DeleteFileW(file_.c_str());
    }
    ScenesAt(const ScenesAt&) = delete;
    ScenesAt& operator=(const ScenesAt&) = delete;

    void Start() {
        using namespace soundhud;
        microphone = RegisterMicrophone(services_, actions,
                                        {mics, [clock = system](double seconds, std::function<void()> then) { return clock->After(seconds, std::move(then)); }},
                                        inputs);
        const auto silencer = std::make_shared<Silencer>(services_, sessions, [this](const std::wstring& p) { return p != uninstalled; });
        solo = RegisterSolo(actions, silencer);
        ab = RegisterAb(services_, actions, sessions, silencer);
        timers = RegisterTimers(services_, actions, {system, std::make_shared<FakePlayers>(), sessions});
        shared = std::make_shared<Outputs>(services_, outputs);
        rules::Rules::Parts parts;
        parts.system = system;
        parts.sessions = sessions;
        parts.players = std::make_shared<FakePlayers>();
        parts.outputs = outputs;
        parts.sleep = [](std::function<void(bool)>) { return nullptr; };
        parts.shift = [] { return false; };
        parts.heard = [] { return std::vector<std::wstring>(); };
        parts.work = [](std::function<void()> work) { work(); };
        rules = std::make_shared<rules::Rules>(services_, std::move(parts));
        scenes = RegisterScenes(services_, actions,
                                {.sessions = Underneath(silencer, rules->ForNow()),
                                 .forGood = Underneath(silencer, rules->ByHand()),
                                 .system = system,
                                 .outputs = shared,
                                 .microphone = microphone,
                                 .solo = solo,
                                 .timers = timers,
                                 .limit = [this](const std::wstring& id) { return limits.count(id) ? limits[id] : rules->Limit(id) / 100.0f; },
                                 .startsAt = [this](const audio::Session& s) { return rules->AtStart(s); },
                                 .exists = [this](const std::wstring& p) { return p != uninstalled; },
                                 .carries = carries});
        Run();
    }
    void Exit() {
        actions = {};
        scenes = {}, rules = {}, shared = {}, timers = {}, ab = {}, solo = {}, microphone = {};
    }
    // SoundHUD was killed at that moment, and everything is as it was then. Start is the next start.
    void CrashedAt(const Moment& m) {
        Exit();
        std::ofstream(file_, std::ios::binary) << m.state;
        state_.Load(file_);
        sessions->world = m.world;
        sessions->remembered = m.muted;
        sessions->volumes = m.volumes;
        system->all = m.sounds;
        system->current = m.current;
        outputs->devices = m.outputs;
        inputs->devices = m.inputs;
        comings = m.comings;
        for (Coming& c : comings) c.at = std::min(c.at, system->Awake() + takes);  // that was another clock
        for (auto& [id, one] : mics->all) {
            one.volume->muted = m.microphones.at(id);
            for (const auto& d : m.inputs)
                if (d.id == id) one.main = d.IsDefault();
        }
    }

    // Everything that was asked for is done, also what takes time.
    void Run(double seconds = 1) {
        for (; seconds > 0; seconds -= 0.05) {
            HandlePosted();
            outputs->Tell();
            inputs->Tell();
            system->Pass(0.05);
            Arrive();
            sessions->Pump();
        }
        // The microphone is seen to in the background, and a scene may wait some seconds of this clock for a device. How many
        // looks there are in a second is up to the computer: so it is given up only after enough of them, however long they take.
        int looks = 0;
        const auto done = [&] {
            system->Pass(++looks > 100 ? 0.1 : 0.01);
            Arrive();
            sessions->Pump();
            return !scenes->OnItsWay() || silent;
        };
        while (!LookUntil(done) && looks < 250) {
        }
        HandleBackground();  // another default microphone may have to be found yet
        system->Pump();
        sessions->Pump();
    }

    // Goes on until `done`, for what Run does not know that it is on its way: how everything is now is asked of the devices,
    // of the microphone, which answers in its own time, and then of the programs, which answer when they are pumped.
    template <typename F>
    bool Until(F done) {
        return LookUntil([&] {
            system->Pump();
            sessions->Pump();
            return done();
        });
    }

    // Somebody makes another device the default one.
    void SwitchOutput(const std::wstring& id) {
        for (soundhud::audio::OutputDevice& d : outputs->devices) d.roles = d.id == id ? soundhud::audio::kAllRoles : 0;
        MoveTo(id);
        Run();
    }
    // A device is pulled out, and Windows goes on with another one; or it is there again.
    void Unplug(const std::wstring& id, const std::wstring& next) {
        std::erase_if(outputs->devices, [&](const auto& d) { return d.id == id; });
        std::erase_if(sessions->world, [&](const auto& s) { return s.device == id; });
        for (soundhud::audio::OutputDevice& d : outputs->devices) d.roles = d.id == next ? soundhud::audio::kAllRoles : 0;
        system->Unplug(id);
        MoveTo(next);
        Run();
    }
    void PlugIn(const soundhud::audio::OutputDevice& device) {
        outputs->devices.push_back(device);
        system->Plug(device.id);
        Run();
    }

    // Between two runs of SoundHUD: Windows gives a microphone another id.
    void RenumberMicrophone(const std::wstring& from, const std::wstring& to) {
        for (soundhud::audio::InputDevice& d : inputs->devices)
            if (d.id == from) d.id = to;
        mics->Renumber(from, to);
    }

    Moment Now() const {
        Moment m{.state = File(), .world = sessions->world, .muted = sessions->remembered, .volumes = sessions->volumes, .sounds = system->all,
                 .current = system->current, .outputs = outputs->devices, .inputs = inputs->devices,
                 .comings = comings};
        for (auto& [id, one] : mics->all) m.microphones[id] = one.volume->muted;
        return m;
    }
    std::string File() const {
        std::ifstream in(file_, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), {}};
    }
    soundhud::SectorAction& Sector(const wchar_t* id = L"scene") { return *actions.Find(id); }
    std::wstring Output() const { return soundhud::DefaultsIn(outputs->devices).device; }
    std::wstring Input() const { return soundhud::DefaultsIn(inputs->devices).device; }

    std::shared_ptr<FakeOutputs> outputs = std::make_shared<FakeOutputs>(), inputs = std::make_shared<FakeOutputs>();
    std::shared_ptr<FakeTimersSystem> system = std::make_shared<FakeTimersSystem>();
    std::shared_ptr<FakeSessions> sessions = std::make_shared<FakeSessions>();
    std::shared_ptr<FakeMics> mics = std::make_shared<FakeMics>();
    std::map<std::wstring, float> limits;
    std::wstring uninstalled;
    bool silent = false;  // a scene waits for programs that do not come, and Run does not wait for it
    bool moves = true;        // programs go along with the default device
    bool carries = false;     // and take their volume and their mute with them, unless they have been there before
    double takes = 0;         // how many seconds they are on their way then
    std::vector<Coming> comings;

    std::vector<Moment> moments;  // while `noting`: before and after each single change that SoundHUD has made
    bool noting = false;
    std::function<void(const std::vector<soundhud::audio::Change>&)> changesSeen;

    soundhud::Actions actions;
    std::shared_ptr<soundhud::SoloStatus> solo;
    std::shared_ptr<soundhud::AbStatus> ab;
    std::shared_ptr<soundhud::Timers> timers;
    std::shared_ptr<soundhud::Outputs> shared;
    std::shared_ptr<soundhud::rules::Rules> rules;  // none of them is on at first
    soundhud::MicrophoneParts microphone;
    std::shared_ptr<soundhud::Scenes> scenes;

private:
    void Note() {
        if (noting) moments.push_back(Now());
    }
    void Note(const Moment& m) {
        if (noting) moments.push_back(m);
    }
    void MoveTo(const std::wstring& id) {
        const std::wstring from = std::exchange(system->current, id);
        system->Tell();
        if (!moves || from == id) return;
        for (Coming& c : comings) c.to = id;
        std::vector<soundhud::audio::Session> playing;
        for (soundhud::audio::Session& s : sessions->world)
            if (s.device == from && s.active) playing.push_back(s);
        for (const soundhud::audio::Session& s : playing) {
            for (soundhud::audio::Session& old : sessions->world)
                if (old.instance == s.instance) old.active = false;
            const auto there = std::find_if(sessions->world.begin(), sessions->world.end(),
                                            [&](const auto& other) { return other.device == id && other.pid == s.pid && other.path == s.path; });
            if (there != sessions->world.end()) there->active = true;
            else if (s.system) sessions->PlaySystemSounds(id);
            else if (carries) comings.push_back({s, id, system->Awake() + takes});
            else sessions->Play(s.path, s.pid, id);
        }
        Arrive();
    }
    void Arrive() {
        const double now = system->Awake();
        std::vector<Coming> there;
        for (const Coming& c : comings)
            if (c.at <= now) there.push_back(c);
        std::erase_if(comings, [&](const Coming& c) { return c.at <= now; });
        for (const Coming& c : there) {
            soundhud::audio::Session* before = nullptr;
            bool runs = false;
            for (soundhud::audio::Session& s : sessions->world) {
                if (s.pid != c.was.pid) continue;
                runs = true;
                if (s.device == c.to) before = &s;
            }
            if (before) before->active = true;
            if (before || !runs) continue;
            soundhud::audio::Session& s = sessions->Play(c.was.path, c.was.pid, c.to);
            sessions->volumes[s.identifier] = s.volume = c.was.volume;
            sessions->remembered[s.identifier] = s.muted = c.was.muted;
        }
    }

    soundhud::Services& services_;
    soundhud::Store& state_;
    std::wstring file_;
};
