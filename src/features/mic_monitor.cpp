#include "features/mic_monitor.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "audio/mic_listen.h"
#include "core/log.h"

namespace soundhud {

namespace {

constexpr double kEvery = 0.02;  // seconds between two looks

constexpr float kLoud = 0.03f;       // a tone that is not louder than this bothers nobody (RMS, -30 dB)
constexpr float kPure = 1.9f;        // peak to RMS: a sine has 1.41, one that is cut off at the top less, a voice 3 and more
constexpr float kFalls = 0.93f;      // of the last time: it is dying by itself
constexpr double kHowls = 0.10;      // a tone that has gone on so long is one
constexpr double kStaysDown = 0.6;
constexpr double kDoubles = 0.45;    // seconds in which the volume doubles on its way up

class ToTheDefaultOutput : public MicPlayer {
public:
    ToTheDefaultOutput() { listen_.SetVolume(HowlGuard::kFirst); }
    void SetVolume(float volume) override { listen_.SetVolume(volume); }

private:
    audio::MicListen listen_;
};

}  // namespace

float HowlGuard::Next(const float* sound, double seconds) {
    float square = 0, peak = 0;
    for (size_t i = 0; i < kWindow; ++i) {
        square += sound[i] * sound[i];
        peak = std::max(peak, std::fabs(sound[i]));
    }
    const float loud = std::sqrt(square / static_cast<float>(kWindow));
    const bool tone = loud > kLoud && peak < loud * kPure && loud > last_ * kFalls;
    last_ = loud;
    steady_ = tone ? steady_ + seconds : 0;
    if (steady_ >= kHowls) {
        ++howls_;
        most_ = std::min(most_, volume_) / 4;
        volume_ = most_ / 4;
        steady_ = 0;
        calm_ = kStaysDown;
        return volume_;
    }
    if (calm_ > 0) {
        calm_ -= seconds;
        return volume_;
    }
    if (!tone) volume_ = std::min(most_, volume_ * static_cast<float>(std::exp2(seconds / kDoubles)));
    return volume_;
}

MakeMicPlayer MicToTheDefaultOutput() {
    return [] { return std::make_unique<ToTheDefaultOutput>(); };
}

MicMonitor::Parts RealMicMonitor() { return {MicToTheDefaultOutput(), Hearing::Real(1), WindowsAfter()}; }

void MicMonitor::Set(bool on) {
    if (on == On()) return;
    timer_.reset();
    ear_.reset();
    player_.reset();
    if (!on) return;
    guard_ = {};
    player_ = parts_.play();
    ear_ = parts_.hearing.listen({.kind = audio::CaptureSource::Kind::DefaultInput}, [] {});
    looked_ = parts_.hearing.now();
    Look();
}

void MicMonitor::Look() {
    float sound[HowlGuard::kWindow];
    const audio::Ticks now = parts_.hearing.now();
    ear_->Sound()->Latest(now, sound, HowlGuard::kWindow);
    const int howls = guard_.Howls();
    player_->SetVolume(guard_.Next(sound, static_cast<double>(now - looked_) / audio::kSecond));
    if (guard_.Howls() != howls) Log(L"listening: it began to howl, and is turned down to %.3f", guard_.Volume());
    looked_ = now;
    timer_ = parts_.after(kEvery, [this] { Look(); });
}

}  // namespace soundhud
