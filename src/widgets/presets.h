// The styles of widgets that the user has kept, to use them again. In settings.json, each as in style.h:
//
//   "widgets": { "presets": [ { "format": 1, "type": "waveform", "look": { ... }, "settings": { ... } }, ... ] }
//
// They have no names: each is shown by drawing it. Whatever in the list cannot be read stays in the file as it is, and is
// not shown. UI thread only.
//
// Beside them there are those that SoundHUD brings with it (ReadyMade). They are part of the type and in no file, they do not
// count towards the most there can be, and nobody can remove them.
#pragma once

#include <vector>

#include "core/store.h"
#include "widgets/style.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

// The styles that this type brings with it, complete, in the order they are offered in.
std::vector<WidgetStyle> ReadyMade(const WidgetType& type);

class Presets {
public:
    static constexpr size_t kMost = 12;  // of each type

    Presets(Store& settings, const WidgetTypes& types) : settings_(settings), types_(types) {}  // which outlive it

    // The user's, in the order they were kept, no two alike, and no more than kMost. One that is ready-made as well is not
    // among them, but stays in the file.
    std::vector<WidgetStyle> Of(const WidgetType& type) const;
    // False when there are as many as there can be. One that is there already, or ready-made, stays the only one.
    bool Keep(const WidgetStyle& style);
    void Remove(const WidgetStyle& style);

private:
    Store& settings_;
    const WidgetTypes& types_;
};

}  // namespace soundhud::widgets
