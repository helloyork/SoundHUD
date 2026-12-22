// The colours of a widget on its settings card (inks.h): spots, of which one click puts on a colour or a gradient, and in
// their place, once the last of them is pressed, strips on which one's own are mixed.
#pragma once

#include <memory>
#include <optional>
#include <vector>

#include "ui/controls.h"
#include "ui/layout.h"
#include "widgets/card_settings.h"
#include "widgets/inks.h"

namespace soundhud::widgets {

// A colour or a gradient as a round spot. Its name is its tip.
class InkSpot : public ui::Pressable {
public:
    enum class Size { Large, Small };
    explicit InkSpot(Size size) : size_(size) {}
    // None: the place for one, with a plus in it. `sign` is an icon on the colour.
    void Show(std::optional<Inks> inks, wchar_t sign = 0);
    void SetChosen(bool chosen);
    const std::optional<Inks>& Shown() const { return inks_; }
    bool Chosen() const { return chosen_; }

protected:
    ui::Size OnMeasure(ui::Size) override;
    void Paint(ui::Canvas& canvas) override;

private:
    const Size size_;
    std::optional<Inks> inks_;
    wchar_t sign_ = 0;
    bool chosen_ = false;
};

// A slider whose track shows what it changes: the colours that there are to have.
class ColorStrip : public ui::Slider {
public:
    using Slider::Slider;
    // Colours at equal distances from one end to the other, and the one that is chosen.
    void SetColors(std::vector<ui::Color> colors, const ui::Color& chosen);
    ui::SliderTrack Track() const override;

protected:
    ui::Size OnMeasure(ui::Size) override;
    void Paint(ui::Canvas& canvas) override;

private:
    std::vector<ui::Color> colors_;
    ui::Color chosen_ = ui::White(1);
};

// All of it, and which way a gradient goes, for settings that have that.
void AddInkLines(ui::Column& to, const std::shared_ptr<CardSettings>& now);

}  // namespace soundhud::widgets
