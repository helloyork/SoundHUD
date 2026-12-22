#include "ui/offscreen.h"

#include <d2d1effects.h>
#include <wincodec.h>

#include <cstring>

#include "core/log.h"

namespace soundhud::ui {

namespace {

constexpr D2D1_PIXEL_FORMAT kFormat{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
constexpr float kBehind = 16;  // the blur of DWM, about, in DIPs: that of Windows 11. On Windows 10 it is less

}  // namespace

Offscreen::Offscreen(Size size, float scale)
    : width_(static_cast<int>(std::lround(size.w * scale))),
      height_(static_cast<int>(std::lround(size.h * scale))),
      device_(Device::Get(Renderer::Software)) {
    if (!device_->Ready() || FAILED(device_->D2D()->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc_)) ||
        FAILED(dc_->CreateBitmap(D2D1::SizeU(width_, height_), nullptr, 0,
                                 D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, kFormat), &bitmap_)))
        return;
    dc_->SetTarget(bitmap_.Get());
    dc_->BeginDraw();
    dc_->Clear(D2D1::ColorF(0, 0, 0, 0));
    canvas_ = std::make_unique<Canvas>(dc_.Get(), *device_, scale, Point{0, 0});
}

Offscreen::~Offscreen() = default;

void Offscreen::Backdrop(std::optional<Color> all) {
    const float w = width_ / canvas_->Scale(), h = height_ / canvas_->Scale();
    if (all) return canvas_->Fill({0, 0, w, h}, 0, *all);
    canvas_->FillVertical({0, 0, w, h}, 0, Rgb(0x24435C), Rgb(0xC98A5E));
    canvas_->Circle({w * 0.78f, h * 0.60f}, 0.34f * std::min(w, h), Rgb(0xF6D9A8, 0.9f));
    canvas_->Circle({w * 0.10f, h * 0.22f}, 0.22f * std::min(w, h), Rgb(0x6FA8B8, 0.8f));
    canvas_->FillVertical({0, h * 0.72f, w, h * 0.28f}, 0, Rgb(0x2B3A35), Rgb(0x10160F));
    if (theme::Surface().body.a < 1) Blur(kBehind);
}

void Offscreen::Blur(float sigma) {
    ComPtr<ID2D1Bitmap1> sharp;
    ComPtr<ID2D1Effect> blur;
    if (FAILED(dc_->CreateBitmap(D2D1::SizeU(width_, height_), nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, kFormat), &sharp)) ||
        FAILED(sharp->CopyFromRenderTarget(nullptr, dc_.Get(), nullptr)) || FAILED(dc_->CreateEffect(CLSID_D2D1GaussianBlur, &blur)))
        return;
    blur->SetInput(0, sharp.Get());
    blur->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, sigma * canvas_->Scale());
    blur->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);  // what is beyond the edge is as the edge
    D2D1_MATRIX_3X2_F transform;
    dc_->GetTransform(&transform);
    dc_->SetTransform(D2D1::Matrix3x2F::Identity());
    dc_->DrawImage(blur.Get());
    dc_->SetTransform(transform);
}

void Offscreen::Draw(Scene& scene, Point at) {
    scene.Layout();
    for (const auto& layer : scene.Layers()) {
        const float opacity = layer->Opacity().Target();
        if (opacity <= 0) continue;
        const Point origin = at + layer->Bounds().Origin();
        const Rect all = Rect{0, 0, layer->Bounds().w, layer->Bounds().h}.Outset(layer->Outset());
        canvas_->PushOrigin(origin);
        canvas_->PushOpacity(opacity);
        canvas_->PushClip(all);
        if (layer->Fill()) canvas_->Fill(all, 0, *layer->Fill());
        else layer->Paint(*canvas_, all);
        canvas_->PopClip();
        canvas_->PopOpacity();
        canvas_->PopOrigin();
    }
}

std::optional<Pixels> Offscreen::Read() {
    canvas_.reset();
    ComPtr<ID2D1Bitmap1> readable;
    D2D1_MAPPED_RECT mapped{};
    HRESULT hr = dc_->EndDraw();
    if (FAILED(hr) ||
        FAILED(hr = dc_->CreateBitmap(D2D1::SizeU(width_, height_), nullptr, 0,
                                      D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, kFormat), &readable)) ||
        FAILED(hr = readable->CopyFromBitmap(nullptr, bitmap_.Get(), nullptr)) || FAILED(hr = readable->Map(D2D1_MAP_OPTIONS_READ, &mapped))) {
        Log(L"a picture of %d x %d could not be drawn (0x%08X)", width_, height_, static_cast<unsigned>(hr));
        return std::nullopt;
    }
    Pixels out{width_, height_, std::vector<uint32_t>(static_cast<size_t>(width_) * height_)};
    for (int y = 0; y < height_; ++y)
        std::memcpy(&out.data[static_cast<size_t>(y) * width_], mapped.bits + static_cast<size_t>(y) * mapped.pitch, static_cast<size_t>(width_) * 4);
    readable->Unmap();
    return out;
}

bool Offscreen::Save(const std::wstring& path) {
    std::optional<Pixels> pixels = Read();
    if (!pixels) return false;
    HRESULT hr = S_OK;

    // PNG stores straight alpha; the bitmap holds premultiplied.
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> source;
    ComPtr<IWICFormatConverter> straight;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
        FAILED(hr = wic->CreateBitmapFromMemory(width_, height_, GUID_WICPixelFormat32bppPBGRA, static_cast<UINT>(width_) * 4,
                                                static_cast<UINT>(pixels->data.size()) * 4, reinterpret_cast<BYTE*>(pixels->data.data()), &source)) ||
        FAILED(hr = wic->CreateFormatConverter(&straight)) ||
        FAILED(hr = straight->Initialize(source.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                         WICBitmapPaletteTypeCustom)) ||
        FAILED(hr = wic->CreateStream(&stream)) || FAILED(hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) ||
        FAILED(hr = wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        FAILED(hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(hr = encoder->CreateNewFrame(&frame, nullptr)) || FAILED(hr = frame->Initialize(nullptr)) ||
        FAILED(hr = frame->SetSize(width_, height_)) || FAILED(hr = frame->SetPixelFormat(&format)) ||
        FAILED(hr = frame->WriteSource(straight.Get(), nullptr)) || FAILED(hr = frame->Commit()) ||
        FAILED(hr = encoder->Commit())) {
        Log(L"%ls: writing the PNG failed (0x%08X)", path.c_str(), static_cast<unsigned>(hr));
        return false;
    }
    return true;
}

}  // namespace soundhud::ui
