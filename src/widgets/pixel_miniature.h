// A miniature that is worked out pixel by pixel, once for as long as it stays the same.
#pragma once

#include <cmath>
#include <memory>

#include "ui/canvas.h"
#include "ui/pixels.h"
#include "widgets/sound_settings.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

class PixelMiniature : public Miniature {
protected:
    virtual Inks InksNow() const = 0;
    virtual void Render(float scale, const Shade& shade, ui::Pixels& out) const = 0;
    // The settings may be others: the picture has to be made again.
    void ShowOn(Ground ground) {
        ground_ = ground;
        pixels_.reset();
        Invalidate();
    }
    Ground On() const { return ground_; }

    void Paint(ui::Canvas& canvas) final {
        const ui::Rect all = canvas.Snap(LocalBounds());
        const int width = static_cast<int>(std::lround(all.w * canvas.Scale())), height = static_cast<int>(std::lround(all.h * canvas.Scale()));
        if (width <= 0 || height <= 0) return;
        const Shade shade = InksNow().Now(ground_);
        if (!pixels_ || pixels_->width != width || pixels_->height != height || shade != shade_) {
            auto pixels = std::make_shared<ui::Pixels>();
            pixels->width = width;
            pixels->height = height;
            pixels->data.resize(static_cast<size_t>(width) * height);
            Render(canvas.Scale(), shade, *pixels);
            pixels_ = std::move(pixels);
            shade_ = shade;
        }
        canvas.Image(pixels_, all);
    }

private:
    std::shared_ptr<const ui::Pixels> pixels_;  // null when they have to be made again
    Shade shade_;                               // that they were made with
    Ground ground_ = Ground::Dark;
};

}  // namespace soundhud::widgets
