#include "widgets/setting_lines.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/language.h"
#include "core/log.h"
#include "core/tr.h"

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

Slider& AddThickness(Column& to, float value, Scale scale, Slid changed) {
    scale.words = [](float v) { return Fmt(L"%.1f", v); };
    return AddSlider(to, Tr(Str::Thickness), std::move(scale), value, std::move(changed));
}

Slider& AddSmoothing(Column& to, float value, Slid changed) {
    return AddSlider(to, Tr(Str::Smoothing), {0, 1, 0.01f, [](float v) { return Fmt(L"%d%%", static_cast<int>(std::lround(v * 100))); }}, value,
                     std::move(changed));
}

Slider& AddCorners(Column& to, float value, float most, Slid changed) {
    return AddSlider(to, Tr(Str::Corners), {0, most, 1, [](float v) { return Fmt(L"%d", static_cast<int>(std::lround(v))); }}, value, std::move(changed));
}

}  // namespace soundhud::widgets
