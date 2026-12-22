// The settings card beside the widget that is selected. From the top: what it is and what it shows; looks to put on with one
// click; everything that can be set, on pages of a few lines; and what is done with its style and with the widget itself.
// Changes apply as they are made; there is nothing to confirm.
#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "ui/controls.h"
#include "ui/layout.h"
#include "ui/scene.h"
#include "ui/text.h"
#include "widgets/kept.h"
#include "widgets/pages.h"
#include "widgets/preset_line.h"
#include "widgets/style.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

// A few words that can be pressed: for what is seldom wanted, so there is nothing behind them until the pointer comes. One that
// `warns` is red, in its ink only: it is not to be the first thing to be seen on the card.
class WordButton : public ui::Pressable {
public:
    static constexpr float kPadding = 8;  // beside the words

    explicit WordButton(std::wstring words, bool warns = false);
    // Something else in their place for a moment: what came of the click. It can be pressed again all the same.
    void Say(std::wstring words);
    const std::wstring& Words() const { return text_.Text(); }  // as they are now

protected:
    ui::Size OnMeasure(ui::Size) override;
    void Paint(ui::Canvas& canvas) override;
    void OnReset() override;

private:
    void SetText(std::wstring words);

    const std::wstring words_;
    ui::TextBlock text_;
    const float own_;  // how wide its own words are
    const bool warns_;
    ui::Scene::Timer saying_ = 0;
};

class SettingsCard : public ui::Card {
public:
    static constexpr float kWidth = 320;

    // `settings` are complete.
    SettingsCard(WidgetType& type, const WidgetLook& look, json::Value settings);

    void SetStatus(const Widget::Status& status);
    // Another style has been put on the widget: the same card, with all controls as they are now, and the same page.
    void Show(const WidgetLook& look, json::Value settings);
    void SetPresets(std::vector<WidgetStyle> presets) { presets_->SetPresets(std::move(presets)); }  // Presets::Of
    // The page to be seen, or the first one where the type does not have it. onPage says which one the user chooses.
    void SetPage(Page page) { pages_->Show(page); }
    Page GetPage() const { return pages_->Shown(); }
    bool HasPage(Page page) const { return pages_->Has(page); }
    // What came of Copy style or of Paste style, in place of these words for a moment.
    void SayOfCopy(std::wstring words) { copy_->Say(std::move(words)); }
    void SayOfPaste(std::wstring words) { paste_->Say(std::move(words)); }
    // It is of no use any more, and stays to be seen while it fades: nobody is called from now on.
    void Retire();
    WidgetStyle Style() const { return StyleOf(type_, look_, settings_); }

    // `done` is false for as long as a slider is being dragged.
    std::function<void(const WidgetLook& look, const json::Value& settings, bool done)> onChange;
    std::function<void(Page page)> onPage;
    // For this one, with the style that the widget has (Style) or is to have.
    std::function<void()> onKeep, onCopy, onPaste;
    std::function<void(const WidgetStyle& preset)> onUse, onRemovePreset;
    std::function<void()> onRemove;  // the widget
    std::function<void()> onClose;

private:
    class Bar;
    class BackingTile;
    void AddControls();
    void AddBackgrounds(ui::Column& to);
    void Changed(bool done);

    WidgetType& type_;
    WidgetLook look_;
    json::Value settings_;
    Bar* bar_;
    PresetLine* presets_;
    Pages* pages_;
    std::vector<BackingTile*> backings_;
    WordButton *copy_, *paste_;
};

}  // namespace soundhud::widgets
