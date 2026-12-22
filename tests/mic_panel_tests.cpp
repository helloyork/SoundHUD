#include "features/panels/mic_panel.h"

#include <cmath>

#include "check.h"
#include "fake_keyboard.h"
#include "mic_panel_at.h"
#include "painted.h"
#include "posted.h"
#include "ui/picture.h"

using namespace soundhud;
using Kind = audio::CaptureState::Kind;
using State = MicrophoneAt::State;

namespace {

struct Bench {
    const UiThread ui;
    const SpeakingIn english{Language::English};
    Surroundings around;
    FakeKeyboard keyboard;
    Services services{.settings = around.settings, .state = around.state, .notices = around.notices, .shell = around.shell, .keys = keyboard.keys};
    MicPanelAt mic;
    std::unique_ptr<PanelStage> stage;

    explicit Bench(uint32_t key = 0) : mic(services, around.state) {
        mic.at.inputs->Set({audio::OutputDevice{.id = L"headset", .name = L"Microphone", .adapter = L"WH-1000XM5"},
                            audio::OutputDevice{.id = L"desk", .name = L"Microphone", .adapter = L"Realtek(R) Audio"}}, L"headset");
        mic.Start(key);
    }
    void Open() {
        stage = std::make_unique<PanelStage>(*mic.panel);
        mic.at.inputs->Tell();
        mic.recording->Pump();
        mic.recording->Tell();
        CHECK(LookUntil([&] { return mic.at.Now() != State::Unknown && (!*mic.hasVolume || Volume().Enabled()); }));
        stage->Run(0.1);
    }
    void Pass(double seconds) {
        mic.at.clock->Pass(seconds);
        stage->Run(0.07);
    }
    // In the order they are on the panel: mute, Listen, Test.
    ui::Pressable& Button(size_t i) {
        std::vector<ui::Pressable*> all;
        for (ui::Pressable* p : FindViews<ui::Pressable>(*stage->content))
            if (!dynamic_cast<ui::Button*>(p)) all.push_back(p);
        return *all.at(i);
    }
    ui::LevelSlider& Volume() { return *FindViews<ui::LevelSlider>(*stage->content).at(0); }
    bool HasVolume() { return !FindViews<ui::LevelSlider>(*stage->content).empty(); }
    void Press(size_t i) {
        stage->Click(Button(i));
        stage->Run(0.07);
    }
};

}  // namespace

TEST(MicPanelMutesAndOpensIt) {
    Bench b;
    b.Open();
    CHECK(b.mic.at.Now() == State::Open && b.mic.level.ears == 1 && b.mic.at.Heard(L"headset"));
    b.Press(0);
    CHECK(b.mic.at.Until(State::Muted) && !b.mic.at.Heard(L"headset"));
    b.stage->Run(0.07);
    CHECK(b.mic.level.ears == 0 && b.Volume().Muted() && !b.Button(1).Enabled() && !b.Button(2).Enabled());  // nobody opens it
    b.Press(0);
    CHECK(b.mic.at.Until(State::Open) && b.mic.at.Heard(L"headset"));
    b.stage->Run(0.07);
    CHECK(b.mic.level.ears == 1 && b.Button(1).Enabled());
    // Somebody else.
    b.mic.at.mics->ByHand(L"headset", true);
    CHECK(b.mic.at.Until(State::Muted));
    b.stage->Run(0.07);
    CHECK(b.mic.level.ears == 0);
    CHECK(b.around.notices.shown.empty());
}

// With an accent that is nearly the colour of what is muted, too: while it is on, there is no colour on the button at all.
TEST(MicPanelShowsAtAGlanceWhetherItIsMuted) {
    ui::InEveryLook({0xE81123, 0xE8590C, 0xE3008C, 0xFF8A94, 0x0078D4}, [] {
        Bench b;
        b.Open();
        const auto painted = [&] {
            b.stage->scene.PointerLeave();
            b.stage->Run(0.3);
            return ui::Painted(b.stage->scene);
        };
        const ui::Rect r = b.Button(0).WindowBounds();
        const ui::Point beside{r.x - 6, r.Center().y};
        const ui::theme::Surfaces& s = ui::theme::Surface();
        const ui::Painted open = painted();
        CHECK(open.Has(r, open.At(beside), s.control, s.controlEdge));
        CHECK(open.MostColour(r) < 0.12f && open.Count(r, OnGround(open.At({r.x + 5, r.Center().y}), ui::theme::kText)) > 60);
        b.Press(0);
        CHECK(b.mic.at.Until(State::Muted));
        const ui::Painted muted = painted();
        CHECK(muted.Has(r, muted.At(beside), ui::theme::kOff.Alpha(0.15f), ui::theme::kOff.Alpha(0.6f)));
        CHECK(muted.MostColour(r) > 0.25f && muted.Count(r, ui::Readable(ui::theme::kOff, ui::theme::kOff.Alpha(0.15f), 4.5f)) > 60);
        const ui::Point fill{r.x + 5, r.Center().y}, edge{r.x + 0.5f, r.Center().y};
        CHECK(Contrast(muted.At(edge), open.At(edge)) >= 2 && muted.MostContrast(r, muted.At(fill)) >= 4.4f);
        CHECK(Contrast(OnGround(open.At(fill), ui::theme::kText), open.At(fill)) >= 4.5f);
    });
}

