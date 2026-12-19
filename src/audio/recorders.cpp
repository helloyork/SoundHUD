#include "audio/recorders.h"

#include <algorithm>
#include <optional>
#include <tuple>

namespace soundhud::audio {

RecorderList RecordersIn(const Listing& list) {
    RecorderList recorders;
    for (const Session& s : list.sessions) {
        if (!s.active || s.system) continue;
        auto it = std::find_if(recorders.begin(), recorders.end(), [&](const Recorder& r) { return r.key == s.program; });
        if (it == recorders.end()) it = recorders.insert(it, Recorder{s.program, s.name, s.ownerPath, s.owner, {}});
        if (std::find(it->devices.begin(), it->devices.end(), s.device) == it->devices.end()) it->devices.push_back(s.device);
    }
    // Sessions come in the order Windows has them, which changes when one of them ends.
    for (Recorder& r : recorders) std::sort(r.devices.begin(), r.devices.end());
    std::sort(recorders.begin(), recorders.end(), [](const Recorder& a, const Recorder& b) { return std::tie(a.name, a.key) < std::tie(b.name, b.key); });
    return recorders;
}

std::shared_ptr<void> Recorders::Watch(std::function<void(const RecorderList&)> changed) {
    return sessions_->Subscribe([changed = std::move(changed), last = std::make_shared<std::optional<RecorderList>>()](const Listing& list) {
        RecorderList now = RecordersIn(list);
        if (*last && **last == now) return;  // a volume, or a session that does not record
        *last = now;
        changed(now);
    });
}

}  // namespace soundhud::audio
