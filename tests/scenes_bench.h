// Three programs, two devices and three scenes, and ways to say what is different between two moments. For the tests of
// scenes.
#pragma once

#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "check.h"
#include "core/language.h"
#include "fake_keyboard.h"
#include "scenes_at.h"

inline const HWND kWindow = reinterpret_cast<HWND>(0x1234);

inline const soundhud::SceneIcon& Icon(const wchar_t* id) {
    for (const soundhud::SceneIcon& i : soundhud::SceneIcons())
        if (i.id == std::wstring(id)) return i;
    return soundhud::SceneIcons().front();
}

// What Windows has on file for a program on a device.
inline std::wstring On(const wchar_t* device, const wchar_t* path) { return std::wstring(device) + L"|" + path; }

struct SeenShell : FakeShell {
    void ShowPanel(const std::wstring& panel) override { shown = panel; }
    std::wstring shown;
};

// Three programs play on the speakers. On the headphones they were loud the last time, all but the chat.
struct Bench {
    using Moment = ScenesAt::Moment;
    using SoundScene = soundhud::SoundScene;

    UiThread ui;
    soundhud::Store settings, state;
    FakeNotices notices;
    SeenShell shell;
    FakeKeyboard keyboard;
    soundhud::Services services{.settings = settings, .state = state, .notices = notices, .shell = shell, .keys = keyboard.keys};
    ScenesAt at{services, state};
    const soundhud::SpeakingIn english{soundhud::Language::English};

    Bench() {
        for (const auto& [path, pid, volume] : {std::tuple{kGame, 1, 0.6f}, {kMusic, 2, 0.9f}, {kChat, 3, 0.5f}}) {
            at.sessions->volumes[On(L"headphones", path)] = path == kChat ? 0.2f : 1.0f;
            at.sessions->volumes[On(L"speakers", path)] = volume;
            at.sessions->Play(path, pid);
        }
        soundhud::json::Value all = soundhud::json::Value::Array();
        for (const SoundScene& s : {Night(), Party(), Quiet()}) all = soundhud::AddScene(all, s);
        settings.Set(L"scenes", all);
        at.Start();
    }

    // On the headphones, and quiet: but for the chat, which is louder than before.
    static SoundScene Night() {
        SoundScene s{.id = L"night", .icon = &Icon(L"night")};
        s.output = SoundScene::Defaults{{L"headphones", L"WH-1000XM5"}, {}};
        s.volume = SoundScene::Volume{{L"headphones", L"WH-1000XM5"}, 0.4f};
        s.input = SoundScene::Defaults{{L"desk", L"Realtek(R) Audio"}, {}};
        s.muted = true;
        s.apps = std::vector<SoundScene::App>{{.name = L"music", .path = kMusic, .volume = 0.3f, .muted = false},
                                              {.name = L"game", .path = kGame, .volume = 0.6f, .muted = true},
                                              {.name = L"chat", .path = kChat, .volume = 0.8f, .muted = false}};
        return s;
    }
    // On the speakers, and loud: but for the chat. And the microphone is opened.
    static SoundScene Party() {
        SoundScene s{.id = L"party", .icon = &Icon(L"music"), .name = L"Party"};
        s.output = SoundScene::Defaults{{L"speakers", L"Realtek(R) Audio"}, {}};
        s.volume = SoundScene::Volume{{L"speakers", L"Realtek(R) Audio"}, 0.9f};
        s.muted = false;
        s.apps = std::vector<SoundScene::App>{{.name = L"music", .path = kMusic, .volume = 1.0f, .muted = false},
                                              {.name = L"chat", .path = kChat, .volume = 0.1f, .muted = false}};
        return s;
    }
    // Nothing but the volumes of two apps.
    static SoundScene Quiet() {
        SoundScene s{.id = L"quiet", .icon = &Icon(L"work")};
        s.apps = std::vector<SoundScene::App>{{.name = L"music", .path = kMusic, .volume = 0.2f, .muted = false},
                                              {.name = L"chat", .path = kChat, .volume = 0.4f, .muted = true}};
        return s;
    }

