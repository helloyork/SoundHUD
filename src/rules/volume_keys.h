// What a press of a volume key does to the output device, while the keys are SoundHUD's: as Windows would, but never past the
// device's limit. Decides only.
#pragma once

#include <cstdint>
#include <optional>

namespace soundhud::rules {

inline constexpr int kKeyStep = 2, kFineStep = 1;  // percent; the second with Shift

struct KeyPress {
    uint32_t key = 0;  // VK_VOLUME_UP, VK_VOLUME_DOWN or VK_VOLUME_MUTE
    bool repeat = false;
    bool fine = false;
};
struct KeyChange {
    std::optional<int> percent;
    std::optional<bool> muted;
};
// From this volume, with this limit (100 is none). Up also unmutes, as everywhere in Windows; down leaves a device muted.
// Mute answers to the press alone: it would flicker while the key is held.
KeyChange ChangeFor(const KeyPress& press, int percent, bool muted, int limit);

}  // namespace soundhud::rules
