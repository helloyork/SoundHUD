// The settings card beside the widget that is selected: how it looks, when it is out of sight, the presets of its type, and
// a way to delete it. Changes apply as they are made; there is nothing to confirm.
#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "ui/controls.h"
#include "ui/layout.h"
#include "ui/scroll.h"
#include "widgets/kept.h"
#include "widgets/preset_line.h"
#include "widgets/style.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

class SettingsCard : public ui::Card {
public:
    static constexpr float kWidth = 320;

    // `settings` are complete.
    SettingsCard(WidgetType& type, const WidgetLook& look, json::Value settings);

    void SetStatus(const Widget::Status& status);
    // Another style has been put on the widget: the same card, with all controls as they are now.
    void Show(const WidgetLook& look, json::Value settings);
    void SetPresets(std::vector<WidgetStyle> presets) { presets_->SetPresets(std::move(presets)); }  // Presets::Of
    // A few words about the style, for a moment.
    void Say(std::wstring words) { presets_->Say(std::move(words)); }
    // It is of no use any more, and stays to be seen while it fades: nobody is called from now on.
    void Retire();
    WidgetStyle Style() const { return StyleOf(type_, look_, settings_); }

    // `done` is false for as long as a slider is being dragged.
    std::function<void(const WidgetLook& look, const json::Value& settings, bool done)> onChange;
    // For this one, with the style that the widget has (Style) or is to have.
    std::function<void()> onKeep, onCopy, onPaste;
    std::function<void(const WidgetStyle& preset)> onUse, onRemovePreset;
    std::function<void()> onRemove;  // the widget
    std::function<void()> onClose;

private:
    void AddControls();
    void Changed(bool done);

    WidgetType& type_;
    WidgetLook look_;
    json::Value settings_;
    ui::Label* status_;
    ui::ScrollView* scroll_;
    ui::Column* controls_;
    PresetLine* presets_;
};

}  // namespace soundhud::widgets