    soundhud::Scenes& scenes() { return *at.scenes; }
    // One scene, or none for L"".
    void Go(const std::wstring& id) {
        if (id.empty()) scenes().TurnOff(kWindow);
        else scenes().TurnOn(id, kWindow);
        at.Run();
        CHECK(scenes().On() == id);
    }
    void Off() { Go({}); }
    // `id` comes on, and is at the moment at which its device is at no volume since programs have still to move there.
    void GoAsFarAsSilence(const wchar_t* id, const wchar_t* device) {
        at.moves = false;
        at.silent = true;
        scenes().TurnOn(id, kWindow);
        CHECK(LookUntil([&] {
            at.system->Pump();
            at.sessions->Pump();
            return (*at.system)[device].volume == 0 && at.Output() == device;
        }));
        at.Run(0.1);
    }
    std::wstring Said() const { return notices.shown.empty() ? L"" : notices.shown.back().title + L": " + notices.shown.back().text; }
    // Its session on the device that plays.
    soundhud::audio::Session& Of(DWORD pid) {
        soundhud::audio::Session* found = nullptr;
        for (soundhud::audio::Session& s : at.sessions->world)
            if (s.pid == pid && (!found || s.device == at.system->current)) found = &s;
        return *found;
    }
    void SetVolume(DWORD pid, float volume) {
        soundhud::audio::Session& s = Of(pid);
        at.sessions->volumes[s.identifier] = s.volume = volume;
        at.Run();
    }
    void SetMuted(DWORD pid, bool muted) {
        soundhud::audio::Session& s = Of(pid);
        at.sessions->remembered[s.identifier] = s.muted = muted;
        at.Run();
    }
    void MuteMicrophone(bool muted) {
        at.microphone.microphone->SetMuted(muted);
        LookUntil([&] { return at.mics->Muted(L"headset") == muted; });
        at.Run();
    }
    // Nothing is on record that would have to be given back by a scene.
    bool OwesNothing() const {
        const std::optional<soundhud::json::Value> all = soundhud::json::Parse(at.File());
        const soundhud::json::Value* scenes = all ? all->Find(L"scenes") : nullptr;
        const std::string file = scenes ? soundhud::json::Dump(*scenes) : "";
        for (const char* what : {"\"before\"", "\"on\"", "\"turning\"", "\"low\"", "\"changedByHand\""})
            if (file.find(what) != std::string::npos) return false;
        return true;
    }
    size_t Listeners() {
        return at.sessions->Subscribers() + at.outputs->Watchers() + at.inputs->Watchers() + at.system->Watchers() + at.system->Alarms() +
               at.mics->Registered();
    }
    // Nothing is left of a scene that has gone. The microphone's thread ends its part in its own time.
    bool IsOver() {
        return at.Until([&] { return OwesNothing() && Listeners() == 0; });
    }
};

inline bool Near(float a, float b) { return std::fabs(a - b) < 0.004f; }

inline std::string Narrow(const std::wstring& text) {
    std::string out;
    for (const wchar_t c : text) out += static_cast<char>(c);
    return out;
}

// What is in `b` and was not so in `a`, in words for whoever reads a failure.
inline std::string Differences(const ScenesAt::Moment& a, const ScenesAt::Moment& b) {
    using Moment = ScenesAt::Moment;
    std::string out;
    const auto add = [&](const std::wstring& what) { out += Narrow(what) + "; "; };
    if (soundhud::DefaultsIn(a.outputs) != soundhud::DefaultsIn(b.outputs)) add(L"output " + soundhud::DefaultsIn(b.outputs).device);
    if (soundhud::DefaultsIn(a.inputs) != soundhud::DefaultsIn(b.inputs)) add(L"input " + soundhud::DefaultsIn(b.inputs).device);
    for (const auto& [id, d] : a.sounds)
        if (!Near(d.volume, b.sounds.at(id).volume) || d.muted != b.sounds.at(id).muted)
            add(id + L" at " + std::to_wstring(b.sounds.at(id).volume) + (b.sounds.at(id).muted ? L", muted" : L""));
    for (const auto& [id, muted] : a.microphones)
        if (b.microphones.at(id) != muted) add(L"microphone " + id + (muted ? L" opened" : L" muted"));
    // What Windows has on file is what each session has, also of programs that are not running.
    const auto volume = [](const Moment& m, const std::wstring& id) { return m.volumes.count(id) ? m.volumes.at(id) : 1.0f; };
    const auto muted = [](const Moment& m, const std::wstring& id) { return m.muted.count(id) && m.muted.at(id); };
    std::map<std::wstring, int> ids;
    for (const Moment* m : {&a, &b}) {
        for (const auto& [id, v] : m->volumes) ++ids[id];
        for (const auto& [id, v] : m->muted) ++ids[id];
    }
    for (const auto& [id, n] : ids) {
        if (!Near(volume(a, id), volume(b, id))) add(id + L" at " + std::to_wstring(volume(b, id)));
        if (muted(a, id) != muted(b, id)) add(id + (muted(b, id) ? L" muted" : L" unmuted"));
    }
    return out;
}
inline bool Same(const ScenesAt::Moment& a, const ScenesAt::Moment& b) {
    const std::string different = Differences(a, b);
    if (!different.empty()) std::printf("    not as before: %s\n", different.c_str());
    return different.empty();
}

// At no moment was anything louder than both at first and at last, and no microphone open that was not open at either.
inline bool NeverLouder(const std::vector<ScenesAt::Moment>& moments, const ScenesAt::Moment& first, const ScenesAt::Moment& last,
                        const std::string& what) {
    bool good = true;
    size_t n = 0;
    for (const ScenesAt::Moment& m : moments) {
        ++n;
        for (const wchar_t* path : {kGame, kMusic, kChat})
            if (const float most = std::max(first.Loudness(path), last.Loudness(path)); m.Loudness(path) > most + 0.004f) {
                good = false;
                std::printf("    %s, moment %zu of %zu: %ls at %.2f, never meant to be above %.2f\n", what.c_str(), n, moments.size(), path,
                            m.Loudness(path), most);
            }
        for (const auto& [id, muted] : m.microphones)
            if (!muted && first.microphones.at(id) && last.microphones.at(id)) {
                good = false;
                std::printf("    %s, moment %zu: the microphone is open\n", what.c_str(), n);
            }
    }
    return good;
}
