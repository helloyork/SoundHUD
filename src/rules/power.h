// When the computer falls asleep and when it wakes.
#pragma once

#include <functional>
#include <memory>

namespace soundhud::rules {

// Calls `told` on the UI thread, with true as it wakes and false as it falls asleep, for as long as the result is kept.
[[nodiscard]] std::shared_ptr<void> WatchSleep(std::function<void(bool awake)> told);

}  // namespace soundhud::rules
