// Carries out what solo_rules.h decides about who is silent, for Solo and for A/B.
//
// It keeps what has to be restored in state.json (written before anything is changed), listens to the sessions while there
// is somebody to keep silent, and ends Solo and A/B when whoever is heard exits, or SoundHUD does.
//
// Windows remembers a mute by program, so a program that was muted and is not running when Solo ends would come back silent
// some day. This goes on listening for just those, also across restarts of SoundHUD, until the last of them has been heard
// again.
#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "audio/sessions.h"
#include "features/ab.h"
#include "features/feature.h"
#include "features/solo.h"
#include "features/solo_rules.h"

namespace soundhud {

// UI thread only. Whoever needs it shares it, and when the last of them goes, everything is given back.
class Silencer : private SoloStatus::Control, private AbStatus::Control {
public:
    // `exists` tells whether an executable is still there; tests have executables of their own.
    Silencer(Services& services, std::shared_ptr<audio::Sessions> sessions, std::function<bool(const std::wstring&)> exists = {});
    // Exiting ends Solo and A/B. Nothing can come back to the UI thread any more, so this waits.
    ~Silencer();
    Silencer(const Silencer&) = delete;
    Silencer& operator=(const Silencer&) = delete;

    const std::shared_ptr<SoloStatus>& Solo() const { return solo_; }
    const std::shared_ptr<AbStatus>& Ab() const { return ab_; }
    // Solo: on for the program in front, or off.
    void ToggleSolo(HWND foreground);

    // For Underneath. Mutes those in the list whom A/B lets be heard although they were muted; and takes the mutes of
    // whoever is in one of its groups out of `changes`, for when it is over.
    void Uncover(audio::Listing* l);
    void KeepUnderneath(std::vector<audio::Change>* changes);

private:
    // ---- SoloStatus::Control

    void Start(const std::wstring& program, HWND window) override;
    void End(HWND window) override;
    bool Heard(const audio::Session& session) const override { return rules_.Heard(session); }
    bool Silenced(const audio::Session& session) const override { return rules_.Silenced(session); }

    // ---- AbStatus::Control

    void SwitchTo(AbGroup group, HWND window) override;
    void TurnOff(HWND window) override;
    void Put(const AbApp& app, std::optional<AbGroup> group) override;

    // Callbacks can be on their way when Windows shuts down and the features are destroyed.
    template <typename F>
    audio::Sessions::Handler Alive(F f) {
        return [alive = std::weak_ptr<int>(alive_), f = std::move(f)](const audio::Listing& l) {
            if (!alive.expired()) f(l);
        };
    }

    void Ask(int& waiting, HWND window, std::function<void(const audio::Listing&)> begin);
    void Listen();
    void Begin(HWND window, const audio::Listing& l, const audio::Target& target, const std::wstring& program);
    void End(HWND window, const std::wstring& text);
    void GoOver(AbGroup group, bool solo, HWND window, const audio::Listing& l);
    void EndAb(HWND window, const std::wstring& title, const std::wstring& text);
    bool Act(const audio::Listing& l, const std::function<void()>& refuse = {});
    bool Store();
    void WatchTarget();
    void WatchGroup(const audio::Listing& l);
    void GroupProcessEnded(DWORD pid);
    void NobodyLeft();
    void Tell();

    Services& services_;
    std::shared_ptr<audio::Sessions> sessions_;
    const std::shared_ptr<SoloStatus> solo_ = std::make_shared<SoloStatus>();
    const std::shared_ptr<AbStatus> ab_ = std::make_shared<AbStatus>();
    std::shared_ptr<int> alive_ = std::make_shared<int>();
    SoloRules rules_;
    AbGroup next_ = AbGroup::B;  // see AbStatus::Next
    int requests_ = 0;
    int startingSolo_ = 0, startingAb_ = 0;  // the request that is waiting for its first list; 0 for none
    uint64_t applied_ = 0;                   // ticket of our last change
    // While A/B is on: the sessions as they are, so that going over to the other group waits for nothing. What we have
    // asked for since is in it as if it had been carried out, and `asked_` are the instances that this is about.
    audio::Listing last_;
    std::set<std::wstring> asked_;
    std::wstring news_;  // for the next line in the log
    std::unique_ptr<audio::Subscription> listening_, targetEnd_;
    // Of the group that is heard: the processes that answer for its sound, and what people call it.
    std::map<DWORD, std::unique_ptr<audio::Subscription>> groupEnds_;
    std::wstring heard_;
};

// The same sessions for whoever sets mutes that A/B lies on top of, as a scene does. An app that is heard only because its
// group is on is muted there, as it was; who is silent because of A/B is told by SoloStatus::Silenced. And what they change
// about the mutes of the two groups is heard when A/B is over: those are A/B's as long as it is on. Without this, what a
// scene has muted and A/B lets be heard would look to the scene as if its user had unmuted it, and would stay muted in the
// end.
std::shared_ptr<audio::Sessions> Underneath(const std::shared_ptr<Silencer>& silencer, std::shared_ptr<audio::Sessions> sessions);

}  // namespace soundhud
