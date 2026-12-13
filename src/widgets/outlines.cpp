#include "widgets/outlines.h"

#include <dwrite_2.h>
#include <wrl/implements.h>

#include <vector>

#include "ui/text.h"

namespace mixbar::widgets {

using Microsoft::WRL::ComPtr;
using namespace ui;

namespace {

// Takes the glyphs of a layout, whatever fonts they come from, as outlines.
class Collector : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                                      Microsoft::WRL::ChainInterfaces<IDWriteTextRenderer, IDWritePixelSnapping>> {
public:
    explicit Collector(ID2D1Factory* factory) : factory_(factory) {}
    std::vector<ComPtr<ID2D1Geometry>> runs;

    STDMETHODIMP IsPixelSnappingDisabled(void*, BOOL* disabled) override { return *disabled = TRUE, S_OK; }
    STDMETHODIMP GetCurrentTransform(void*, DWRITE_MATRIX* m) override { return *m = {1, 0, 0, 1, 0, 0}, S_OK; }
    STDMETHODIMP GetPixelsPerDip(void*, FLOAT* pixels) override { return *pixels = 1, S_OK; }
    STDMETHODIMP DrawGlyphRun(void*, FLOAT x, FLOAT y, DWRITE_MEASURING_MODE, const DWRITE_GLYPH_RUN* run, const DWRITE_GLYPH_RUN_DESCRIPTION*,
                              IUnknown*) override {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        HRESULT hr = factory_->CreatePathGeometry(&path);
        if (SUCCEEDED(hr)) hr = path->Open(&sink);
        if (FAILED(hr)) return hr;
        hr = run->fontFace->GetGlyphRunOutline(run->fontEmSize, run->glyphIndices, run->glyphAdvances, run->glyphOffsets, run->glyphCount,
                                               run->isSideways, run->bidiLevel % 2, sink.Get());
        if (FAILED(sink->Close()) || FAILED(hr)) return FAILED(hr) ? hr : E_FAIL;
        ComPtr<ID2D1TransformedGeometry> moved;
        hr = factory_->CreateTransformedGeometry(path.Get(), D2D1::Matrix3x2F::Translation(x, y), &moved);
        if (SUCCEEDED(hr)) runs.push_back(moved);
        return hr;
    }
    STDMETHODIMP DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) override { return S_OK; }
    STDMETHODIMP DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) override { return S_OK; }
    STDMETHODIMP DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL, BOOL, IUnknown*) override { return S_OK; }

private:
    ID2D1Factory* const factory_;
};

ComPtr<ID2D1Geometry> Outline(IDWriteTextLayout* layout, ID2D1Factory* factory, const D2D1_MATRIX_3X2_F& to) {
    const auto collector = Microsoft::WRL::Make<Collector>(factory);
    if (!layout || !collector || FAILED(layout->Draw(nullptr, collector.Get(), 0, 0)) || collector->runs.empty()) return nullptr;
    std::vector<ID2D1Geometry*> parts;
    for (const auto& run : collector->runs) parts.push_back(run.Get());
    ComPtr<ID2D1GeometryGroup> all;
    ComPtr<ID2D1TransformedGeometry> moved;
    if (FAILED(factory->CreateGeometryGroup(D2D1_FILL_MODE_WINDING, parts.data(), static_cast<UINT32>(parts.size()), &all)) ||
        FAILED(factory->CreateTransformedGeometry(all.Get(), to, &moved)))
        return nullptr;
    return moved;
}

constexpr float kType = 26;  // of TextStyle::Value

}  // namespace

float WidthOf(const std::wstring& text) { return TextBlock(text, TextStyle::Value).Measure(kUnbounded).w / kType; }

TextShape ShapeOf(const std::wstring& text, ID2D1Factory* factory) {
    TextBlock block(text, TextStyle::Value);
    const float width = block.Measure(kUnbounded).w;
    IDWriteTextLayout* layout = block.Layout(width);
    DWRITE_LINE_METRICS line{};
    UINT32 lines = 0;
    if (!layout || FAILED(layout->GetLineMetrics(&line, 1, &lines))) return {};
    return {Outline(layout, factory, D2D1::Matrix3x2F::Translation(0, -line.baseline) * D2D1::Matrix3x2F::Scale(1 / kType, 1 / kType)), width / kType};
}

ComPtr<ID2D1Geometry> ShapeOf(wchar_t glyph, ID2D1Factory* factory) {
    constexpr float kSize = 48;
    ComPtr<IDWriteFactory> dwrite;
    ComPtr<IDWriteTextLayout> layout;
    IDWriteTextFormat* format = GlyphFormat(kSize);
    if (!format || FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dwrite.GetAddressOf()))) ||
        FAILED(dwrite->CreateTextLayout(&glyph, 1, format, kSize, kSize, &layout)))
        return nullptr;
    const ComPtr<ID2D1Geometry> shape = Outline(layout.Get(), factory, D2D1::Matrix3x2F::Scale(1 / kSize, 1 / kSize));
    D2D1_RECT_F ink{};
    ComPtr<ID2D1TransformedGeometry> centred;
    if (!shape || FAILED(shape->GetBounds(nullptr, &ink)) ||
        FAILED(factory->CreateTransformedGeometry(shape.Get(), D2D1::Matrix3x2F::Translation(-(ink.left + ink.right) / 2, -(ink.top + ink.bottom) / 2), &centred)))
        return shape;
    return centred;
}

namespace {

template <class F>
void At(Canvas& canvas, Point at, float size, const F& draw) {
    ID2D1DeviceContext* dc = canvas.D2D();
    D2D1_MATRIX_3X2_F before;
    dc->GetTransform(&before);
    dc->SetTransform(D2D1::Matrix3x2F::Scale(size, size) * D2D1::Matrix3x2F::Translation(at.x, at.y) * before);
    draw(dc);
    dc->SetTransform(before);
}

}  // namespace

void PaintHalo(Canvas& canvas, ID2D1Geometry* shape, Point at, float size, float halo) {
    if (!shape || halo <= 0 || size <= 0) return;
    ComPtr<ID2D1Factory> factory;
    ComPtr<ID2D1StrokeStyle> round;
    canvas.D2D()->GetFactory(&factory);
    factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND),
                               nullptr, 0, &round);
    At(canvas, at, size, [&](ID2D1DeviceContext* dc) {
        HaloOf(halo, [&](float width, Color dark) { dc->DrawGeometry(shape, canvas.Brush(dark), width / size, round.Get()); });
    });
}

void PaintShape(Canvas& canvas, ID2D1Geometry* shape, Point at, float size, Color ink) {
    if (!shape || size <= 0) return;
    At(canvas, at, size, [&](ID2D1DeviceContext* dc) { dc->FillGeometry(shape, canvas.Brush(ink)); });
}

}  // namespace mixbar::widgets
