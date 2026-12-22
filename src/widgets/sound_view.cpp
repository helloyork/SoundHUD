#include "widgets/sound_view.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "ui/canvas.h"
#include "ui/scene.h"
#include "ui/theme.h"
#include "widgets/level.h"

namespace soundhud::widgets {

// Pictures belong to a grid of times. A frame takes the next place on it when it comes after that, or just before:
// frames waver by a millisecond or so, and one that has been held up must not cost the one after it.
bool Pace::Due(double now) {
    constexpr double kEarly = 0.002;
    if (now < next_ - kEarly && now > next_ - 1) return false;
    next_ += period_;
    if (now > next_ || now < next_ - 1) next_ = now + period_;  // a pause, or the first one
    return true;
}

// ---------------------------------------------------------------- what is made of it

void MomentFollower::Restart() {
    playhead_.Restart();
    next_ = 0;
    Forget();
}

void MomentFollower::Listen(int64_t end) {
    constexpr int64_t kMost = 200;  // cells: what is older was not listened to, and is over
    audio::Frame frames[kCellFrames];
    const int64_t known = end / kCellFrames;
    for (next_ = std::max(next_, known - kMost); next_ < known; ++next_) {
        ring->Read(next_ * kCellFrames, frames, kCellFrames);
        if (LevelOf(frames, kCellFrames) >= kSilence) heard_ = static_cast<double>(next_);
    }
}

void MomentFollower::Follow() {
    const audio::Ticks time = now();
    const bool first = !playhead_.Started();
    playhead_.Follow(*ring, time);
    if (first) {
        heard_ = playhead_.Clock();
        moment_ = playhead_.Moment();
    }
    end_ = playhead_.End(*ring, time);
    Listen(ring->End());
    const double passed = (playhead_.Moment() - moment_) / kCellsPerSecond;
    moment_ = playhead_.Moment();
    quiet_ = std::max(0.0, moment_ - heard_ - 1) / kCellsPerSecond;
    Take(end_, std::max(0.0, passed), quiet_);
}

// ---------------------------------------------------------------- the view

void SoundView::SoundChanged() {
    Fresh();
    Begin();
}

void SoundView::OnAttached() {
    Fresh();
    Begin();
}

void SoundView::Begin() {
    if (!GetScene()) return;
    RequestFrame();
    LookLater();
}

void SoundView::Follow() {
    if (sound_->ring) sound_->Follow();
    const bool quiet = IsQuiet();
    if (quiet == quiet_) return;
    quiet_ = quiet;
    if (onQuietChanged) onQuietChanged();
}

void SoundView::OnFrame(double now) {
    if (!pace_.Due(now)) return RequestFrame();
    const std::weak_ptr<int> alive = alive_;
    Follow();  // which tells others, who may remove this view
    if (alive.expired() || !GetScene()) return;
    Fresh();
    if (Moves()) RequestFrame();
}

// Goes on beside the frames. A window that is not shown has none, and whether there is something to show it for is
// what has to be found out.
void SoundView::LookLater() {
    if (waiting_ || !sound_->ring) return;
    waiting_ = true;
    GetScene()->After(kLook, [this, alive = std::weak_ptr<int>(alive_)] {
        if (alive.expired()) return;
        waiting_ = false;
        if (!GetScene()) return;
        Follow();
        if (alive.expired() || !GetScene()) return;
        if (Moves()) {
            RequestFrame();
        } else if (const auto still = std::exchange(onStill, nullptr)) {
            still();
            if (alive.expired()) return;
        }
        LookLater();
    });
}

// ---------------------------------------------------------------- its pixels

void PixelView::Again() {
    stale_ = true;
    Invalidate();
}

void PixelView::Paint(ui::Canvas& canvas) {
    const ui::Rect all = canvas.Snap(LocalBounds());
    if (const Shade shade = inks_ ? inks_->Now(ground_) : fixed_; shade != shade_) {
        shade_ = shade;
        stale_ = true;
    }
    // A window paints once for each part of it that has to be drawn again.
    if (!sheet_.Prepare(canvas, all, stale_, [&](ui::Pixels& out) { Render(canvas.Scale(), shade_, out); })) return;
    stale_ = false;
    sheet_.Draw(canvas, all);
}

}  // namespace soundhud::widgets
