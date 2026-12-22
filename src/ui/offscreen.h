// Scenes painted into a picture instead of a window, for looking at them without showing anything.
#pragma once

#include <memory>
#include <optional>
#include <string>

#include "ui/canvas.h"
#include "ui/pixels.h"
#include "ui/scene.h"

namespace soundhud::ui {

class Offscreen {
public:
    Offscreen(Size size, float scale);
    ~Offscreen();

    bool Ok() const { return canvas_ != nullptr; }
    Canvas& GetCanvas() { return *canvas_; }  // in DIPs from the top left

    // Something with light and dark in it, to see what shines through. Or one colour all over: a white page, a black one.
    // Blurred where the bodies of the look there is are seen through, as DWM would blur what is behind the overlay.
    void Backdrop(std::optional<Color> all = {});
    // The scene with its top left at `at`: layer by layer, each cut off where its surface ends, in the
    // software chain the windows use. Layers are drawn where they are going, not on the way.
    void Draw(Scene& scene, Point at);

    // Both end the drawing.
    bool Save(const std::wstring& path);
    std::optional<Pixels> Read();

private:
    void Blur(float sigma);  // everything that is there, by so many DIPs
    const int width_, height_;
    std::shared_ptr<Device> device_;
    ComPtr<ID2D1DeviceContext> dc_;
    ComPtr<ID2D1Bitmap1> bitmap_;
    std::unique_ptr<Canvas> canvas_;
};

}  // namespace soundhud::ui
