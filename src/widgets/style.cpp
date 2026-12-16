#include "widgets/style.h"

#include <algorithm>
#include <vector>

#include "core/utf8.h"

namespace mixbar::widgets {

namespace {

constexpr std::wstring_view kBeginning = L"mixbar-widget:";
constexpr double kFormat = 1;
// A style has two levels and some twenty values. The rest is for what a later Mixbar may add, which is passed over here.
constexpr json::Limits kLimits{.depth = 4, .values = 128};

bool Has(const std::vector<std::wstring>& all, const std::wstring& one) { return std::ranges::find(all, one) != all.end(); }

json::Value Without(const std::vector<std::wstring>& left, json::Value settings) {
    for (const std::wstring& key : left) settings.Remove(key);
    return settings;
}

}  // namespace

bool WidgetStyle::operator==(const WidgetStyle& other) const {
    return json::DumpLine(SaveStyle(*this)) == json::DumpLine(SaveStyle(other));
}

WidgetStyle StyleOf(const WidgetType& type, const WidgetLook& look, const json::Value& settings) {
    const std::vector<std::wstring> left = type.NotStyle();
    const json::Value all = type.Complete(Without(left, settings));
    const json::Value fresh = type.Complete(json::Value::Object());  // has every member there is, and those in their order
    WidgetStyle style{type.Info().id, LoadLook(SaveLook(look))};
    for (const auto& [key, value] : fresh.Members())
        if (!Has(left, key)) style.settings.Set(key, all[key]);
    return style;
}

json::Value InStyle(const WidgetType& type, const WidgetStyle& style, const json::Value& settings) {
    const std::vector<std::wstring> left = type.NotStyle();
    json::Value all = type.Complete(settings);
    for (const auto& [key, value] : style.settings.Members())
        if (!Has(left, key)) all.Set(key, value);
    return type.Complete(all);
}

json::Value SaveStyle(const WidgetStyle& style) {
    json::Value v = json::Value::Object();
    v.Set(L"format", kFormat);
    v.Set(L"type", style.type);
    v.Set(L"look", SaveLook(style.look));
    v.Set(L"settings", style.settings);
    return v;
}

std::optional<WidgetStyle> LoadStyle(const json::Value& v, const WidgetTypes& types) {
    if (v[L"format"].AsNumber() != kFormat) return {};
    const WidgetType* type = types.Find(v[L"type"].AsString());
    const json::Value &look = v[L"look"], &settings = v[L"settings"];  // one that is missing is as that of a new widget
    if (!type || !(look.IsObject() || look.IsNull()) || !(settings.IsObject() || settings.IsNull())) return {};
    return StyleOf(*type, LoadLook(look), settings);
}

std::wstring StyleText(const WidgetStyle& style) {
    return std::wstring(kBeginning) + FromUtf8(json::DumpLine(SaveStyle(style))).value_or(L"");
}

std::optional<WidgetStyle> ReadStyleText(std::wstring_view text, const WidgetTypes& types) {
    constexpr std::wstring_view kSpace = L" \t\r\n\xA0\xFEFF";
    const size_t from = text.find_first_not_of(kSpace);
    if (from == text.npos) return {};
    text = text.substr(from, text.find_last_not_of(kSpace) + 1 - from);
    if (text.size() > kMostStyleText || !text.starts_with(kBeginning)) return {};
    const std::string utf8 = ToUtf8(text.substr(kBeginning.size()));
    if (utf8.size() > kMostStyleText) return {};
    const std::optional<json::Value> v = json::Parse(utf8, nullptr, kLimits);
    return v ? LoadStyle(*v, types) : std::nullopt;
}

}  // namespace mixbar::widgets
