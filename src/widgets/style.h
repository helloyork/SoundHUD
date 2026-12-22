// The style of a widget: how it looks, apart from what it shows and from when it is out of sight. It can be kept as a preset (presets.h), used for another
// widget of that type, and given to somebody as one line of text:
//
//   soundhud-widget:{"format":1,"type":"waveform","look":{"opacity":1,...},"settings":{"style":"bars",...}}
//
// What is read here was written by strangers. Nothing of it is taken as it is: only members that the type knows, each with
// a value that the type makes sense of (WidgetType::Complete), and never one that says what the widget shows. Nor does a
// style say when a widget is out of sight. For full screen and screen capture that is a matter of safety: else a line from
// somebody could put a widget into the recordings of whoever pastes it. And whether one fades out in silence is as its user
// has set it, whatever look they try on. SoundHUD 0.1.0 wrote that into its styles ("fade"); it is passed over.
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "core/json.h"
#include "widgets/kept.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

struct WidgetStyle {
    std::wstring type;  // WidgetInfo::id
    WidgetLook look;    // opacity, background and corners; the rest is as that of a new widget
    json::Value settings = json::Value::Object();  // those of the type, complete, without WidgetType::NotStyle

    bool operator==(const WidgetStyle& other) const;
};

// That of a widget with this look and these settings.
WidgetStyle StyleOf(const WidgetType& type, const WidgetLook& look, const json::Value& settings);
// The settings, complete, as they are in this style of the same type. What the widget shows and whether it fades stay.
json::Value InStyle(const WidgetType& type, const WidgetStyle& style, const json::Value& settings);
// And the look: when it hides stays.
WidgetLook InStyle(const WidgetStyle& style, WidgetLook look);

// As it stands in settings.json and in the text. Nothing is read where it is no style, is one of a type that this SoundHUD
// does not have, or is written as only a later one can read it.
json::Value SaveStyle(const WidgetStyle& style);
std::optional<WidgetStyle> LoadStyle(const json::Value& value, const WidgetTypes& types);

// No text of a style is longer, in characters and in bytes of UTF-8.
inline constexpr size_t kMostStyleText = 16 * 1024;
std::wstring StyleText(const WidgetStyle& style);
// White space round it does not matter: it comes along when somebody selects a line.
std::optional<WidgetStyle> ReadStyleText(std::wstring_view text, const WidgetTypes& types);

}  // namespace soundhud::widgets