// While it waits for the key nobody hears it, and it does not look as if somebody did.
TEST(MicPanelIsBrighterWhileTheKeyIsHeld) {
    Bench b(VK_RCONTROL);
    b.Open();
    CHECK(b.mic.at.Until(State::Waiting));
    b.stage->Run(0.3);
    const ui::Rect r = b.Button(0).WindowBounds();
    const auto bright = [&] {
        const ui::Painted p(b.stage->scene);
        return p.Count(r, OnGround(p.At({r.x + 5, r.Center().y}), ui::theme::kText));
    };
    CHECK(bright() == 0);
    b.keyboard.Press(VK_RCONTROL);
    b.stage->Run(0.3);
    CHECK(b.mic.at.Now() == State::Talking && bright() > 60);
}

TEST(MicPanelHearsOnlyWhileItIsSeen) {
    Bench b;
    b.Open();
    b.mic.level.HearTone(0.5f, 0.2);
    b.stage->Run(0.1);
    CHECK(b.mic.level.ears == 1);
    b.stage->Hide();
    CHECK(b.mic.level.ears == 0);
    CHECK(b.mic.at.inputs->Watchers() == 0);
    CHECK(b.mic.recording->Subscribers() == 0);
    CHECK(LookUntil([&] { return b.mic.volume->Listeners() == 0; }));  // Windows is told on another thread
}

TEST(MicPanelSaysWhyThereIsNoLevel) {
    const std::pair<Kind, const wchar_t*> all[] = {
        {Kind::NoPermission, L"No microphone permission"}, {Kind::InUse, L"Microphone in exclusive use"}, {Kind::NoDevice, L"No microphone"}};
    for (const auto& [kind, words] : all) {
        Bench b;
        b.Open();
        b.mic.level.Is(kind);
        b.stage->Run(0.07);
        CHECK(Says(*b.stage->content, words) && !b.HasVolume());
        b.mic.level.Is(Kind::Recording);
        b.stage->Run(0.07);
        CHECK(!Says(*b.stage->content, words) && b.HasVolume());
    }
    // The one who has it for itself is the one who records.
    Bench b;
    b.mic.recording->Play(L"C:\\Studio.exe", 7, L"headset").name = L"Studio";
    b.Open();
    b.mic.level.Is(Kind::InUse);
    CHECK(Says(*b.stage->content, L"Studio is using the microphone"));
}

TEST(MicPanelWithoutAMicrophone) {
    Bench b;
    b.mic.at.mics->Plug(L"headset", false);
    *b.mic.hasVolume = false;
    b.Open();
    CHECK(b.mic.at.Until(State::None));
    b.stage->Run(0.07);
    CHECK(Says(*b.stage->content, L"No microphone") && b.mic.level.ears == 0 && !b.Button(0).Enabled() && !b.Button(1).Enabled() && !b.Button(2).Enabled());
}

TEST(MicPanelTurnsItUpAndDown) {
    Bench b;
    b.Open();
    CHECK(std::fabs(b.Volume().Value() - 0.5f) < 0.001f && Says(*b.stage->content, L"50%"));
    b.stage->scene.PointerWheel(b.Volume().WindowBounds().Center(), 10);
    CHECK(std::fabs(b.mic.volume->level - 0.6f) < 0.001f && Says(*b.stage->content, L"60%"));
    b.mic.volume->Change(0.2f, {});  // in Windows
    CHECK(HandleUntil([&] { return std::fabs(b.Volume().Value() - 0.2f) < 0.001f; }));
}

TEST(MicPanelListensUntilItIsClosed) {
    Bench b;
    b.Open();
    b.Press(1);
    CHECK(b.mic.heard >= 0 && b.mic.heard < 0.1f && b.mic.guarding.ears == 1);
    b.Pass(4);
    CHECK(b.mic.heard == 1);
    b.stage->Hide();  // the overlay is away
    b.mic.at.clock->Pass(1);
    CHECK(b.mic.heard == 1 && b.mic.level.ears == 0);
    b.stage = nullptr;  // and closed
    CHECK(b.mic.heard == -1 && b.mic.guarding.ears == 0 && b.mic.at.clock->Alarms() == 0);
}

