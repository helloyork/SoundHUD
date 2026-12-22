#include "widgets/pixel_sheet.h"

#include <cmath>

namespace soundhud::widgets {

bool PixelSheet::Prepare(ui::Canvas& canvas, const ui::Rect& at, bool again, const std::function<void(ui::Pixels& out)>& paint) {
    const int width = static_cast<int>(std::lround(at.w * canvas.Scale())), height = static_cast<int>(std::lround(at.h * canvas.Scale()));
    if (width <= 0 || height <= 0) return false;
    Microsoft::WRL::ComPtr<ID2D1Device> device;
    canvas.D2D()->GetDevice(&device);
    if (!bitmap_ || device != device_ || width != width_ || height != height_) {
        bitmap_.Reset();
        device_ = device;
        width_ = width;
        height_ = height;
        const auto format = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
        if (FAILED(canvas.D2D()->CreateBitmap(D2D1::SizeU(width, height), nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, format), &bitmap_)))
            return false;
        again = true;
    }
    if (!again) return true;
    pixels_.width = width;
    pixels_.height = height;
    pixels_.data.resize(static_cast<size_t>(width) * height);
    paint(pixels_);
    if (SUCCEEDED(bitmap_->CopyFromMemory(nullptr, pixels_.data.data(), width * 4))) return true;
    bitmap_.Reset();
    return false;
}

}  // namespace soundhud::widgets
