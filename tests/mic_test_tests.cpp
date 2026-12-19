// Trying the microphone out: what is said about a recording, and the way from the recording to that. And listening to
// oneself without a howl, in a room made up here.
#include "features/mic_test.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <random>

#include "check.h"
#include "fake_keyboard.h"
#include "fake_sessions.h"
#include "features/mic_monitor.h"
#include "microphone_at.h"
#include "posted.h"

using namespace soundhud;
using audio::Frame;
using audio::kRate;
using Verdict = VoiceReport::Verdict;
using Kind = audio::CaptureState::Kind;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

float Db(double db) { return static_cast<float>(std::pow(10, db / 20)); }

// Somebody who speaks: syllables of a few harmonics, and a pause after every fourth. `loud` is their RMS.
float Voice(double t, float loud) {
    const double in = std::fmod(t, 0.25);
    if (std::fmod(t, 1.25) >= 1.0 || in > 0.19) return 0;
    const float tone = 120 + 25 * std::sin(2 * kPi * 1.7f * static_cast<float>(t));
    float v = 0;
    for (int n = 1; n <= 12; ++n) v += std::cos(2 * kPi * tone * n * static_cast<float>(t)) / static_cast<float>(n);
    return loud * 1.45f * v * std::sin(kPi * static_cast<float>(in / 0.19));
}

struct Room {
    float voice = 0, noise = 0, gain = 1;
    std::vector<Frame> Record(double seconds) const {
        std::mt19937 random(7);
        std::normal_distribution<float> hiss(0, 1);
        std::vector<Frame> all(static_cast<size_t>(seconds * kRate));
        for (size_t i = 0; i < all.size(); ++i) {
            const float v = std::clamp(gain * (Voice(static_cast<double>(i) / kRate, voice) + noise * hiss(random)), -1.0f, 1.0f);
            all[i] = {v, v};
        }
        return all;
    }
    VoiceReport Judged() const { return Judge(Record(5)); }
};

bool Near(double a, double b, double by) { return std::fabs(a - b) <= by; }

struct FakePlayback : Playback {
    explicit FakePlayback(double* at) : at_(at) {}
    double Position() const override { return *at_; }
    double* const at_;
};

// The test over devices that do not exist; what the microphone hears is in the ring.
struct Bench {
    const UiThread ui;
    Store settings, state;
    FakeNotices notices;
    struct Shell : FakeShell {
        void ShowPanel(const std::wstring& panel) override { shown.push_back(panel); }
        std::vector<std::wstring> shown;
    } shell;
    FakeKeyboard keyboard;
    Services services{.settings = settings, .state = state, .notices = notices, .shell = shell, .keys = keyboard.keys};
    MicrophoneAt at{services, state};

    struct OneEar : Ear {
        explicit OneEar(Bench& b) : bench(b) { ++bench.ears; }
        ~OneEar() override { --bench.ears; }
        const audio::CaptureState& State() const override { return bench.capture; }
        std::shared_ptr<const audio::Ring> Sound() const override { return bench.ring; }
        Bench& bench;
    };
    audio::CaptureState capture{.kind = Kind::Recording};
    std::shared_ptr<audio::Ring> ring = std::make_shared<audio::Ring>(8.0, 0);
    std::function<void()> changed;
    int ears = 0, stages = 0;
    std::vector<Frame> played;
    std::function<void(HRESULT)> ended;
    double position = 0;
    std::shared_ptr<MicTest> test;

