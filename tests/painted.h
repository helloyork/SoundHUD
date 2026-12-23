// What a scene looks like, pixel by pixel, for tests that ask for the colour of something. It is painted by the processor
// alone, into memory: like the rest of the tests, that needs no window, no desktop and no graphics card.
#pragma once

#include <d2d1_1.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "check.h"
#include "ui/canvas.h"
#include "ui/device.h"
#include "ui/picture.h"
#include "ui/scene.h"
#include "ui/theme.h"

namespace soundhud::ui {

// How many pixels may be different where the same text is painted twice. The first few times that a computer paints text in a font
// and a size that is new to it, a pixel or two at the edge of a sign can be a little brighter or darker than ever after. A colour
// that something has kept shows in a whole sign, a line or an area, and never in so few.
constexpr int kStrayInText = 4;

// `top` painted over `ground`, as the screen shows it.
inline Color OnGround(Color ground, Color top) { return Mix(ground, top.Alpha(1), top.a).Alpha(1); }

// How different two colours are, from 0 to 1, in the channel in which they differ most.
inline float Apart(Color a, Color b) { return std::max({std::fabs(a.r - b.r), std::fabs(a.g - b.g), std::fabs(a.b - b.b)}); }

// How much colour there is in one: 0 for grey, 1 for pure red.
inline float Colourful(Color c) { return std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b}); }

// What the body of a panel may look like on the screen: where it lets something through, over a black page and over a white
// one, as the veil of the overlay leaves them.
inline std::vector<Color> Bodies() {
    const Color body = theme::Surface().body;
    if (body.a >= 1) return {body};
    return {OnGround(Rgb(0), body), OnGround(Rgb(0xB2B2B2), body)};
}

