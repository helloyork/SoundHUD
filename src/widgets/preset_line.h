// The presets of a type of widget, to be seen and used: on the settings card, and beside the type in the list of the
// Widgets panel. A preset has no name; it is shown by drawing a widget that looks like it.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ui/controls.h"
#include "ui/layout.h"
#include "ui/scene.h"
#include "ui/scroll.h"
#include "widgets/frame.h"
#include "widgets/style.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

// One of them, to press.
class PresetTile : public ui::Tile {
public:
    static constexpr float kWidth = 44, kHeight = 32;

    PresetTile(const WidgetType& type, WidgetStyle style);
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

// On the settings card. A click on a preset uses it, the plus keeps the present style as one, and the one that the widget
// looks like now is marked and can be removed. The style can be copied from here and pasted. Its height never changes.
class PresetLine : public ui::Column {
public:
    explicit PresetLine(const WidgetType& type);

    void SetPresets(std::vector<WidgetStyle> presets);  // Presets::Of
    void SetNow(WidgetStyle now);                       // that of the widget
    // In place of the name of the line, for a moment.
    void Say(std::wstring words);

    std::function<void()> onKeep, onCopy, onPaste;
    std::function<void(const WidgetStyle& preset)> onUse, onRemove;

private:
    class Strip;
    void Show();
    void ShowName();

    const WidgetType& type_;
    WidgetStyle now_;
    std::vector<PresetTile*> tiles_;
    ui::Label* name_;
    ui::IconButton* remove_;
    Strip* strip_;
    ui::View* plus_;       // what is round the button with the plus: it has the tip also while that is off
    ui::Scene::Timer saying_ = 0;

protected:
    void OnReset() override;
};

}  // namespace soundhud::widgets
