// A picture that a view works out pixel by pixel, and the copy of it that is drawn.
#pragma once

#include <d2d1_1.h>
#include <wrl/client.h>

#include <functional>

#include "ui/canvas.h"
#include "ui/pixels.h"

namespace soundhud::widgets {

class PixelSheet {
public:
    // Makes it as large as `at`, in whole pixels, and has `paint` fill it where that is new or `again` says so. Allocates nothing
    // while the size stays the same. False when there is no picture.
    bool Prepare(ui::Canvas& canvas, const ui::Rect& at, bool again, const std::function<void(ui::Pixels& out)>& paint);
    // The pixels are not needed for some time. What is drawn stays.
    void Rest() { pixels_ = {}; }
    void Draw(ui::Canvas& canvas, const ui::Rect& at) const { canvas.Image(bitmap_.Get(), at); }

private:
    ui::Pixels pixels_;
    int width_ = 0, height_ = 0;                  // of the bitmap
    Microsoft::WRL::ComPtr<ID2D1Device> device_;  // that it belongs to
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap_;
};

}  // namespace soundhud::widgets