    explicit Bench(uint32_t key = 0) {
        at.Start(key);
        test = RegisterMicTest(services, at.actions, at.microphone, {{[this](const audio::CaptureSource& source, std::function<void()> c) {
            CHECK(source.kind == audio::CaptureSource::Kind::DefaultInput);
            changed = std::move(c);
            return std::make_unique<OneEar>(*this);
        }, [this] { return Now(); }}, [this](std::vector<Frame> sound, std::function<void(HRESULT)> e) {
            played = std::move(sound);
            ended = std::move(e);
            return std::make_unique<FakePlayback>(&position);
        }, at.Clock()});
        test->onChanged = [this] { ++stages; };
    }
    audio::Ticks Now() const { return static_cast<audio::Ticks>((at.clock->awake - 5000) * audio::kSecond); }
    void Hear(const Room& room, double seconds) {
        const std::vector<Frame> sound = room.Record(seconds);
        ring->Append(Now(), sound.data(), sound.size(), false);
        at.clock->Pass(seconds);
    }
    void Begin() {
        test->Start();
        CHECK(HandleUntil([&] { return ears == 1 || test->Now() == MicTest::Stage::Done; }));
    }
};

}  // namespace

TEST(VoiceReportTellsTheVoiceFromTheRoom) {
    const VoiceReport good = Room{.voice = Db(-24), .noise = Db(-62)}.Judged();
    CHECK(good.verdict == Verdict::Good && Near(good.voice, -24, 4) && Near(good.room, -62, 2));
    CHECK((Room{.voice = Db(-16), .noise = Db(-55)}.Judged().verdict == Verdict::Good));
    CHECK((Room{.voice = Db(-45), .noise = Db(-75)}.Judged().verdict == Verdict::TooQuiet));
    CHECK((Room{.voice = Db(-24), .noise = Db(-36)}.Judged().verdict == Verdict::Noisy));
    CHECK((Room{.voice = Db(-18), .noise = Db(-40)}.Judged().verdict == Verdict::Noisy));  // clear, but nobody wants to hear that room
    CHECK((Room{.voice = Db(-12), .noise = Db(-70), .gain = 8}.Judged().verdict == Verdict::TooLoud));
}

TEST(VoiceReportWithoutAVoice) {
    const VoiceReport none = Judge(std::vector<Frame>(5 * kRate));
    CHECK(none.verdict == Verdict::Silent && none.voice == -100);
    CHECK(Judge({}).verdict == Verdict::Silent && Judge(std::vector<Frame>(100)).verdict == Verdict::Silent);
    // A quiet room in which nobody speaks, and a fan beside the microphone.
    CHECK((Room{.noise = Db(-65)}.Judged().verdict == Verdict::TooQuiet));
    CHECK((Room{.noise = Db(-30)}.Judged().verdict == Verdict::Noisy));
    // A click is no voice.
    std::vector<Frame> click = Room{.noise = Db(-65)}.Record(5);
    for (int i = 0; i < 100; ++i) click[static_cast<size_t>(20000 + i)] = {0.5f, 0.5f};
    CHECK(Judge(click).verdict == Verdict::TooQuiet);
}

TEST(MicTestRecordsPlaysAndSays) {
    Bench b;
    b.at.Sector();
    b.at.actions.Find(L"mic.test")->Run(nullptr);
    CHECK(b.shell.shown == std::vector<std::wstring>{L"mic"} && b.test->Now() == MicTest::Stage::Recording);
    CHECK(HandleUntil([&] { return b.ears == 1; }) && b.test->Progress() == 0);
    b.Hear({.noise = 0.5f}, 0.24);  // the device wakes up, with whatever comes out of it
    CHECK(b.test->Now() == MicTest::Stage::Recording && b.test->Progress() == 0);
    b.Hear({.voice = Db(-24), .noise = Db(-62)}, 2.51);
    CHECK(Near(b.test->Progress(), 0.5, 0.01) && b.test->Level() == 0 && b.played.empty());
    b.Hear({.voice = Db(-24), .noise = Db(-62)}, 2.5);
    CHECK(b.test->Now() == MicTest::Stage::Playing && b.ears == 0 && Near(static_cast<double>(b.played.size()) / kRate, 5, 0.1));
    CHECK(std::all_of(b.played.begin(), b.played.begin() + kRate / 100, [](const Frame& f) { return std::fabs(f.left) < 0.2f; }));  // without that
    b.position = 1.1;  // in a syllable, and then in the pause
    const float speaks = b.test->Level();
    CHECK(Near(b.test->Progress(), 1.1 / 4.95, 0.01));
    b.position = 1.2;
    CHECK(b.test->Level() < 0.1f * Db(-24) + 0.02f && speaks >= 0);
    b.ended(S_OK);
    CHECK(b.test->Now() == MicTest::Stage::Done && b.test->Report().verdict == Verdict::Good && !b.test->Trouble() && b.stages == 3);
    b.test->Stop();
    CHECK(b.test->Now() == MicTest::Stage::Idle && b.at.clock->Alarms() == 0);
}

