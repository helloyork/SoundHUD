// The colours of covers, as backgrounds are made of them (TonesOf in backdrop.h). A cover has to be unpacked for that, so it is
// done on the system's thread pool, once for each cover, whoever asks.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "widgets/backdrop.h"

namespace soundhud::widgets::cover_tones {

using Cover = std::vector<uint8_t>;  // media::Cover: a picture as the player handed it over
using Ready = std::function<void(const std::optional<Tones>& tones)>;

// Nothing for one that cannot be read. With an answer already there, returns true and puts it in `now`. Otherwise returns false
// and calls `ready` with it on the UI thread later. UI thread only.
bool Get(const std::shared_ptr<const Cover>& cover, std::optional<Tones>* now, Ready ready);

}  // namespace soundhud::widgets::cover_tones
