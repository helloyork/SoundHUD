// Notices, to look at and to measure.
#pragma once

#include <string>
#include <vector>

#include "ui/notice_card.h"

namespace soundhud::ui {

// soundhud.exe --render-ui <folder>: the cards of the features as they usually are, some that have to be cut short, and
// `more`, all on one sheet (notices-96.png).
bool RenderNotices(const std::wstring& folder, int dpi, const std::vector<Notice>& more);

// Beside them: what stays while something goes on, and another notice above it (notice-ongoing-96.png).
bool RenderOngoing(const std::wstring& folder, int dpi);

// soundhud.exe --show-notices <n>: what notices cost, measured in the running program.
// Shows this many notices one after the other, most of them in place of the last, every tenth after the
// card has gone; loses the graphics device once on the way. Then logs how long Show took, what the process
// holds after the first notice and after the last, and the CPU time of ten seconds with nothing to do.
// It goes on from the message loop; `card` must outlive it. Run it on a hidden desktop.
void StartNoticeCheck(NoticeCard& card, int count);

}  // namespace soundhud::ui