class Painted {
public:
    // All of the scene, on this ground.
    explicit Painted(Scene& scene, Color ground = theme::Surface().solid) : scale_(scene.Scale()), ground_(ground) {
        const Size size = scene.GetSize();
        const UINT w = static_cast<UINT>(std::ceil(size.w * scale_)), h = static_cast<UINT>(std::ceil(size.h * scale_));
        ComPtr<IWICImagingFactory> wic;
        ComPtr<ID2D1Factory1> d2d;
        ComPtr<ID2D1RenderTarget> target;
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED});
        const bool ready = SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) &&
                           SUCCEEDED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap_)) &&
                           SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.GetAddressOf())) &&
                           SUCCEEDED(d2d->CreateWicBitmapRenderTarget(bitmap_.Get(), properties, &target)) && SUCCEEDED(target.As(&dc_));
        CHECK(ready);
        if (!ready) return;
        width_ = static_cast<int>(w);
        height_ = static_cast<int>(h);
        pixels_.resize(static_cast<size_t>(w) * h);
        scene.Layout();
        dc_->BeginDraw();
        dc_->Clear(D2D1::ColorF(ground_.r, ground_.g, ground_.b));
        for (const auto& layer : scene.Layers()) {
            Paint(*layer, Rect{0, 0, layer->Bounds().w, layer->Bounds().h}.Outset(layer->Outset()), false);
            layer->ClearDirty();
        }
        Take();
    }
    // Only what has changed since, over what is there already, as a window does it. For a scene of one layer.
    void Again(Scene& scene) {
        scene.Layout();
        dc_->BeginDraw();
        for (const auto& layer : scene.Layers()) {
            for (const Rect& r : layer->Dirty().Rects()) {
                const auto out = [&](float at, bool up) { return (up ? std::ceil(at * scale_ - 0.01f) : std::floor(at * scale_ + 0.01f)) / scale_; };
                const float x = out(r.x, false), y = out(r.y, false);
                Paint(*layer, {x, y, out(r.Right(), true) - x, out(r.Bottom(), true) - y}, true);
            }
            layer->ClearDirty();
        }
        Take();
    }
    // How many pixels are not the same in the two, by more than the eye could see.
    int Differences(const Painted& other) const {
        int count = 0;
        for (size_t i = 0; i < pixels_.size(); ++i) count += Apart(Rgb(pixels_[i] & 0xFFFFFF), Rgb(other.pixels_[i] & 0xFFFFFF)) > 0.02f;
        return count;
    }

    // Whether nothing is different, or no more than `stray` pixels. If something is, says how much, where, and what the first of it
    // is in this one and in the other, also where it may be: often that is all there is to go by, from a computer that nobody can
    // look at.
    bool Same(const Painted& other, int stray = 0) const {
        if (width_ != other.width_ || height_ != other.height_) {
            std::printf("    %d x %d pixels here, %d x %d there\n", width_, height_, other.width_, other.height_);
            return false;
        }
        const int count = Differences(other);
        if (!count) return true;
        int left = width_, top = height_, right = 0, bottom = 0, first = -1;
        for (int i = 0; i < width_ * height_; ++i) {
            if (Apart(Rgb(pixels_[i] & 0xFFFFFF), Rgb(other.pixels_[i] & 0xFFFFFF)) <= 0.02f) continue;
            if (first < 0) first = i;
            left = std::min(left, i % width_), right = std::max(right, i % width_ + 1);
            top = std::min(top, i / width_), bottom = std::max(bottom, i / width_ + 1);
        }
        std::printf("    %d of %d x %d pixels differ, all within %d,%d to %d,%d; the first at %d,%d: #%06X here, #%06X there\n", count, width_, height_, left, top,
                    right, bottom, first % width_, first / width_, pixels_[first] & 0xFFFFFF, other.pixels_[first] & 0xFFFFFF);
        return count <= stray;
    }

    // The pixel at this place in the window.
    Color At(Point p) const {
        const int x = static_cast<int>(std::floor(p.x * scale_)), y = static_cast<int>(std::floor(p.y * scale_));
        if (x < 0 || y < 0 || x >= width_ || y >= height_) return {};
        return Rgb(pixels_[static_cast<size_t>(y) * width_ + x] & 0xFFFFFF);
    }
    // How many pixels in there have this colour, or nearly.
    int Count(const Rect& in, Color c, float by = 0.03f) const {
        int count = 0;
        Each(in, [&](Color at) { count += Apart(at, c) <= by; });
        return count;
    }
    // The most colour there is in any of them: 0 for grey, 1 for pure red.
    float MostColour(const Rect& in) const {
        float most = 0;
        Each(in, [&](Color at) { most = std::max(most, Colourful(at)); });
        return most;
    }
    // The most contrast that any of them has with this colour: how well a sign or a word in there is read on it.
    float MostContrast(const Rect& in, Color with) const {
        float most = 1;
        Each(in, [&](Color at) { most = std::max(most, Contrast(at, with)); });
        return most;
    }
    // Whether a thing with this fill and this edge lies there, on a body of that colour. Its left part has to be without a word.
    bool Has(const Rect& r, Color body, Color fill, Color edge) const {
        const Color in = OnGround(body, fill), line = OnGround(in, edge);
        return Apart(At({r.x + 5, r.Center().y}), in) < 0.012f && Apart(At({r.x + 0.5f / scale_, r.Center().y}), line) < 0.012f;
    }

private:
    template <class T>
    using ComPtr = Microsoft::WRL::ComPtr<T>;

    void Paint(Layer& layer, const Rect& area, bool afresh) {
        Canvas canvas(dc_.Get(), *brushes_, scale_, {0, 0});
        canvas.PushOrigin(layer.Bounds().Origin());
        canvas.PushClip(area);
        if (afresh) canvas.D2D()->Clear(D2D1::ColorF(ground_.r, ground_.g, ground_.b));
        if (layer.Fill()) canvas.Fill(area, 0, *layer.Fill());
        else layer.Paint(canvas, area);
        canvas.PopClip();
        canvas.PopOrigin();
    }
    void Take() {
        CHECK(SUCCEEDED(dc_->EndDraw()));
        CHECK(SUCCEEDED(bitmap_->CopyPixels(nullptr, width_ * 4, width_ * height_ * 4, reinterpret_cast<BYTE*>(pixels_.data()))));
    }

    template <class Do>
    void Each(const Rect& in, Do&& look) const {
        for (float y = in.y + 0.5f / scale_; y < in.Bottom(); y += 1 / scale_)
            for (float x = in.x + 0.5f / scale_; x < in.Right(); x += 1 / scale_) look(At({x, y}));
    }

    const float scale_;
    const Color ground_;
    // Not built: it only keeps the brushes here.
    const std::shared_ptr<Device> brushes_ = std::make_shared<Device>(Renderer::Software);
    ComPtr<IWICBitmap> bitmap_;
    ComPtr<ID2D1DeviceContext> dc_;
    int width_ = 0, height_ = 0;
    std::vector<uint32_t> pixels_;
};

