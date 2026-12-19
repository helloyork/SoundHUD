#include "rules/power.h"

#include <windows.h>

#include <powrprof.h>

#include <utility>

#include "core/log.h"
#include "core/ui_thread.h"

namespace soundhud::rules {

namespace {

class Watch {
public:
    explicit Watch(std::function<void(bool)> told) : told_(std::make_shared<std::function<void(bool)>>(std::move(told))) {
        DEVICE_NOTIFY_SUBSCRIBE_PARAMETERS how{&Watch::Heard, this};
        const DWORD result = PowerRegisterSuspendResumeNotification(DEVICE_NOTIFY_CALLBACK, &how, &handle_);
        if (result != ERROR_SUCCESS) Log(L"rules: not told when the computer sleeps (%lu)", result);
    }
    ~Watch() {
        if (handle_) PowerUnregisterSuspendResumeNotification(handle_);  // waits for a call that is going on
    }
    Watch(const Watch&) = delete;
    Watch& operator=(const Watch&) = delete;

private:
    // On a thread of the system's.
    static ULONG CALLBACK Heard(PVOID self, ULONG what, PVOID) {
        if (what != PBT_APMSUSPEND && what != PBT_APMRESUMEAUTOMATIC) return ERROR_SUCCESS;
        ui_thread::Post([weak = std::weak_ptr(static_cast<Watch*>(self)->told_), awake = what != PBT_APMSUSPEND] {
            if (const auto told = weak.lock()) (*told)(awake);
        });
        return ERROR_SUCCESS;
    }

    const std::shared_ptr<std::function<void(bool)>> told_;
    HPOWERNOTIFY handle_ = nullptr;
};

}  // namespace

std::shared_ptr<void> WatchSleep(std::function<void(bool awake)> told) { return std::make_shared<Watch>(std::move(told)); }

}  // namespace soundhud::rules
