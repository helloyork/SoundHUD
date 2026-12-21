// The presets of a type of widget, to be seen and used: on the settings card, and beside the type in the list of the
// Widgets panel. A preset has no name; it is shown by drawing a widget that looks like it.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ui/controls.h"
#include "ui/scroll.h"
#include "widgets/frame.h"
#include "widgets/style.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

// One of them, to press.
class PresetTile : public ui::Tile {
public:
    PresetTile(const WidgetType& type, WidgetStyle style, ui::Size size);
    const WidgetStyle& Style() const { return style_; }

protected:
    void OnLayout() override;
    // In a list that was opened with the button held.
    void OnDrop(const ui::PointerEvent&) override { ui::Call(onClick); }

private:
    const WidgetStyle style_;
    WidgetBody* body_;
};

// Those beside a type in the list: on one line, as wide as four however many there are, which scrolls to the rest. Null without
// any. `choose` is called once the list has closed.
std::unique_ptr<ui::View> PresetsBeside(const WidgetType& type, const std::vector<WidgetStyle>& presets,
                                        std::function<void(const WidgetStyle&)> choose);

// On the settings card: the ready-made ones, those of the user, and a plus. A click on a preset uses it, and the one that the
// widget looks like now is marked. The plus keeps the present style. While that is kept already there is nothing to add, and
// there is a minus in the same place, which removes it again: so that only the one that is marked can go, and a click on the
// plus that comes back then undoes it. Ready-made ones stay. The line scrolls to the side, and its height never changes.
class PresetLine : public ui::View {
public:
    explicit PresetLine(const WidgetType& type);

    void SetPresets(std::vector<WidgetStyle> presets);  // Presets::Of
    void SetNow(WidgetStyle now);                       // that of the widget

    std::function<void()> onKeep;
    std::function<void(const WidgetStyle& preset)> onUse, onRemove;

protected:
    ui::Size OnMeasure(ui::Size available) override;
    void OnLayout() override;

private:
    class Place;
    void AddTile(WidgetStyle style);
    void Show();
    void Reveal(const ui::View* preset);  // brings it into sight with the next layout

    const WidgetType& type_;
    WidgetStyle now_;
    ui::SideScrollView* list_;
    std::vector<PresetTile*> tiles_;
    size_t ready_ = 0;                      // so many of them, from the first one on, are ready-made
    ui::View* round_;                       // what is round the button at the end: it has the tip also while that is off
    Place* place_;
    const ui::View* wanted_ = nullptr;
};

}  // namespace soundhud::widgets
