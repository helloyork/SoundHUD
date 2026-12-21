#include "widgets/presets.h"

#include <algorithm>
#include <optional>
#include <utility>

namespace soundhud::widgets {

std::vector<WidgetStyle> ReadyMade(const WidgetType& type) {
    std::vector<WidgetStyle> all;
    for (const WidgetType::ReadyMade& one : type.ReadyMades())
        all.push_back(StyleOf(type, one.look, json::Parse(one.settings).value_or(json::Value::Object())));
    return all;
}

std::vector<WidgetStyle> Presets::Of(const WidgetType& type) const {
    const std::vector<WidgetStyle> ready = ReadyMade(type);
    std::vector<WidgetStyle> all;
    for (const json::Value& v : settings_.Root()[L"widgets"][L"presets"].Items()) {
        if (all.size() == kMost) break;
        if (v[L"type"].AsString() != type.Info().id) continue;
        std::optional<WidgetStyle> style = LoadStyle(v, types_);
        if (!style || std::ranges::find(all, *style) != all.end() || std::ranges::find(ready, *style) != ready.end()) continue;
        all.push_back(std::move(*style));
    }
    return all;
}

bool Presets::Keep(const WidgetStyle& style) {
    const WidgetType* type = types_.Find(style.type);
    if (!type) return false;
    const std::vector<WidgetStyle> all = Of(*type), ready = ReadyMade(*type);
    if (std::ranges::find(all, style) != all.end() || std::ranges::find(ready, style) != ready.end()) return true;
    if (all.size() == kMost) return false;
    json::Value& presets = settings_.Section(L"widgets").At(L"presets");
    // Something else than a list, written by hand: it becomes the first in the list, and is passed over like the rest of
    // what cannot be read.
    if (!presets.IsArray() && !presets.IsNull()) {
        json::Value strange = std::exchange(presets, json::Value::Array());
        presets.Append(std::move(strange));
    }
    presets.Append(SaveStyle(style));
    settings_.SaveSoon();
    return true;
}

void Presets::Remove(const WidgetStyle& style) {
    const json::Value& was = settings_.Root()[L"widgets"][L"presets"];
    json::Value left = json::Value::Array();
    for (const json::Value& v : was.Items()) {
        const std::optional<WidgetStyle> its = LoadStyle(v, types_);
        if (!its || !(*its == style)) left.Append(v);
    }
    if (left.Items().size() == was.Items().size()) return;
    settings_.Section(L"widgets").Set(L"presets", std::move(left));
    settings_.SaveSoon();
}

}  // namespace soundhud::widgets
