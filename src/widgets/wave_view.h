// A waveform on the screen.
#pragma once

#include <functional>
#include <memory>
#include <utility>

#include "widgets/sound_view.h"
#include "widgets/wave.h"
#include "widgets/wave_picture.h"

namespace soundhud::widgets {

class WaveSound : public SoundFollower {
public:
    static constexpr double kSeconds = 70;  // as many as fit across a monitor 4200 DIPs wide

    using SoundFollower::SoundFollower;

    Wave wave{kSeconds};

    void Restart() override { wave.Restart(); }
    void Follow() override { wave.Follow(*ring, now()); }
    double QuietFor() const override { return wave.QuietFor(); }
};

class WaveView : public PixelView {
public:
    explicit WaveView(std::shared_ptr<WaveSound> sound) : PixelView(sound), sound_(std::move(sound)) {}

    // In look.ink, unless there are inks to follow (SetInks).
    void SetLook(const WaveLook& look) {
        look_ = look;
        SetShade(look.ink);
        Again();
    }

protected:
    // When only silence is left in it, the next picture is the same; the dots that bars make of silence stand still
    // then, too.
    bool Rests() const override {
        return sound_->wave.SilentSince(sound_->wave.Edge() - WavePicture::SecondsIn(GetSize().w) * kCellsPerSecond);
    }
    void Render(float scale, const Shade& shade, ui::Pixels& out) override {
        look_.ink = shade;
        picture_.Paint(sound_->wave, look_, scale, out);
    }

private:
    const std::shared_ptr<WaveSound> sound_;
    WaveLook look_;
    WavePicture picture_;
};

}  // namespace soundhud::widgets