TEST(MicTestPlaysNoClickWhereTheDeviceWokeUpLate) {
    Bench b;
    b.at.Sector();
    b.Begin();
    std::vector<Frame> sound(static_cast<size_t>(5.5 * kRate), Frame{0.5f, 0.5f});
    const auto hole = sound.begin() + static_cast<ptrdiff_t>(1.6 * kRate);
    std::fill(hole, hole + 3 * kRate / 1000, Frame{});
    b.ring->Append(b.Now(), sound.data(), sound.size(), false);
    b.at.clock->Pass(5.5);
    CHECK(b.test->Now() == MicTest::Stage::Playing);
    float steepest = std::fabs(b.played[0].left);
    for (size_t i = 1; i < 2 * kRate; ++i) steepest = std::max(steepest, std::fabs(b.played[i].left - b.played[i - 1].left));
    CHECK(steepest < 0.01f);
    CHECK(std::count(b.played.begin() + kRate, b.played.begin() + 2 * kRate, Frame{}) >= 3 * kRate / 1000);  // it is in there
}

TEST(MicTestIsStoppedAndBegunAnew) {
    Bench b;
    b.Begin();
    b.Hear({}, 1);
    b.test->Stop();
    CHECK(b.ears == 0 && b.at.clock->Alarms() == 0);
    b.Begin();
    b.Hear({.voice = Db(-24)}, 3);
    b.Begin();  // again in the middle
    CHECK(b.ears == 1 && b.test->Progress() < 0.01);
    b.Hear({.voice = Db(-24), .noise = Db(-60)}, 5.26);
    const auto late = b.ended;
    b.test->Stop();
    late(S_OK);
    CHECK(b.test->Now() == MicTest::Stage::Idle);
}

TEST(MicTestSaysWhyThereIsNothing) {
    {
        Bench b;
        b.at.microphone->SetMuted(true);
        CHECK(b.at.Until(MicrophoneAt::State::Muted));
        b.Begin();
        CHECK(b.ears == 0 && b.test->Now() == MicTest::Stage::Done && b.test->Trouble() == Str::Muted);
    }
    const std::pair<Kind, Str> all[] = {{Kind::NoPermission, Str::NoMicrophonePermission}, {Kind::InUse, Str::MicrophoneInExclusiveUse}, {Kind::NoDevice, Str::NoMicrophone}};
    for (const auto& [kind, why] : all) {
        Bench b;
        b.capture.kind = Kind::Starting;
        b.Begin();
        b.at.clock->Pass(2);
        CHECK(b.test->Now() == MicTest::Stage::Recording && b.test->Progress() == 0);
        b.capture.kind = kind;
        b.changed();
        CHECK(b.ears == 0 && b.test->Now() == MicTest::Stage::Done && b.test->Trouble() == why);
    }
    Bench b;
    b.Begin();
    b.Hear({}, 5.26);  // muted on the headset itself
    CHECK(b.test->Now() == MicTest::Stage::Done && !b.test->Trouble() && b.test->Report().verdict == Verdict::Silent && b.played.empty());
}

