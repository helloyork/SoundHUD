// The check modes of the overlay: pictures of it, and what it costs. Both work with the sample panels.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "overlay/layouts.h"
#include "overlay/overlay.h"

namespace soundhud::overlay {

// "2560x1440@144", or none if it is anything else.
std::optional<Screen> ParseScreen(const std::wstring& text);

// --render-overlay <folder>: overlay-<screen>.png has three panels, one of them folded up and one in the hand,
// held by two guides; overlay-empty-<screen>.png has none, and the pointer on the rail. With the names of SoundHUD's own
// panels: overlay-rail-<screen>.png has the rail as it is at first, overlay-list-<screen>.png the list of all panels,
// overlay-rail-full- and overlay-list-full- both with every panel chosen, overlay-rail-drag- a button in the hand. Painted by
// the code that paints the window, without one. The folder is created. False when something could not be written; the log
// says what.
bool RenderOverlay(const std::wstring& folder, const std::vector<Screen>& screens);

// --time-overlay <n>: opens and closes the overlay n times, drags, resizes and folds the sample panels through the
// window's messages, and logs how long each took, what the process holds before and after, and the CPU time of
// ten seconds with nothing to do. Every other panel is closed first, because the hand that does it looks at nothing.
// Runs the message loop itself, for about a minute. On a hidden desktop.
void TimeOverlay(Overlay& overlay, const Panels& panels, int count);

}  // namespace soundhud::overlay
