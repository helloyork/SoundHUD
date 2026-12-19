// The microphone panel with nothing real behind it: for its tests, and for the tool that draws it.
#pragma once

#include <atomic>
#include <memory>

#include "fake_hearing.h"
#include "fake_volume.h"
#include "features/panels/mic_panel.h"
#include "microphone_at.h"
#include "panel_stage.h"

struct MicPanelAt {
    soundhud::Services& services;
    MicrophoneAt at;
    FakeHearing level{[this] { return Now(); }}, testing{[this] { return Now(); }}, guarding{[this] { return Now(); }};
    Microsoft::WRL::ComPtr<FakeVolume> volume = Microsoft::WRL::Make<FakeVolume>();
    std::shared_ptr<std::atomic<bool>> hasVolume = std::make_shared<std::atomic<bool>>(true);
    std::shared_ptr<FakeSessions> recording = std::make_shared<FakeSessions>();
    float heard = -1;  // how loud it is played back, or -1 while nobody listens
    double played = 0;
    std::function<void(HRESULT)> playedAll;
    std::shared_ptr<soundhud::MicTest> test;
    std::unique_ptr<soundhud::Panel> panel;

    explicit MicPanelAt(soundhud::Services& s, soundhud::Store& state) : services(s), at(s, state) {}
    ~MicPanelAt() {
        panel = nullptr;
        at.Exit();
    }
    soundhud::audio::Ticks Now() const { return static_cast<soundhud::audio::Ticks>((at.clock->awake - 5000) * soundhud::audio::kSecond); }

    void Start(uint32_t key = 0) {
        at.Start(key);
        test = soundhud::RegisterMicTest(services, at.actions, at.microphone, {testing.Get(), [this](auto, auto ended) {
            playedAll = std::move(ended);
            return std::make_unique<Player>(*this);
        }, at.Clock()});
        panel = soundhud::MakeMicPanel(services, at.parts, test,
                                     {level.Get(),
                                      // Asked for in the background, perhaps only when all of this is gone.
                                      [hasVolume = hasVolume, volume = volume] {
                                          return *hasVolume ? soundhud::audio::VolumeEndpoint{.volume = volume, .name = L"Microphone", .id = L"headset"}
                                                           : soundhud::audio::VolumeEndpoint{};
                                      },
                                      {[this] { return std::make_unique<Heard>(heard); }, guarding.Get(), at.Clock()},
                                      std::make_shared<soundhud::audio::Recorders>(recording)});
    }

private:
    struct Player : soundhud::Playback {
        explicit Player(MicPanelAt& of) : of(of) {}
        double Position() const override { return of.played; }
        MicPanelAt& of;
    };
    struct Heard : soundhud::MicPlayer {
        explicit Heard(float& v) : volume(v) { volume = 0; }
        ~Heard() override { volume = -1; }
        void SetVolume(float v) override { volume = v; }
        float& volume;
    };
};
