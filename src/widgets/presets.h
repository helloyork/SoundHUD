// The styles of widgets that the user has kept, to use them again. In settings.json, each as in style.h:
//
//   "widgets": { "presets": [ { "format": 1, "type": "waveform", "look": { ... }, "settings": { ... } }, ... ] }
//
// They have no names: each is shown by drawing it. Whatever in the list cannot be read stays in the file as it is, and is
// not shown. UI thread only.
#pragma once

#include <vector>

#include "core/store.h"
#include "widgets/style.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

class Presets {
public:
    static constexpr size_t kMost = 12;  // of each type

    Presets(Store& settings, const WidgetTypes& types) : settings_(settings), types_(types) {}  // which outlive it

    // In the order they were kept, no two alike, and no more than kMost.
    std::vector<WidgetStyle> Of(const WidgetType& type) const;
    // False when there are as many as there can be. One that is there already stays the only one.
    bool Keep(const WidgetStyle& style);
    void Remove(const WidgetStyle& style);

private:
    Store& settings_;
    const WidgetTypes& types_;
};

}  // namespace soundhud::widgets
