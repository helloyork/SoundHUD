#include "features/solo.h"

#include "core/tr.h"
#include "features/silencer.h"

namespace soundhud {

std::shared_ptr<void> SoloStatus::Watch(std::function<void()> changed) {
    auto watcher = std::make_shared<std::function<void()>>(std::move(changed));
    watchers_.push_back(watcher);
    return watcher;
}

void SoloStatus::Set(bool on, const audio::Target& target) {
    if (on == on_ && target.pid == target_.pid && target.path == target_.path) return;
    on_ = on;
    target_ = target;
    std::erase_if(watchers_, [](const auto& w) { return w.expired(); });
    const auto all = watchers_;  // a call may add one
    for (const auto& weak : all)
        if (const auto watcher = weak.lock()) (*watcher)();
}

namespace {

class SoloSector : public SectorAction {
public:
    explicit SoloSector(std::shared_ptr<Silencer> silencer) : silencer_(std::move(silencer)) {}

    wheel::Item Describe(HWND) override {
        const SoloStatus& solo = *silencer_->Solo();
        if (solo.On()) return {.label = L"Solo", .on = true, .detail = solo.Target().name, .iconText = kSoloIcon};
        return {.label = L"Solo", .iconText = kSoloIcon};
    }
    void Run(HWND foreground) override { silencer_->ToggleSolo(foreground); }

private:
    const std::shared_ptr<Silencer> silencer_;
};

}  // namespace

std::shared_ptr<SoloStatus> RegisterSolo(Actions& actions, std::shared_ptr<Silencer> silencer) {
    const std::shared_ptr<SoloStatus> status = silencer->Solo();
    actions.Add(L"solo", std::make_unique<SoloSector>(std::move(silencer)));
    return status;
}

std::shared_ptr<SoloStatus> RegisterSolo(Services& services, Actions& actions, std::shared_ptr<audio::Sessions> sessions,
                                         std::function<bool(const std::wstring&)> exists) {
    return RegisterSolo(actions, std::make_shared<Silencer>(services, std::move(sessions), std::move(exists)));
}

}  // namespace soundhud
