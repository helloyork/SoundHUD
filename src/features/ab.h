// A/B: two groups of apps, of which one is heard while the other one is silent, and both are put back in the end. The
// sector `ab` makes the groups and goes over from one to the other; the volume panel does the same through AbStatus.
//
// Who is in which group: ab_groups.h. What is muted and given back is decided in solo_rules.h, together with Solo, and
// carried out in silencer.h.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "audio/sessions.h"
#include "features/ab_groups.h"
#include "features/feature.h"

namespace soundhud {

class Silencer;

// What stands for A/B in place of an icon as long as neither group is heard. Then it is the letter of the one that is.
inline constexpr wchar_t kAbIcon[] = L"A/B";

// The groups and which of them is heard, and ways to change both, for whoever shows them. It may outlive the sector, and
// then A/B is off. UI thread only.
class AbStatus {
public:
    // What the silencer does for it.
    class Control {
    public:
        virtual void SwitchTo(AbGroup group, HWND window) = 0;
        virtual void TurnOff(HWND window) = 0;
        virtual void Put(const AbApp& app, std::optional<AbGroup> group) = 0;

    protected:
        ~Control() = default;
    };

    const AbGroups& Groups() const { return groups_; }
    // The group that is heard. None while A/B is off.
    std::optional<AbGroup> Active() const { return active_; }
    // The one to go over to: the one that is silent, or that was when A/B was on the last time. B at first.
    AbGroup Next() const { return next_; }

    // This group is heard from now on, and the other one silent. Nothing happens but a notice when nobody in it uses audio.
    void SwitchTo(AbGroup group, HWND window) {
        if (control_) control_->SwitchTo(group, window);
    }
    // Everybody is as they were.
    void TurnOff(HWND window) {
        if (active_ && control_) control_->TurnOff(window);
    }
    // Into this group and out of the other one, or out of both. While A/B is on that is heard at once.
    void Put(const AbApp& app, std::optional<AbGroup> group) {
        if (control_) control_->Put(app, group);
    }

    // Calls `changed` when any of the above is another, for as long as the result is kept.
    [[nodiscard]] std::shared_ptr<void> Watch(std::function<void()> changed);

    // For the silencer.
    void Set(const AbGroups& groups, std::optional<AbGroup> active, AbGroup next);
    void SetControl(Control* control) { control_ = control; }

private:
    AbGroups groups_;
    std::optional<AbGroup> active_;
    AbGroup next_ = AbGroup::B;
    Control* control_ = nullptr;
    std::vector<std::weak_ptr<std::function<void()>>> watchers_;
};

std::shared_ptr<AbStatus> RegisterAb(Services& services, Actions& actions, std::shared_ptr<audio::Sessions> sessions,
                                     std::shared_ptr<Silencer> silencer);

}  // namespace soundhud
