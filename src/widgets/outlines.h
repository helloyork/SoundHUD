// Words and icons as shapes, for what lies on a picture nobody knows: drawn in white with a dark halo round them, they can
// be read on a white page and in a night scene alike, at any size.
#pragma once

#include <d2d1_1.h>
#include <wrl/client.h>

#include <string>

#include "ui/canvas.h"
#include "ui/view.h"
#include "widgets/inks.h"

namespace soundhud::widgets {

// How high capitals and digits are, in parts of the type size. The middle of a Chinese character is close to half of it.
inline constexpr float kCap = 0.7f;

// A text in Segoe UI Semibold, with Chinese in YaHei UI, whose type size is 1. It begins at x = 0, and its baseline is
// y = 0. What is wider than `room` is cut short and ends in an ellipsis.
struct TextShape {
    Microsoft::WRL::ComPtr<ID2D1Geometry> shape;  // null for empty text
    float width = 0;
};
TextShape ShapeOf(const std::wstring& text, ID2D1Factory* factory, float room = ui::kUnbounded);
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

// A bar with round ends that is full from the left up to `full`, which is from 0 to 1.
void PaintBar(ui::Canvas& canvas, const ui::Rect& all, float full, const Shade& shade, Ground ground);
inline constexpr float kBarHalo = 3;
// The colour of the lines that stand for words in a miniature, so strong.
ui::Color MiniatureWords(Ground ground, float strength);

// One line of text, in the middle of the height it is given, and cut short where there is no more room.
class OutlinedText : public ui::View {
public:
    void SetText(std::wstring text);
    void SetType(float size, ui::TextAlign align);
    void SetLook(ui::Color ink, bool halo);
    const std::wstring& Text() const { return text_; }

protected:
    void Paint(ui::Canvas& canvas) override;
    float PaintOutset() const override { return halo_ ? Reach() : 0; }

private:
    float Reach() const;  // how far the halo does

    std::wstring text_;
    float size_ = 12;
    ui::TextAlign align_ = ui::TextAlign::Near;
    ui::Color ink_ = ui::White(1);
    bool halo_ = false;
};

}  // namespace soundhud::widgets
