// A sound on the screen, whatever is made of it: draws while there is something to see move, at most 60 times a second, and
// otherwise only looks now and then whether there is sound again.
#pragma once

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include "audio/ring.h"
#include "ui/pixels.h"
#include "ui/view.h"
#include "widgets/pixel_sheet.h"
#include "widgets/playhead.h"
#include "widgets/sound_settings.h"

namespace soundhud::widgets {

// Lets through as many of the compositor's frames as make `rate` a second, as evenly as they allow. A monitor with
// this rate keeps all of them, also when some come late.
class Pace {
public:
    explicit Pace(double rate) : period_(1 / rate) {}
    bool Due(double now);

private:
    const double period_;
    double next_ = 0;
};

// A sound and what has been made of it. It outlives the view: the next one goes on where this one was.
class SoundFollower {
public:
    explicit SoundFollower(std::function<audio::Ticks()> clock) : now(std::move(clock)) {}
    virtual ~SoundFollower() = default;

    const std::function<audio::Ticks()> now;  // audio::Now, except in tests
    // Read a little at a time, so one or two seconds are enough. Null while there is nothing to listen to.
    std::shared_ptr<const audio::Ring> ring;

    virtual void Restart() = 0;  // the next Follow is of another ring
    virtual void Follow() = 0;   // takes in what has come; there is a ring
    virtual double QuietFor() const = 0;  // seconds since there was something to hear, or since the beginning
};

// One that shows the moment, and not the past as the waveform does.
class MomentFollower : public SoundFollower {
public:
    using SoundFollower::SoundFollower;

    void Restart() final;
    void Follow() final;
    // As it is at the same moment, when it is to be looked at in another way.
    void TakeAgain() {
        if (ring && playhead_.Started()) Take(end_, 0, quiet_);
    }
    double QuietFor() const final { return playhead_.Started() ? std::max(0.0, playhead_.Clock() - heard_) / kCellsPerSecond : 0; }

protected:
    virtual void Forget() = 0;
    // The moment is another: it lies before this frame, and `passed` seconds after the last one. `silent`: there has been
    // nothing to hear for `quiet` seconds up to it.
    virtual void Take(int64_t end, double passed, double quiet) = 0;

private:
    void Listen(int64_t end);

    Playhead playhead_;
    double moment_ = 0, quiet_ = 0;
    int64_t end_ = 0;
    int64_t next_ = 0;  // the first cell that has not been listened to
    double heard_ = 0;  // the last cell with something in it
};

class SoundView : public ui::View {
public:
    // Silence counts as such after this long: shorter than that are the rests in music.
    static constexpr double kQuiet = 2;

    explicit SoundView(std::shared_ptr<SoundFollower> sound) : sound_(std::move(sound)), quiet_(IsQuiet()) {}

    // Whether it goes away in silence, which somebody else sees to. This then stops moving once it is `seconds` into
    // the silence, when it can no longer be seen.
    void SetGone(double seconds) { gone_ = seconds; }
    // What is made of the sound is another: there is another ring, or it is made in another way.
    void SoundChanged();

    bool Quiet() const { return quiet_; }
    std::function<void()> onQuietChanged;
    // Called once, as soon as the picture stays as it is unless there is sound again. May give this another ring, or none.
    std::function<void()> onStill;

protected:
    // Whether the next picture is the same as this one, as long as the silence goes on.
    virtual bool Rests() const = 0;
    // The sound has gone on, and it is to be painted again.
    virtual void Fresh() { Invalidate(); }

    void OnFrame(double now) override;
    void OnAttached() override;

private:
    static constexpr double kRate = 60;    // pictures a second
    static constexpr double kLook = 0.1;   // seconds between looks for sound

    bool IsQuiet() const { return !sound_->ring || sound_->QuietFor() > kQuiet; }
    void Begin();
    void Follow();
    bool Moves() const { return sound_->ring && sound_->QuietFor() < gone_ && !Rests(); }
    void LookLater();

    const std::shared_ptr<SoundFollower> sound_;
    double gone_ = 1e9;
    bool quiet_;
    Pace pace_{kRate};
    bool waiting_ = false;  // to look for sound
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
};

// One that works out its pixels itself.
class PixelView : public SoundView {
public:
    using SoundView::SoundView;

    void SetInks(const Inks& inks, Ground ground) { inks_ = inks, ground_ = ground; }
    void SetShade(const Shade& shade) { fixed_ = shade, inks_.reset(); }  // instead, whatever the accent is

protected:
    // All of the picture, whose size is that of `out`, in pixels of `scale` to a DIP.
    virtual void Render(float scale, const Shade& shade, ui::Pixels& out) = 0;
    // The look is another: the pixels have to be made again.
    void Again();

    void Fresh() override { Again(); }
    void Paint(ui::Canvas& canvas) override;

private:
    std::optional<Inks> inks_;
    Ground ground_ = Ground::Screen;  // that they are for
    Shade fixed_;
    Shade shade_;  // that the pixels were made with
    PixelSheet sheet_;
    bool stale_ = true;  // the pixels are not those of the sound as it is now
};

}  // namespace soundhud::widgets