TEST(MicPanelDoesNotListenBehindTheLockScreen) {
    Bench b;
    b.Open();
    b.Press(1);
    b.Pass(4);
    b.stage->Hide();
    CHECK(b.mic.heard == 1 && b.mic.guarding.ears == 1);
    b.mic.panel->SetSeen(false);
    CHECK(b.mic.heard == -1 && b.mic.guarding.ears == 0 && b.mic.at.clock->Alarms() == 0);
    b.mic.panel->SetSeen(true);  // from the quiet beginning again
    CHECK(b.mic.heard >= 0 && b.mic.heard < 0.1f && b.mic.guarding.ears == 1);
    // Off before: it stays off. And closed while the screen is locked: nothing waits.
    b.mic.panel->SetSeen(false);
    b.mic.panel->Stop();
    b.mic.panel->SetSeen(true);
    CHECK(b.mic.heard == -1);
    b.mic.panel->SetSeen(false);
    b.mic.panel->SetSeen(true);
    CHECK(b.mic.heard == -1 && b.mic.guarding.ears == 0);
}

TEST(MicPanelTestsTheMicrophone) {
    Bench b;
    b.Open();
    b.Press(1);
    CHECK(b.mic.heard >= 0);
    b.Press(2);
    CHECK(b.mic.heard == -1 && b.mic.test->Now() == MicTest::Stage::Recording && HandleUntil([&] { return b.mic.testing.ears == 1; }));
    b.mic.testing.HearTone(0.1f, 5.25);  // a sound without a pause is no voice
    b.Pass(5.26);
    CHECK(b.mic.test->Now() == MicTest::Stage::Playing && b.mic.testing.ears == 0);
    b.mic.played = 2;
    b.stage->Run(0.2);
    b.mic.playedAll(S_OK);
    b.stage->Run(0.07);
    CHECK(b.mic.test->Now() == MicTest::Stage::Done && b.mic.test->Report().verdict == VoiceReport::Verdict::Noisy);
    CHECK(b.Button(2).Tip().find(L"\x2212") != std::wstring::npos);
    // Again, and away in the middle of it.
    b.Press(2);
    CHECK(HandleUntil([&] { return b.mic.testing.ears == 1; }));
    b.stage->Hide();
    CHECK(b.mic.testing.ears == 0 && b.mic.test->Now() == MicTest::Stage::Idle && b.mic.at.clock->Alarms() == 0);
}

TEST(MicPanelShowsPushToTalk) {
    Bench b(VK_RCONTROL);
    b.Open();
    CHECK(b.mic.at.Until(State::Waiting));
    b.stage->Run(0.07);
    CHECK(b.mic.level.ears == 1 && b.Button(0).Tip() == L"Mute microphone");  // the level is to be there with the first word
    CHECK(b.Volume().Muted() && b.Volume().Enabled());
    b.keyboard.Press(VK_RCONTROL);
    CHECK(b.mic.at.Now() == State::Talking && !b.Volume().Muted());
    b.Press(0);  // by hand: that wins
    CHECK(b.mic.at.Now() == State::Muted && !b.mic.at.Heard(L"headset"));
    b.keyboard.Release(VK_RCONTROL);
    b.Pass(0.3);
    b.Press(0);
    CHECK(b.mic.at.Until(State::Waiting));
}

TEST(MicPanelShowsWhoRecordsAndWhichOne) {
    Bench b;
    for (int i = 0; i < 12; ++i) b.mic.recording->Play(L"C:\\App" + std::to_wstring(i) + L".exe", static_cast<DWORD>(10 + i), L"headset").name = L"App " + std::to_wstring(i);
    b.Open();
    CHECK(FindViews<ui::Picture>(*b.stage->content).size() == 9 && Says(*b.stage->content, L"+3"));
    auto& device = *FindView<ui::DropDown>(*b.stage->bar);
    CHECK(device.Text() == L"WH-1000XM5");
    device.onSelect(device.Selected() == 0 ? 1 : 0);
    CHECK(b.mic.at.inputs->switchedTo == std::vector<std::wstring>{L"desk"});
}

TEST(MicPanelGoesWithTheLook) {
    for (const bool muted : {false, true}) {
        ui::GoesWithTheLook([&](const auto& scene) {
            Bench b;
            b.Open();
            b.Press(muted ? 0 : 1);  // or Listen, which has the accent
            if (muted) CHECK(b.mic.at.Until(State::Muted));
            b.stage->scene.PointerLeave();
            b.stage->Run(1);
            scene(b.stage->scene);
        });
    }
}
