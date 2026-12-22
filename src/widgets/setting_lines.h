// The lines a settings card is made of, the same for every type of widget: a name at the left, and at the right what
// changes it. What they report is what the user did, as with all controls.
#pragma once

#include <functional>
#include <string>

#include "ui/controls.h"
#include "ui/layout.h"

namespace soundhud::widgets {

// The name, and room for something else that fills the rest of the line.
ui::Row& AddLine(ui::Column& to, std::wstring name);

// With a tip, which comes up anywhere on the line.
ui::Toggle& AddSwitch(ui::Column& to, std::wstring name, bool on, std::function<void(bool on)> changed, std::wstring tip = {});

// A slider from `least` to `most` in steps of `step`. What its value is in words is its tip. `done` is false for as long
// as it is being dragged.
struct Scale {
    float least = 0, most = 1, step = 0.01f;
    std::function<std::wstring(float value)> words;
};
using Slid = std::function<void(float value, bool done)>;
ui::Slider& AddSlider(ui::Column& to, std::wstring name, Scale scale, float value, Slid changed);
// Those that several types have.
ui::Slider& AddThickness(ui::Column& to, float value, Scale scale, Slid changed);  // in DIPs
ui::Slider& AddSmoothing(ui::Column& to, float value, Slid changed);               // from 0 to 1
ui::Slider& AddCorners(ui::Column& to, float value, float most, Slid changed);     // how round something is, in DIPs

}  // namespace soundhud::widgets
