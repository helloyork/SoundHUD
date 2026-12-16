// The style of a widget: how it looks, apart from what it shows. It can be kept as a preset (presets.h), used for another
// widget of that type, and given to somebody as one line of text:
//
//   mixbar-widget:{"format":1,"type":"waveform","look":{"opacity":1,...},"settings":{"style":"bars",...}}
//
// What is read here was written by strangers. Nothing of it is taken as it is: only members that the type knows, each with
// a value that the type makes sense of (WidgetType::Complete), and never one that says what the widget shows.
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "core/json.h"
#include "widgets/kept.h"
#include "widgets/widget.h"

namespace mixbar::widgets {

struct WidgetStyle {
    std::wstring type;  // WidgetInfo::id
    WidgetLook look;
    json::Value settings = json::Value::Object();  // those of the type, complete, without WidgetType::NotStyle

    bool operator==(const WidgetStyle& other) const;
};

// That of a widget with this look and these settings.
WidgetStyle StyleOf(const WidgetType& type, const WidgetLook& look, const json::Value& settings);
// The settings, complete, as they are in this style of the same type. What the widget shows stays.
json::Value InStyle(const WidgetType& type, const WidgetStyle& style, const json::Value& settings);

// As it stands in settings.json and in the text. Nothing is read where it is no style, is one of a type that this Mixbar
// does not have, or is written as only a later one can read it.
json::Value SaveStyle(const WidgetStyle& style);
std::optional<WidgetStyle> LoadStyle(const json::Value& value, const WidgetTypes& types);

// No text of a style is longer, in characters and in bytes of UTF-8.
inline constexpr size_t kMostStyleText = 16 * 1024;
std::wstring StyleText(const WidgetStyle& style);
// White space round it does not matter: it comes along when somebody selects a line.
std::optional<WidgetStyle> ReadStyleText(std::wstring_view text, const WidgetTypes& types);

}  // namespace mixbar::widgets