TEST(MicTestWithPushToTalkIsForWhoeverHoldsTheKey) {
    Bench b(VK_RCONTROL);
    CHECK(b.at.Until(MicrophoneAt::State::Waiting));
    b.Begin();
    CHECK(b.ears == 1);
    b.Hear({}, 5.26);
    CHECK(b.test->Trouble() == Str::Muted);
}

// ---------------------------------------------------------------- listening to oneself

namespace {

// Loudspeakers and a microphone that hears them: what is played comes back `gain` times as loud, 45 ms later.
struct Loop {
    double loudest = 0, howling = 0;  // and for how long it was loud in all
    float volume = 0;
    int howls = 0;
    Loop(float gain, float voice, double seconds) {
        HowlGuard guard;
        volume = guard.Volume();
        const auto count = static_cast<size_t>(seconds * kRate), delay = static_cast<size_t>(0.045 * kRate), step = static_cast<size_t>(kRate / 40);
        std::mt19937 random(3);
        std::normal_distribution<float> hiss(0, Db(-60));
        std::vector<float> heard(count), out(count);
        float low = 0, band = 0;
        for (size_t i = 0; i < count; ++i) {
            // A room favours one tone: a resonance at 900 Hz.
            const float back = i >= delay ? gain * out[i - delay] : 0;
            const float f = 2 * std::sin(kPi * 900 / kRate), q = 0.08f;
            low += f * band;
            band += f * (q * back - low - q * band);
            heard[i] = std::clamp(band + Voice(static_cast<double>(i) / kRate, voice) + hiss(random), -1.0f, 1.0f);
            out[i] = std::clamp(heard[i] * volume, -1.0f, 1.0f);
            loudest = std::max(loudest, static_cast<double>(std::fabs(band)));
            howling += std::fabs(band) > 0.2 ? 1.0 / kRate : 0;
            if (i % step == 0 && i >= HowlGuard::kWindow) volume = guard.Next(&heard[i - HowlGuard::kWindow], static_cast<double>(step) / kRate);
        }
        howls = guard.Howls();
    }
};

}  // namespace

TEST(ListeningThroughLoudspeakersDoesNotHowl) {
    for (const float gain : {1.3f, 2.0f, 4.0f, 8.0f}) {
        const Loop loop(gain, 0, 20);
        CHECK(loop.howls >= 1 && loop.howls <= 4 && loop.howling < 0.6 && loop.volume * gain < 1 && loop.volume > 0.05f / gain);
    }
}

TEST(ListeningThroughHeadphonesComesUpAndStays) {
    for (const float voice : {Db(-30), Db(-20), Db(-12)}) {
        const Loop loop(0, voice, 12);
        CHECK(loop.howls == 0 && loop.volume == 1);
    }
    // Where what comes back is too faint to grow, it is as loud as can be, too.
    CHECK(Loop(0.5f, Db(-20), 12).volume == 1 && Loop(0.5f, Db(-20), 12).howls == 0);
}

TEST(ListeningCostsNothingOnceItIsOff) {
    Bench b;
    float volume = -1;
    struct Player : MicPlayer {
        explicit Player(float* v) : volume(v) {}
        ~Player() override { *volume = -1; }
        void SetVolume(float v) override { *volume = v; }
        float* const volume;
    };
    {
        MicMonitor monitor({[&] { return std::make_unique<Player>(&volume); },
                            {[&](const audio::CaptureSource&, std::function<void()>) { return std::make_unique<Bench::OneEar>(b); }, [&] { return b.Now(); }},
                            b.at.Clock()});
        CHECK(!monitor.On() && b.ears == 0);
        monitor.Set(true);
        CHECK(monitor.On() && b.ears == 1 && volume < 0.1f);
        b.at.clock->Pass(3);
        CHECK(volume == 1);
        monitor.Set(false);
        CHECK(!monitor.On() && b.ears == 0 && volume == -1 && b.at.clock->Alarms() == 0);
        monitor.Set(true);
        CHECK(volume < 0.1f);
    }
    CHECK(b.ears == 0 && b.at.clock->Alarms() == 0);
}
