// A picture that a view works out pixel by pixel, and the copy of it that is drawn.
#pragma once

#include <d2d1_1.h>
#include <wrl/client.h>

#include <functional>

#include "ui/canvas.h"
#include "ui/pixels.h"

namespace soundhud::ui {

class PixelSheet {
public:
    // Makes it as large as `at`, in whole pixels, and has `paint` fill it where that is new or `again` says so. Allocates nothing
    // while the size stays the same. False when there is no picture.
    bool Prepare(Canvas& canvas, const Rect& at, bool again, const std::function<void(Pixels& out)>& paint);
    // The pixels are not needed for some time. What is drawn stays.
    void Rest() { pixels_ = {}; }
    void Draw(Canvas& canvas, const Rect& at, float opacity = 1) const { canvas.Image(bitmap_.Get(), at, opacity); }

private:
    Pixels pixels_;
    int width_ = 0, height_ = 0;                  // of the bitmap
    Microsoft::WRL::ComPtr<ID2D1Device> device_;  // that it belongs to
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap_;
};

}  // namespace soundhud::ui
