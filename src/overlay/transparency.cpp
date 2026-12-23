#include "overlay/transparency.h"

#include <windows.h>

#include <powrprof.h>
#include <winrt/Windows.UI.ViewManagement.h>

#include <condition_variable>
#include <cstring>
#include <mutex>
#include <optional>
#include <utility>

#include "core/log.h"
#include "core/ui_thread.h"

namespace soundhud::overlay {

namespace {

constexpr size_t kSavers = 2;

// As in winnt.h, where an older SDK has only the second.
constexpr GUID kSettings[kSavers] = {
    {0x550e8400, 0xe29b, 0x41d4, {0xa7, 0x16, 0x44, 0x66, 0x55, 0x44, 0x00, 0x00}},  // GUID_ENERGY_SAVER_STATUS: 0 off, 1 on, 2 on and saving more
    {0xe00958c0, 0xc213, 0x4ace, {0xac, 0x77, 0xfe, 0xcc, 0xed, 0x2e, 0xee, 0xa5}},  // GUID_POWER_SAVING_STATUS: 0 off, 1 on
};
constexpr const wchar_t* kNames[kSavers] = {L"energy saver", L"battery saver"};

bool EffectsOn() {
    try {
        return winrt::Windows::UI::ViewManagement::UISettings().AdvancedEffectsEnabled();
    } catch (...) {
        return true;  // nobody to ask: then as if it had not been asked
    }
}

// Whom Windows calls about a setting. It is there for good: that no call is under way any more once a registration has ended is
// what Windows does, but nowhere does it say so.
struct Line {
    std::mutex lock;
    std::shared_ptr<const std::function<void(uint32_t)>> told;
    void Set(std::shared_ptr<const std::function<void(uint32_t)>> to) {
        std::lock_guard<std::mutex> hold(lock);
        told.swap(to);
    }
};

Line& LineOf(Saver saver) {
    static Line* lines = new Line[kSavers];
    return lines[static_cast<size_t>(saver)];
}

ULONG CALLBACK Told(PVOID context, ULONG type, PVOID setting) {
    const auto* now = static_cast<const POWERBROADCAST_SETTING*>(setting);
    if (type != PBT_POWERSETTINGCHANGE || !now || now->DataLength < sizeof(uint32_t)) return ERROR_SUCCESS;
    uint32_t value = 0;
    std::memcpy(&value, now->Data, sizeof(value));
    auto& line = *static_cast<Line*>(context);
    std::shared_ptr<const std::function<void(uint32_t)>> told;
    {
        std::lock_guard<std::mutex> hold(line.lock);
        told = line.told;
    }
    if (told) (*told)(value);
    return ERROR_SUCCESS;
}

std::function<void()> Listen(Saver saver, std::function<void(uint32_t)> told) {
    Line& line = LineOf(saver);
    line.Set(std::make_shared<const std::function<void(uint32_t)>>(std::move(told)));
    DEVICE_NOTIFY_SUBSCRIBE_PARAMETERS to{Told, &line};
    HPOWERNOTIFY registration = nullptr;
    if (const DWORD failed = PowerSettingRegisterNotification(&kSettings[static_cast<size_t>(saver)], DEVICE_NOTIFY_CALLBACK, &to, &registration)) {
        line.Set(nullptr);
        Log(L"transparency: Windows would not tell about the %ls (%lu)", kNames[static_cast<size_t>(saver)], failed);
        return {};
    }
    return [&line, registration] {
        PowerSettingUnregisterNotification(registration);
        line.Set(nullptr);
    };
}

}  // namespace

// What has been said since Start. Each time it is another one, so that whatever is still on its way from the last time finds nobody.
struct TransparencyWatch::Heard {
    std::mutex lock;
    std::condition_variable came;
    std::array<std::optional<uint32_t>, kSavers> values;
    bool over = false;  // UI thread only: Stop has been called
};

TransparencyWatch::TransparencyWatch(TransparencyOutside outside) : outside_(std::move(outside)) {
    if (!outside_.effectsOn) outside_.effectsOn = EffectsOn;
    if (!outside_.listen) outside_.listen = Listen;
}

TransparencyWatch::~TransparencyWatch() {
    Stop();
}

void TransparencyWatch::Start(std::function<void()> onChanged) {
    if (heard_) return;
    onChanged_ = std::move(onChanged);
    heard_ = std::make_shared<Heard>();
    for (size_t i = 0; i < kSavers; ++i) {
        ends_[i] = outside_.listen(static_cast<Saver>(i), [this, i, heard = heard_](uint32_t value) {
            {
                std::lock_guard<std::mutex> hold(heard->lock);
                heard->values[i] = value;
            }
            heard->came.notify_all();
            ui_thread::Post([this, i, heard] {
                if (heard->over) return;
                silent_[i] = false;  // it was only late
                Hear();
            });
        });
    }
    std::array<bool, kSavers> late{};
    {
        const auto missing = [&](size_t i) { return ends_[i] && !silent_[i] && !heard_->values[i]; };
        std::unique_lock<std::mutex> hold(heard_->lock);
        heard_->came.wait_for(hold, outside_.wait, [&] { return !missing(0) && !missing(1); });
        for (size_t i = 0; i < kSavers; ++i) late[i] = missing(i);
    }
    for (size_t i = 0; i < kSavers; ++i) {
        if (!late[i]) continue;
        silent_[i] = true;
        Log(L"transparency: Windows says nothing about the %ls; it is taken to be off", kNames[i]);
    }
    saverOn_ = SaverOn();
}

void TransparencyWatch::Stop() {
    if (!heard_) return;
    heard_->over = true;
    for (auto& end : ends_)
        if (const auto call = std::exchange(end, nullptr)) call();
    heard_.reset();
    onChanged_ = nullptr;
}

Transparency TransparencyWatch::Now() const {
    if (!outside_.effectsOn()) return Transparency::EffectsOff;
    return saverOn_ ? Transparency::EnergySaver : Transparency::Shown;
}

void TransparencyWatch::Hear() {
    const bool on = SaverOn();
    if (on == saverOn_) return;
    saverOn_ = on;
    Log(L"transparency: the energy saver of Windows is %ls", on ? L"on" : L"off");
    if (const auto call = onChanged_) call();  // which may stop this
}

bool TransparencyWatch::SaverOn() const {
    std::lock_guard<std::mutex> hold(heard_->lock);
    for (const auto& value : heard_->values)
        if (value.value_or(0)) return true;
    return false;
}

TransparencyWatch& WindowsTransparency() {
    static auto* watch = new TransparencyWatch;  // never destroyed: at the end, Windows may be calling
    return *watch;
}

}  // namespace soundhud::overlay
