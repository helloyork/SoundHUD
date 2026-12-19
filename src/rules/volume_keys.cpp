#include "rules/volume_keys.h"

#include <windows.h>

#include <algorithm>

namespace soundhud::rules {

KeyChange ChangeFor(const KeyPress& press, int percent, bool muted, int limit) {
    KeyChange change;
    if (press.key == VK_VOLUME_MUTE) {
        if (!press.repeat) change.muted = !muted;
        return change;
    }
    const int step = press.fine ? kFineStep : kKeyStep;
    const int to = std::clamp(percent + (press.key == VK_VOLUME_UP ? step : -step), 0, std::max(limit, 0));
    if (to != percent) change.percent = to;
    if (press.key == VK_VOLUME_UP && muted) change.muted = false;
    return change;
}

}  // namespace soundhud::rules