// Reads the icons of these programs in each size in which there is a picture in the scene, and returns how many pictures that
// are. Left alone, icons are read in the background and fade in when they come, which is sooner or later depending on the
// computer. What is opened after this has them from the start.
inline int ReadIcons(const View& in, const std::vector<std::wstring>& programs) {
    int pictures = 0;
    const float side = std::min(in.Bounds().w, in.Bounds().h);
    if (dynamic_cast<const Picture*>(&in) && side > 0) {
        for (const std::wstring& program : programs) program_icons::Load(program, static_cast<int>(std::lround(side * in.Scale())));
        ++pictures;
    }
    for (const auto& child : in.Children()) pictures += ReadIcons(*child, programs);
    return pictures;
}
inline int ReadIcons(Scene& scene, const std::vector<std::wstring>& programs) {
    int pictures = 0;
    scene.Layout();
    for (const auto& layer : scene.Layers()) pictures += ReadIcons(layer->Root(), programs);
    return pictures;
}

// Calls this in each look with each of these accents, and leaves everything as it was.
template <class Do>
void InEveryLook(std::initializer_list<uint32_t> accents, Do&& check) {
    for (const theme::Look look : theme::kLooks) {
        theme::SetLook(look);
        for (const uint32_t accent : accents) {
            theme::SetAccent(Rgb(accent));
            check();
        }
    }
    theme::SetLook(theme::Look::Layers);
    theme::Refresh();
}

// Checks that something that is open while the user chooses another look and another accent is then, pixel by pixel, what it
// would be had it been opened in those: nothing on it has kept a colour of the ones before. `open` builds it and hands over its
// scene; it is called several times, and has to come to the same each time. `programs` are the ones whose icons it shows.
inline void GoesWithTheLook(const std::function<void(const std::function<void(Scene&)>& scene)>& open, const std::vector<std::wstring>& programs = {}) {
    const auto wear = [](theme::Look look, uint32_t accent) { theme::SetLook(look), theme::SetAccent(Rgb(accent)); };
    const Color page = Rgb(0xB2B2B2);  // white under the veil of the overlay
    // Once for nothing but the icons: every other time all of them are there. Whoever shows some has to say which.
    open([&](Scene& scene) { CHECK((ReadIcons(scene, programs) > 0) == !programs.empty()); });
    for (const auto& [look, accent] : {std::pair{theme::Look::Glass, 0xE81123u}, std::pair{theme::Look::Tinted, 0xFFB900u}, std::pair{theme::Look::Layers, 0x00CC6Au}}) {
        wear(look, accent);
        std::optional<Painted> meant;
        open([&](Scene& scene) { meant.emplace(scene, page); });
        wear(look == theme::Look::Layers ? theme::Look::Glass : theme::Look::Layers, 0x0078D4);
        int opened = 0;
        open([&](Scene& scene) {
            ++opened;
            const Painted before(scene, page);
            CHECK(before.Differences(*meant) > 100);
            wear(look, accent);
            scene.PaintAgain();
            for (const auto& layer : scene.Layers()) CHECK(!layer->Dirty().Empty());
            CHECK(Painted(scene, page).Same(*meant, kStrayInText));
        });
        CHECK(opened == 1);
    }
    theme::SetLook(theme::Look::Layers);
    theme::Refresh();
}

}  // namespace soundhud::ui
