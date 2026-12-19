// Trying the microphone out before a call: five seconds are recorded, played back at once, and what is to be said about
// them is one thing: whether the voice is loud enough and the room quiet enough. Nothing is kept.
//
// The panel runs it while it can be seen (panels/mic_panel.h); the sector `mic.test` opens that and begins.
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "audio/ring.h"
#include "core/tr.h"
#include "features/hearing.h"
#include "features/microphone.h"

namespace soundhud {

// What a recording of somebody who speaks says about the microphone.
struct VoiceReport {
    enum class Verdict {
        Good,
        TooQuiet,
        TooLoud,  // the tops are cut off
        Noisy,    // the room is nearly as loud as the voice
        Silent,   // nothing at all: muted in hardware, or another device than the one spoken into
    } verdict = Verdict::Silent;
    double voice = 0, room = 0;  // how loud, in dB below full scale (RMS). Nothing without sound
    bool operator==(const VoiceReport&) const = default;
};
// Speech has pauses, also in five seconds: what is loud in it is the voice, and the quietest moments are the room. Pure.
VoiceReport Judge(const std::vector<audio::Frame>& sound);
Str WordsFor(VoiceReport::Verdict verdict);

// Plays a piece of sound: audio::PlayOnce, except in tests. See there.
class Playback {
public:
    virtual ~Playback() = default;
    virtual double Position() const = 0;
};
using MakePlayback = std::function<std::unique_ptr<Playback>(std::vector<audio::Frame> sound, std::function<void(HRESULT)> ended)>;
MakePlayback PlayOnTheDefaultOutput();

// UI thread only.
class MicTest {
public:
    static constexpr double kWaking = 0.25;  // of what a device sends first are left out
    static constexpr double kSeconds = 5;

    enum class Stage {
        Idle,
        Recording,
        Playing,
        Done,  // there is a report, or `trouble` says why not
    };
    struct Parts {
        Hearing hearing;
        MakePlayback play;
        After after;
    };
    MicTest(std::shared_ptr<Microphone> microphone, Parts parts) : microphone_(std::move(microphone)), parts_(std::move(parts)) {}

    void Start();  // anew, if it runs
    // Ends it, and forgets what it said.
    void Stop();

    Stage Now() const { return stage_; }
    bool Running() const { return stage_ == Stage::Recording || stage_ == Stage::Playing; }
    double Progress() const;  // of the stage, 0 to 1
    float Level() const;      // the peak of what is played back at the moment
    const VoiceReport& Report() const { return report_; }
    const std::optional<Str>& Trouble() const { return trouble_; }
    std::function<void()> onChanged;  // the stage is another

private:
    void Begin();
    void Listen();
    void Enough();
    void End(std::optional<Str> trouble);
    void Go(Stage stage);

    const std::shared_ptr<Microphone> microphone_;
    const Parts parts_;
    std::shared_ptr<int> run_;  // goes with it: what comes later is of an earlier one

    Stage stage_ = Stage::Idle;
    std::unique_ptr<Ear> ear_;
    std::optional<audio::Ticks> began_;  // when the first sound came
    std::shared_ptr<void> timer_;
    std::vector<audio::Frame> sound_;  // while it is played
    std::unique_ptr<Playback> playback_;
    VoiceReport report_;
    std::optional<Str> trouble_;
};

// Why a microphone gives no sound.
Str WhyNoSound(audio::CaptureState::Kind kind);

// The sector `mic.test`, and the test it starts in the panel with this id.
std::shared_ptr<MicTest> RegisterMicTest(Services& services, Actions& actions, std::shared_ptr<Microphone> microphone);
std::shared_ptr<MicTest> RegisterMicTest(Services& services, Actions& actions, std::shared_ptr<Microphone> microphone, MicTest::Parts parts);

inline constexpr wchar_t kMicPanel[] = L"mic";

}  // namespace soundhud
