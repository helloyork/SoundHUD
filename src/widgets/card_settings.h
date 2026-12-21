// What the controls on a settings card have in common: the settings they change, and the lines that several types have
// because they have the same settings. setting_lines.h has the lines that know nothing of settings.
#pragma once

#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "core/json.h"
#include "core/tr.h"
#include "ui/layout.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

// The settings a card is about, for all the controls on it.
class CardSettings {
public:
    CardSettings(json::Value all, WidgetType::Changed changed) : all_(std::move(all)), changed_(std::move(changed)) {}

    const json::Value& All() const { return all_; }
    // A control has changed this one. `done` is false while a slider is being dragged.
    void Set(const wchar_t* key, json::Value value, bool done = true) { Set({{key, std::move(value)}}, done); }
    void Set(std::vector<std::pair<const wchar_t*, json::Value>> values, bool done = true);
    // Calls it now and after each change: for what on the card depends on the settings.
    void Follow(std::function<void(const json::Value& all)> show);

private:
    json::Value all_;
    const WidgetType::Changed changed_;
    std::vector<std::function<void(const json::Value&)>> followers_;
};

// A way to draw a widget: the setting "style", and what it is called.
struct Style {
    const wchar_t* id;
    Str name;
};
// The styles, four in a row, shown by drawing them: miniatures of `type` with the settings there are. Fewer than four share
// the row. `plain` takes out of the settings whatever would make two of them look alike.
void AddStyles(ui::Column& to, const WidgetType& type, const std::shared_ptr<CardSettings>& now, const std::vector<Style>& styles,
               std::function<void(json::Value*)> plain = {});
// The colours in inks.h.
void AddInkLines(ui::Column& to, const std::shared_ptr<CardSettings>& now);

}  // namespace soundhud::widgets
