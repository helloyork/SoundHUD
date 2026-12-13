// Words and icons as shapes, for what lies on a picture nobody knows: drawn in white with a dark halo round them, they can
// be read on a white page and in a night scene alike, at any size.
#pragma once

#include <d2d1_1.h>
#include <wrl/client.h>

#include <string>

#include "ui/canvas.h"

namespace mixbar::widgets {

// A text in Segoe UI Semibold, with Chinese in YaHei UI, whose type size is 1. It begins at x = 0, and its baseline is
// y = 0.
struct TextShape {
    Microsoft::WRL::ComPtr<ID2D1Geometry> shape;  // null for empty text
    float width = 0;
};
TextShape ShapeOf(const std::wstring& text, ID2D1Factory* factory);
float WidthOf(const std::wstring& text);  // the same, without the shape

// An icon 1 wide and high, with the middle of what it draws at (0, 0).
Microsoft::WRL::ComPtr<ID2D1Geometry> ShapeOf(wchar_t glyph, ID2D1Factory* factory);

// Draws a shape `size` times as large, its origin at `at`. `halo` is how far the dark round it reaches, in DIPs.
void PaintHalo(ui::Canvas& canvas, ID2D1Geometry* shape, ui::Point at, float size, float halo);
void PaintShape(ui::Canvas& canvas, ID2D1Geometry* shape, ui::Point at, float size, ui::Color ink);
// The halo of a line that is drawn by somebody else: calls `line` with each width and colour, the widest first.
template <class F>
void HaloOf(float halo, const F& line) {
    // One over the other, they are nearly black at the edge of the shape and fade from there, in steps too small to see.
    constexpr int kSteps = 9;
    for (int i = kSteps; i > 0; --i) {
        const float reach = static_cast<float>(i) / kSteps;
        line(2 * halo * reach, ui::Black(0.03f + 0.42f * (1 - reach) * (1 - reach)));
    }
}

}  // namespace mixbar::widgets
