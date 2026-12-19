#include "widgets/setting_lines.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <d2d1_1.h>
#include <wrl/client.h>

#include "core/language.h"
#include "core/log.h"
#include "core/tr.h"
#include "ui/canvas.h"

namespace soundhud::widgets {

namespace {

using namespace ui;

// As wide as the longest of the names beside a slider, so that the controls are in line: Smoothing in English, 不透明度
// in Chinese.
float NameWidth() {
    return CurrentLanguage() == Language::Chinese ? 60.0f : 68.0f;
}

// Takes the pointer, so that its tip comes up on the name as well.
class Line : public Row {
public:
    Line() : Row(12) { SetHeight(theme::kControlHeight); }

protected:
    bool TakesPointer() const override { return true; }
};

// One corner, as round as the slider beside it says.
class CornerSign : public View {
public:
    explicit CornerSign(float round) : round_(round) { SetClips(true); }
    void SetRound(float round) {
        round_ = round;
        Invalidate();
    }

protected:
    Size OnMeasure(Size) override { return {kSize, kSize}; }
    void Paint(Canvas& canvas) override {
        // The rest of the rectangle that it belongs to is outside.
        constexpr float kLine = 1.5f, kFar = 3 * kSize;
        const float radius = round_ * (kSize - kLine);
        if (ID2D1SolidColorBrush* brush = canvas.Brush(theme::kTextDim))
            canvas.D2D()->DrawRoundedRectangle({{kLine / 2, kLine / 2, kFar, kFar}, radius, radius}, brush, kLine);
    }

private:
    static constexpr float kSize = 12;
    float round_;  // 0 to 1
};

Label& AddName(Row& line, std::wstring name) {
    auto& label = line.Add<Label>(std::move(name));
    label.SetColor(theme::kTextDim);
    return label;
}

// Makes a slider of this scale, which reports whole steps of it.
void SetUp(Slider& slider, Scale scale, float value, Slid changed) {
    slider.SetGrow(1);
    slider.SetTip(scale.words(value));
    const auto report = [&slider, scale = std::move(scale), changed = std::move(changed)](float at, bool done) {
        const float raw = scale.least + at * (scale.most - scale.least);
        const float stepped = std::clamp(std::round(raw / scale.step) * scale.step, scale.least, scale.most);
        slider.SetTip(scale.words(stepped));
        changed(stepped, done);
    };
    slider.onChange = [report](float at) { report(at, false); };
    slider.onCommit = [report](float at) { report(at, true); };
}

}  // namespace

Row& AddLine(Column& to, std::wstring name) {
    auto& line = to.Add<Line>();
    AddName(line, std::move(name)).SetWidth(NameWidth());
    return line;
}

Toggle& AddSwitch(Column& to, std::wstring name, bool on, std::function<void(bool)> changed, std::wstring tip) {
    auto& line = to.Add<Line>();
    line.SetTip(std::move(tip));
    AddName(line, std::move(name)).SetGrow(1);
    auto& toggle = line.Add<Toggle>(on);
    toggle.onChange = std::move(changed);
    return toggle;
}

Slider& AddSlider(Column& to, std::wstring name, Scale scale, float value, Slid changed) {
    auto& slider = AddLine(to, std::move(name)).Add<Slider>((value - scale.least) / (scale.most - scale.least));
    SetUp(slider, std::move(scale), value, std::move(changed));
    return slider;
}

View& AddCorners(Toggle& beside, float value, float most, Slid changed) {
    View& line = *beside.Parent();
    auto both = std::make_unique<Row>(8.0f);
    Row& added = *both;
    both->SetWidth(132);
    auto& sign = both->Add<CornerSign>(value / most);
    auto& slider = both->Add<Slider>(value / most);
    SetUp(slider, {0, most, 1, [](float v) { return Tr(Str::Corners, static_cast<int>(std::lround(v))); }}, value,
          [&sign, most, changed = std::move(changed)](float v, bool done) {
              sign.SetRound(v / most);
              changed(v, done);
          });
    line.Insert(line.Children().size() - 1, std::move(both));
    return added;
}

Slider& AddThickness(Column& to, float value, Scale scale, Slid changed) {
    scale.words = [](float v) { return Fmt(L"%.1f", v); };
    return AddSlider(to, Tr(Str::Thickness), std::move(scale), value, std::move(changed));
}

Slider& AddSmoothing(Column& to, float value, Slid changed) {
    return AddSlider(to, Tr(Str::Smoothing), {0, 1, 0.01f, [](float v) { return Fmt(L"%d%%", static_cast<int>(std::lround(v * 100))); }}, value,
                     std::move(changed));
}

void InkSpot::SetChosen(bool chosen) {
    if (chosen == chosen_) return;
    chosen_ = chosen;
    Invalidate();
}

void InkSpot::Paint(Canvas& canvas) {
    constexpr float kSpot = 10.5f, kRing = 15, kRingLine = 2;
    const Point middle = LocalBounds().Center();
    const float ring = chosen_ ? 1.0f : 0.35f * Light();
    if (ring > 0) {
        canvas.Circle(middle, kRing, White(ring));
        canvas.Circle(middle, kRing - kRingLine, theme::kBody);
    }
    const float spot = Down() ? kSpot - 1 : kSpot;
    if (!none_) return canvas.Circle(middle, spot, color_.value_or(theme::Accent().bright));
    // An empty ring with a stroke through it.
    const Color ink = chosen_ || Hovered() ? theme::kText : theme::kTextDim;
    const D2D1_POINT_2F across{spot * 0.7071f, spot * 0.7071f};
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(canvas.D2D()->CreateSolidColorBrush(D2D1::ColorF(ink.r, ink.g, ink.b, ink.a), &brush))) return;
    canvas.D2D()->DrawEllipse(D2D1::Ellipse({middle.x, middle.y}, spot - 0.75f, spot - 0.75f), brush.Get(), 1.5f);
    canvas.D2D()->DrawLine({middle.x - across.x, middle.y + across.y}, {middle.x + across.x, middle.y - across.y}, brush.Get(), 1.5f);
}

void AddInks(Column& to, std::wstring name, const std::vector<Ink>& inks, size_t chosen, std::function<void(size_t)> changed) {
    auto& spots = AddLine(to, std::move(name)).Add<Row>(4.0f);
    for (size_t i = 0; i < inks.size(); ++i) {
        auto& spot = spots.Add<InkSpot>(inks[i]);
        spot.SetChosen(i == chosen);
        spot.onClick = [&spots, i, changed] {
            for (size_t k = 0; k < spots.Children().size(); ++k) static_cast<InkSpot&>(*spots.Children()[k]).SetChosen(k == i);
            changed(i);
        };
    }
}

}  // namespace soundhud::widgets
