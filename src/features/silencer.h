// Carries out what solo_rules.h decides about who is silent.
//
// It keeps what has to be restored in state.json (written before anything is muted), listens to the sessions while there is
// somebody to keep silent, and ends Solo when its program or Mixbar does.
//
// Windows remembers a mute by program, so a program that was muted and is not running when Solo ends would come back silent
// some day. This goes on listening for just those, also across restarts of Mixbar, until the last of them has been heard
// again.
#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "audio/sessions.h"
#include "features/feature.h"
#include "features/solo.h"
#include "features/solo_rules.h"

namespace mixbar {

// UI thread only. Whoever needs it shares it, and when the last of them goes, everything is given back.
class Silencer : private SoloStatus::Control {
public:
    // `exists` tells whether an executable is still there.
    Silencer(Services& services, std::shared_ptr<audio::Sessions> sessions, std::function<bool(const std::wstring&)> exists);
    // Exiting ends Solo. Nothing can come back to the UI thread any more, so this waits.
    ~Silencer();
    Silencer(const Silencer&) = delete;
    Silencer& operator=(const Silencer&) = delete;

    const std::shared_ptr<SoloStatus>& Solo() const { return status_; }
    // On for the program in front, or off.
    void ToggleSolo(HWND foreground);

private:
    // ---- SoloStatus::Control

    void Start(const std::wstring& program, HWND window) override;
    void End(HWND window) override;
    bool Heard(const audio::Session& session) const override { return rules_.Heard(session); }
    bool Silenced(const audio::Session& session) const override { return rules_.Silenced(session); }

    // Callbacks can be on their way when Windows shuts down and the features are destroyed.
    template <typename F>
    audio::Sessions::Handler Alive(F f) {
        return [alive = std::weak_ptr<int>(alive_), f = std::move(f)](const audio::Listing& l) {
            if (!alive.expired()) f(l);
        };
    }

    void Ask(HWND window, std::function<void(const audio::Listing&)> begin);
    void Listen();
    void Begin(HWND window, const audio::Listing& l, const audio::Target& target, const std::wstring& program);
    void End(HWND window, const std::wstring& text);
    bool Act(const audio::Listing& l, bool starting = false);
    bool Store();
    void WatchTarget();
    void Tell();

    Services& services_;
    std::shared_ptr<audio::Sessions> sessions_;
    const std::shared_ptr<SoloStatus> status_ = std::make_shared<SoloStatus>();
    std::shared_ptr<int> alive_ = std::make_shared<int>();
    SoloRules rules_;
    int requests_ = 0, starting_ = 0;  // the request that is waiting for its first list; 0 for none
    uint64_t applied_ = 0;             // ticket of our last change
    std::wstring news_;                // for the next line in the log
    std::unique_ptr<audio::Subscription> listening_, targetEnd_;
};

}  // namespace mixbar
