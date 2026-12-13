// Things that Mixbar does by itself when something happens, as the Rules panel (features/panels/rules_panel.h) has them:
//
//   Volume limit                           volume_limit.h     an output device gets no louder than this
//   Keep app volumes, New app volume       app_volumes.h      what a program is set to when it starts
//   Pause when headphones are unplugged    unplugged.h
//   App notification sounds                app_sounds.h       a switch of Windows', which keeps it
//   Volume key notice                      volume_keys.h      the volume keys, with a notice of Mixbar's own
//
// Those files decide, and know neither Windows nor a clock. This one listens to what they need to know and does what they
// say. A rule that is off listens to nothing. One that is on is told of events and never looks by itself, but for a moment
// after one of them (DeviceSounds, Listing), where a decision has to wait.
//
// When several want the same thing:
// - The limit is above everything: people, programs, the volume keys, a timer that gives a volume back. Whoever takes a
//   volume down wins over whoever turned it up before.
// - What is set in Mixbar is what somebody wants, also in the first seconds of a program (ByHand).
// - Mute belongs to the others: no rule mutes or unmutes, but for the key with that name.
// - Nothing is owed to anybody when Mixbar ends, however it ends: what a rule has done stays, and is what Windows has.
//
// settings.json, below `rules`: volumeLimits, an object with a percentage for each device id; keepAppVolumes;
// newAppVolume, a percentage; pauseOnUnplug; volumeKeys. state.json, below `rules`: the volumes and the programs known.
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "audio/master_volume.h"
#include "audio/sessions.h"
#include "features/feature.h"
#include "features/media.h"
#include "features/output.h"
#include "features/timers_system.h"
#include "rules/app_sounds.h"
#include "rules/app_volumes.h"
#include "rules/unplugged.h"
#include "rules/volume_limit.h"

namespace mixbar::rules {

// UI thread only.
class Rules {
public:
    // What they need of the computer. `system` is one of their own: it has one listener. Interfaces and functions, so that
    // all of it can be tested with devices, programs, players and a clock made up for the purpose.
    struct Parts {
        std::shared_ptr<TimersSystem> system;
        std::shared_ptr<audio::Sessions> sessions;
        std::shared_ptr<PlayerSystem> players;
        std::shared_ptr<OutputSystem> outputs;
        std::function<audio::VolumeEndpoint()> find = audio::DefaultVolumeEndpoint;  // for the volume keys
        std::function<std::shared_ptr<void>(std::function<void(bool awake)>)> sleep;  // see WatchSleep
        std::function<bool()> shift;                                                 // is held
        // These take long and are called from `work` only, which runs its argument where it may.
        std::function<std::vector<std::wstring>()> heard;  // see ProgramsWindowsHasHeard
        std::function<std::vector<AppSound>()> sounds = ReadAppSounds;
        std::function<bool(const std::vector<std::wstring>& ids, bool on)> switchSound = SwitchAppSound;
        std::function<void(std::function<void()>)> work;
    };
    // Windows' own for everything that can be had without the other features.
    static Parts WindowsParts();

    Rules(Services& services, Parts parts);
    ~Rules();
    Rules(const Rules&) = delete;
    Rules& operator=(const Rules&) = delete;

    // ---- what is set; all of it counts at once

    // Of this output device, in percent; VolumeLimit::kNone for none.
    int Limit(const std::wstring& device) const { return limit_.Of(device); }
    void SetLimit(const std::wstring& device, int percent);
    // While somebody is at it (see VolumeLimit::SetTrying): as long as the result is kept.
    [[nodiscard]] std::shared_ptr<void> Trying();

    bool KeepsAppVolumes() const { return apps_.Keeps(); }
    void KeepAppVolumes(bool on);
    // In percent; AppVolumes::kAsIs when new apps are left alone.
    int NewAppVolume() const { return apps_.StartsAt(); }
    void SetNewAppVolume(int percent);

    bool PausesWhenUnplugged() const { return unplug_; }
    void PauseWhenUnplugged(bool on);

    bool TakesVolumeKeys() const { return takeKeys_; }
    void TakeVolumeKeys(bool on);

    // What Windows has, read anew.
    void ReadSounds(std::function<void(std::vector<AppSound>)> done);
    void SwitchSound(const AppSound& app, bool on, std::function<void(bool worked)> done);

    // ---- for whoever sets volumes

    // The sessions, for a part of Mixbar in which somebody sets the volume of a program: what is set through this counts as
    // wanted at once.
    std::shared_ptr<audio::Sessions> ByHand();

private:
    class SetByHand;
    void Write(const wchar_t* name, json::Value value);

    void FollowDevices();
    void Enforce();

    void FollowSessions();
    void Look(const audio::Listing& list);
    void Remember();

    void FollowOutputs();
    void LookAtOutputs();
    void Pause(const std::wstring& device, wchar_t glyph);

    void FollowKeys();
    void OnKey(uint32_t key, bool repeat);

    // Callbacks can be on their way when this goes.
    template <typename F>
    auto Alive(F f) {
        return [alive = std::weak_ptr<int>(alive_), f = std::move(f)](const auto&... a) {
            if (!alive.expired()) f(a...);
        };
    }

    Services& services_;
    const Parts parts_;
    std::shared_ptr<int> alive_ = std::make_shared<int>();

    VolumeLimit limit_;
    std::weak_ptr<void> trying_;
    std::shared_ptr<void> devices_;  // while there is a limit
    std::shared_ptr<void> devicesAgain_;
    DeviceSounds sounds_;

    AppVolumes apps_;
    bool reading_ = false, readAll_ = false;  // the programs that Windows has heard
    std::unique_ptr<audio::Subscription> listening_;  // while one of the two rules is on
    std::shared_ptr<void> appsAgain_;
    audio::Listing list_;  // only while `appsAgain_` waits

    bool unplug_ = false;
    Unplugged unplugged_;
    std::shared_ptr<void> outputs_, sleep_;  // while the rule is on
    std::shared_ptr<void> outputsAgain_;
    audio::OutputList outputList_;
    struct Pausing;
    std::shared_ptr<Pausing> pausing_;

    bool takeKeys_ = false;
    audio::MasterVolume volume_;
    Keys::Listening keys_;  // while the rule is on
};

}  // namespace mixbar::rules
