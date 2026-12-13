#include "overlay/rail.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

#include "overlay/geometry.h"
#include "ui/canvas.h"
#include "ui/controls.h"

namespace mixbar::overlay {

namespace {

using namespace ui;

constexpr float kAround = 6, kBetween = 2;
// The height of a button, with its name and without: what it has where there is room, and the least. With its name it can
// give way until there are 5 left above the icon and below the name.
constexpr float kNamed = 58, kNamedLeast = 50;
constexpr float kPlain = 42, kPlainLeast = 28;
constexpr float kGlyph = 20, kName = 16, kGlyphToName = 6, kGlyphToNameLeast = 4;

}  // namespace

class Rail::Button : public Pressable {
public:
    explicit Button(Panel& panel) : panel(panel), name_(Tr(panel.Info().railName.value_or(panel.Info().title)), TextStyle::Caption) {
        name_.SetAlign(TextAlign::Center);
    }

    void SetOpen(bool open) {
        if (open == open_) return;
        open_ = open;
        Invalidate();
    }
    void SetLook(bool named, float height) {
        // The whole title where the rail does not show it.
        const std::wstring& title = Tr(panel.Info().title);
        SetTip(named && name_.Text() == title ? L"" : title);
        if (named == named_ && height == high_) return;
        named_ = named;
        high_ = height;
        Invalidate();
        InvalidateLayout();
    }

    Panel& panel;

protected:
    Size OnMeasure(Size) override { return {kRailWidth - 2 * kAround, high_}; }

    void Paint(Canvas& canvas) override {
        const Rect r = LocalBounds();
        canvas.Fill(r, theme::kRadiusControl - 1,
                    open_ ? Surface(White(0.11f), White(0.16f), White(0.08f)) : Surface(White(0), theme::kHover, theme::kPress));
        Color ink = open_ ? theme::kText : Mix(theme::kTextDim, theme::kText, Light());
        if (Down()) ink.a *= 0.7f;
        if (!named_) return canvas.Glyph(panel.Info().glyph, r, kGlyph, ink);
        const float gap = std::clamp(kGlyphToName - (kNamed - r.h) / 4, kGlyphToNameLeast, kGlyphToName);
        const float top = canvas.Snap((r.h - kGlyph - gap - kName) / 2 + 2);
        canvas.Glyph(panel.Info().glyph, {0, top, r.w, kGlyph}, kGlyph, ink);
        canvas.Text(name_, {0, canvas.Snap(top + kGlyph + gap)}, r.w, ink);
    }

private:
    TextBlock name_;
    bool open_ = false;
    bool named_ = true;
    float high_ = kNamed;
};

Rail::Rail(const Panels& panels) {
    SetPadding(kAround);
    SetGap(kBetween);
    for (const Intent intent : {Intent::Control, Intent::Diagnose, Intent::Capture, Intent::Watch, Intent::Settings}) {
        bool first = !buttons_.empty();
        for (const auto& panel : panels.All()) {
            if (panel->Info().intent != intent) continue;
            if (std::exchange(first, false)) Add<Divider>().SetMargin({4, 4, 4, 4});
            auto& button = Add<Button>(*panel);
            button.onClick = [this, &panel = *panel] { Call(onClick, panel); };
            buttons_.push_back(&button);
        }
    }
}

void Rail::SetOpen(const Panel& panel, bool open) {
    for (Button* b : buttons_)
        if (&b->panel == &panel) b->SetOpen(open);
}

void Rail::SetButtons(bool names, float height) {
    for (Button* b : buttons_) b->SetLook(names, height);
}

void Rail::FitIn(float room) {
    if (buttons_.empty()) return;
    // Everything in whole pixels: a line that began at half a pixel could come out with no height at all.
    const float scale = Scale();
    SetPadding(SnapToPixel(kAround, scale));
    SetGap(SnapToPixel(kBetween, scale));
    for (const auto& [names, most, least] : {std::tuple{true, kNamed, kNamedLeast}, {false, kPlain, kPlainLeast}}) {
        SetButtons(names, SnapToPixel(most, scale));
        const float over = Measure({kRailWidth, kUnbounded}).h - room;
        if (over <= 0) return;
        const float height = std::floor((most - over / static_cast<float>(buttons_.size())) * scale) / scale;
        SetButtons(names, std::max(height, SnapToPixel(least, scale)));
        if (height >= least) return;
    }
}

std::vector<std::pair<std::wstring, Point>> Rail::Places() const {
    std::vector<std::pair<std::wstring, Point>> places;
    for (const Button* b : buttons_) places.emplace_back(b->panel.Info().id, b->WindowBounds().Center());
    return places;
}

}  // namespace mixbar::overlay
