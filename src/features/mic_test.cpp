#include "features/mic_test.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "audio/file_recorder.h"
#include "audio/play_once.h"
#include "core/log.h"

namespace soundhud {

using audio::Frame;
using audio::kRate;
using Kind = audio::CaptureState::Kind;
using Verdict = VoiceReport::Verdict;

namespace {

constexpr wchar_t kTestGlyph = 0xEC71;  // MicOn

// ---- what counts as what, in dB below full scale

constexpr int kMoment = kRate / 50;     // frames: 20 ms, in which a voice is either there or not
constexpr double kNothing = -100;       // less than the last bit of 16
constexpr double kAlive = -85;          // the hiss of any microphone that is on is above this
constexpr double kSpeech = 10;          // a voice is at least so much above the room
constexpr double kLeastVoice = 0.3;     // seconds of it
constexpr double kQuiet = -38;          // calls aim at some -26; from here on others have to turn it up
constexpr double kClear = 15;           // what a voice needs to be above the room to be listened to with ease
constexpr double kLoudRoom = -45;       // and what nobody wants to hear behind it
constexpr float kTop = 0.985f;          // a sample that has nowhere to go
constexpr int kTops = 3;                // moments in a recording with such samples

double Loudness(double square) { return square > 0 ? std::max(kNothing, 10 * std::log10(square)) : kNothing; }

class OnTheDefaultOutput : public Playback {
public:
    OnTheDefaultOutput(std::vector<Frame> sound, std::function<void(HRESULT)> ended) : play_(std::move(sound), std::move(ended)) {}
    double Position() const override { return play_.Position(); }

private:
    audio::PlayOnce play_;
};

}  // namespace

VoiceReport Judge(const std::vector<Frame>& sound) {
    struct Moment {
        double square = 0;
        int tops = 0;
    };
    std::vector<Moment> moments(sound.size() / kMoment);
    for (size_t m = 0; m < moments.size(); ++m) {
        for (int i = 0; i < kMoment; ++i) {
            const Frame& f = sound[m * kMoment + static_cast<size_t>(i)];
            const float v = (f.left + f.right) / 2;
            moments[m].square += static_cast<double>(v) * v / kMoment;
            moments[m].tops += std::max(std::fabs(f.left), std::fabs(f.right)) >= kTop;
        }
    }
    std::vector<double> squares;
    for (const Moment& m : moments) squares.push_back(m.square);
    std::sort(squares.begin(), squares.end());
    VoiceReport report{Verdict::Silent, kNothing, kNothing};
    if (squares.empty() || Loudness(squares[squares.size() * 9 / 10]) < kAlive) return report;

    report.room = Loudness(squares[squares.size() / 10]);
    double voice = 0;
    int spoken = 0, cut = 0;
    for (const Moment& m : moments) {
        cut += m.tops >= 2;
        if (Loudness(m.square) < report.room + kSpeech) continue;
        voice += m.square;
        ++spoken;
    }
    if (spoken * 0.02 < kLeastVoice) {
        // It sounds the same all the time: nobody spoke, or nobody can be told from the room.
        report.voice = Loudness(squares[squares.size() / 2]);
        report.verdict = cut >= kTops ? Verdict::TooLoud : report.voice > kLoudRoom ? Verdict::Noisy : Verdict::TooQuiet;
        return report;
    }
    report.voice = Loudness(voice / spoken);
    report.verdict = cut >= kTops                                                        ? Verdict::TooLoud
                     : report.voice < kQuiet                                             ? Verdict::TooQuiet
                     : report.voice - report.room < kClear || report.room > kLoudRoom ? Verdict::Noisy
                                                                                         : Verdict::Good;
    return report;
}

Str WordsFor(Verdict verdict) {
    switch (verdict) {
    case Verdict::Good: return Str::LevelGood;
    case Verdict::TooQuiet: return Str::TooQuiet;
    case Verdict::TooLoud: return Str::TooLoud;
    case Verdict::Noisy: return Str::BackgroundNoise;
    case Verdict::Silent: return Str::Silent;
    }
    return Str::Silent;
}

Str WhyNoSound(Kind kind) {
    switch (kind) {
    case Kind::NoDevice: return Str::NoMicrophone;
    case Kind::NoPermission: return Str::NoMicrophonePermission;
    case Kind::InUse: return Str::MicrophoneInExclusiveUse;
    default: return Str::CouldNotRecord;
    }
}

MakePlayback PlayOnTheDefaultOutput() {
    return [](std::vector<Frame> sound, std::function<void(HRESULT)> ended) { return std::make_unique<OnTheDefaultOutput>(std::move(sound), std::move(ended)); };
}

// ---------------------------------------------------------------- the test

void MicTest::Start() {
    Stop();
    run_ = std::make_shared<int>();
    Go(Stage::Recording);
    microphone_->WhenKnown([this, run = std::weak_ptr<int>(run_)] {
        if (!run.expired()) Begin();
    });
}

void MicTest::Begin() {
    const Microphone::State now = microphone_->Now();
    if (now == Microphone::State::None) return End(Str::NoMicrophone);
    // With push to talk it is muted until the key is held, which is for whoever speaks to do.
    if (now != Microphone::State::Waiting && microphone_->Silent()) return End(Str::Muted);
    ear_ = parts_.hearing.listen({.kind = audio::CaptureSource::Kind::DefaultInput}, [this, run = std::weak_ptr<int>(run_)] {
        if (!run.expired()) Listen();
    });
    Listen();
}

// The five seconds begin soon after the first sound: a headset that is connected by radio takes a while until there is any,
// and while a device wakes up there are holes in what comes, which would be heard as clicks.
void MicTest::Listen() {
    if (stage_ != Stage::Recording || !ear_ || began_) return;
    const Kind kind = ear_->State().kind;
    if (kind == Kind::Starting) return;
    if (kind != Kind::Recording) return End(WhyNoSound(kind));
    began_ = parts_.hearing.now() + static_cast<audio::Ticks>(kWaking * audio::kSecond);
    timer_ = parts_.after(kWaking + kSeconds, [this] { Enough(); });
}

void MicTest::Enough() {
    const std::shared_ptr<void> timer = std::move(timer_);  // this is called from it
    const std::shared_ptr<const audio::Ring> ring = ear_->Sound();
    // What was heard in the last moments has not come yet.
    constexpr size_t kMissing = kRate / 20;
    sound_.assign(static_cast<size_t>(kSeconds * kRate) - kMissing, {});
    ring->Read(ring->PositionAt(*began_), sound_.data(), sound_.size());
    ear_.reset();
    report_ = Judge(sound_);
    Log(L"microphone test: voice %.1f dB, room %.1f dB: %hs", report_.voice, report_.room,
        report_.verdict == Verdict::Good ? "good" : report_.verdict == Verdict::TooQuiet ? "too quiet" : report_.verdict == Verdict::TooLoud ? "too loud"
                                                : report_.verdict == Verdict::Noisy ? "noisy" : "silent");
    if (report_.verdict == Verdict::Silent) {
        const bool muted = microphone_->Silent();
        return End(muted ? std::optional(Str::Muted) : std::nullopt);
    }
    audio::SoftenHoles(sound_.data(), static_cast<size_t>(audio::kWaking * kRate));  // there may be late ones
    playback_ = parts_.play(sound_, [this, run = std::weak_ptr<int>(run_)](HRESULT result) {
        if (run.expired()) return;
        if (FAILED(result)) Log(L"microphone test: it could not be played (0x%08X)", static_cast<unsigned>(result));
        End({});
    });
    Go(Stage::Playing);
}

void MicTest::End(std::optional<Str> trouble) {
    ear_.reset();
    timer_.reset();
    playback_.reset();
    sound_ = {};
    began_.reset();
    trouble_ = trouble;
    Go(Stage::Done);
}

void MicTest::Stop() {
    run_.reset();
    ear_.reset();
    timer_.reset();
    playback_.reset();
    sound_ = {};
    began_.reset();
    trouble_.reset();
    report_ = {};
    if (stage_ != Stage::Idle) Go(Stage::Idle);
}

void MicTest::Go(Stage stage) {
    stage_ = stage;
    const std::function<void()> changed = onChanged;  // which may put another in its place
    if (changed) changed();
}

double MicTest::Progress() const {
    if (stage_ == Stage::Recording && began_)
        return std::clamp(static_cast<double>(parts_.hearing.now() - *began_) / audio::kSecond / kSeconds, 0.0, 1.0);
    if (stage_ == Stage::Playing && playback_) return std::clamp(playback_->Position() * kRate / static_cast<double>(sound_.size()), 0.0, 1.0);
    return 0;
}

float MicTest::Level() const {
    if (stage_ != Stage::Playing || !playback_) return 0;
    const auto at = static_cast<int64_t>(playback_->Position() * kRate), end = static_cast<int64_t>(sound_.size());
    float peak = 0;
    for (int64_t i = std::max<int64_t>(0, at - kMoment * 2); i < std::min(at, end); ++i)
        peak = std::max({peak, std::fabs(sound_[static_cast<size_t>(i)].left), std::fabs(sound_[static_cast<size_t>(i)].right)});
    return peak;
}

// ---------------------------------------------------------------- the sector

namespace {

class TestMicrophone : public SectorAction {
public:
    TestMicrophone(Services& services, std::shared_ptr<MicTest> test) : services_(services), test_(std::move(test)) {}
    ~TestMicrophone() override { test_->Stop(); }

    wheel::Item Describe(HWND) override { return {.label = Tr(Str::WheelTestMicrophone), .glyph = kTestGlyph}; }
    void Run(HWND) override {
        // The panel first: what is recorded is seen.
        services_.shell.ShowPanel(kMicPanel);
        test_->Start();
    }

private:
    Services& services_;
    const std::shared_ptr<MicTest> test_;
};

}  // namespace

std::shared_ptr<MicTest> RegisterMicTest(Services& services, Actions& actions, std::shared_ptr<Microphone> microphone, MicTest::Parts parts) {
    const auto test = std::make_shared<MicTest>(std::move(microphone), std::move(parts));
    actions.Add(L"mic.test", std::make_unique<TestMicrophone>(services, test));
    return test;
}

std::shared_ptr<MicTest> RegisterMicTest(Services& services, Actions& actions, std::shared_ptr<Microphone> microphone) {
    return RegisterMicTest(services, actions, std::move(microphone), {Hearing::Real(MicTest::kSeconds + 2), PlayOnTheDefaultOutput(), WindowsAfter()});
}

}  // namespace soundhud
