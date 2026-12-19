// Scenes: one choice takes the whole sound from one state to another, and one brings back what was there before. One object
// for everything that shows or changes that: the panel (panels/scenes_panel.h) and the sectors `scene`, which brings the
// one used last on, and `scene.<id>` for each of them.
//
// What a scene is, and what is taken and given back, is decided in scene_rules.h. This part carries it out, in an order in
// which nothing is louder at any moment than both before and after:
//
//   1. What has to be given back is in state.json.
//   2. The microphone is muted, if it is to be.
//   3. The devices that become quieter do. If another output device is to play and programs move to it, that one is at no
//      volume from here to 6: until they are there, nobody can set them, and Windows gives them the volumes they had on
//      that device the last time.
//   4. The other devices become the default ones.
//   5. The programs: mutes, volumes that go down, volumes that go up, then those that are unmuted.
//   6. The devices that become louder do.
//   7. The microphone is opened, if it is to be.
//
// If SoundHUD is killed on the way, what has been done is on record and what has not been done is not done any more. The scene
// counts as on and can be taken off. Only if the device that plays was at no volume, between 3 and 6, the next start does 5
// and 6: nobody would know why nothing is heard. It never opens a microphone.
//
// A scene stays on when SoundHUD exits: it is meant for hours, and the next SoundHUD can take it off. Solo, a timed mute, the
// sleep timer and push to talk lie on top of a scene: they come and go while it is on, and a scene comes and goes
// under them.
//
// While no scene is on nothing is listened to, unless something is still to be given back to a program that is not running
// or a device that is not there. While one is on, Windows tells of changes; nothing looks by itself.
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "audio/sessions.h"
#include "features/feature.h"
#include "features/microphone.h"
#include "features/output.h"
#include "features/scene_rules.h"
#include "features/solo.h"
#include "features/timers.h"
#include "features/timers_system.h"

namespace soundhud {

// UI thread only.
class Scenes {
public:
    struct Parts {
        std::shared_ptr<audio::Sessions> sessions;  // for whoever sets volumes for now, where the rules make a difference
        std::shared_ptr<audio::Sessions> forGood;   // and for a volume that somebody wants; none: the same
        std::shared_ptr<TimersSystem> system;       // one of its own: it has one listener
        std::shared_ptr<Outputs> outputs;
        MicrophoneParts microphone;
        std::shared_ptr<SoloStatus> solo;
        std::shared_ptr<Timers> timers;
        // The most that an output device may be set to, 0 to 1; and what a program is set to as it starts. Both are rules of
        // SoundHUD's, and may be missing.
        std::function<float(const std::wstring& device)> limit;
        std::function<std::optional<float>(const audio::Session&)> startsAt;
        std::function<bool(const std::wstring& path)> exists;  // see as_user::MayExist
        // See SceneApps::Around. Build 26200 does so, and 19045 does not: there a program has what it had on that device the
        // last time, and if that happens to be what the scene has given it on the other one, it is still its own.
        bool carries = false;
    };
    Scenes(Services& services, Parts parts);
    ~Scenes();
    Scenes(const Scenes&) = delete;
    Scenes& operator=(const Scenes&) = delete;

    // ---- which there are

    // As in settings.json; and after them the one that is on, if it has been taken out there meanwhile.
    std::vector<SoundScene> All() const;
    std::optional<SoundScene> Find(const std::wstring& id) const;
    // The one that is on, or is coming on; empty for none.
    std::wstring On() const;
    // Whether it is still on its way: what is to be heard at the moment is neither the one nor the other.
    bool OnItsWay() const { return going_ != nullptr; }
    // The one that was on last, or else the first; empty where there is none.
    std::wstring Last() const;

    // ---- on and off. Both return at once; what came of it is said on the monitor of `window`.

    void TurnOn(const std::wstring& id, HWND window);
    void TurnOff(HWND window);
    void Toggle(const std::wstring& id, HWND window) { id == On() ? TurnOff(window) : TurnOn(id, window); }

    // ---- making them. What takes the present state needs some milliseconds for that; `done` is called then.

    void Add(const SceneIcon& icon, std::function<void()> done = {});
    void SetIcon(const std::wstring& id, const SceneIcon& icon);
    // Takes the present state for the parts that it has; or for one, whether it has that or not.
    void Update(const std::wstring& id, std::function<void()> done = {});
    void AddPart(const std::wstring& id, ScenePart part, std::function<void()> done = {});
    // What a scene has taken as it came on, it gives back also if it does not have that part any more by then.
    void RemovePart(const std::wstring& id, ScenePart part);
    // As `from` has it: for whoever has removed it and wants it back.
    void PutBack(const std::wstring& id, const SoundScene& from, ScenePart part);
    // One that is on is taken off first.
    void Remove(const std::wstring& id, HWND window);

    // Calls `changed` when there are others, one has changed, or another is on, for as long as the result is kept.
    [[nodiscard]] std::shared_ptr<void> Watch(std::function<void()> changed);

    // SoundHUD exits. The scene stays on; a change that is going on ends where nothing is at no volume. The services may go
    // afterwards.
    void Close();

private:
    struct Going;

    // ---- one change after the other
    void Turn(std::wstring to, HWND window);
    void Resume(bool on);
    // Before it begins: gives a device that is missing the time to come back.
    void Await(const Present& now, bool microphone);
    void Begin(const Present& now);
    void Lower();
    void Switch();
    void Switched();
    void SetApps();
    void AppsMaybeSet(const audio::Listing& list);
    // Starts the time that programs have to come up on the other device. The scene does not wait for them.
    void WaitForApps();
    void Raise();
    void Open();
    void End();
    void Next();
    void Say(const std::wstring& text, ui::Notice::Tone tone, std::vector<std::wstring> names = {});
    // Sets the volumes of devices and goes on once that is done.
    void SetVolumes(std::vector<SoundChange> changes, std::function<void()> then);

    // ---- what is there
    void Look(bool microphone, std::function<void(const Present&)> done);
    // What is on record, and the scene that is on or comes on, go by the ids the devices have now. Whether any is another.
    bool Follow(const audio::OutputList* outputs, const audio::InputList* inputs);
    void WhenHeard(std::function<void()> then);
    void OnSounds(const DeviceSounds& sounds);
    void OnSessions(const audio::Listing& list);
    void ReadSessions();
    DeviceSounds AsSet(DeviceSounds sounds) const;
    std::optional<bool> MicrophoneMuted() const;
    double Now() const { return parts_.system->Awake(); }
    float Limit(const std::wstring& device) const { return parts_.limit ? parts_.limit(device) : 1.0f; }

    // ---- while a scene is on
    void Settle();
    bool Act(const audio::Listing& list);
    void Take(const std::wstring& id, std::vector<ScenePart> parts, std::function<void()> done);
    // At once, or as soon as no scene is on its way.
    void WhenStill(std::function<void()> then);

    void Load();
    void Put();
    bool Write();
    void Keep();  // the same, in a moment
    void Change(json::Value scenes);
    void Tell();

    // Callbacks can be on their way when Windows shuts down and the features are destroyed.
    template <typename F>
    auto Alive(F f) {
        return [alive = std::weak_ptr<int>(alive_), f = std::move(f)](const auto&... a) {
            if (!alive.expired()) f(a...);
        };
    }

    Services& services_;
    const Parts parts_;
    const Silenced silenced_;
    std::shared_ptr<int> alive_ = std::make_shared<int>();

    std::optional<SoundScene> on_;  // as it was when it came on
    std::wstring last_;
    SceneDevices devices_;
    SceneApps apps_;
    // SoundHUD was killed while this scene came on. Who knows how loud the device is that the apps would have played on: they
    // are left alone until the scene goes.
    bool unfinished_ = false;

    std::unique_ptr<Going> going_;
    std::optional<std::pair<std::wstring, HWND>> next_;  // asked for meanwhile
    std::vector<std::function<void()>> whenStill_;

    Presence outputsThere_{Now()}, inputsThere_{Now()};
    audio::OutputList outputs_;
    std::shared_ptr<void> hearing_, outputWatch_, inputWatch_, microphoneWatch_, soloWatch_;
    bool heard_ = false;  // sounds_ is of now
    DeviceSounds sounds_;
    uint64_t asked_ = 0;  // the ticket of the last change of a device
    std::function<void()> then_;
    std::vector<std::function<void()>> onHeard_;
    std::unique_ptr<audio::Subscription> listening_;
    uint64_t applied_ = 0;  // and of a session
    std::shared_ptr<void> expecting_;  // the end of the time that programs have to come up on another device

    std::vector<std::weak_ptr<std::function<void()>>> watchers_;
    bool closed_ = false;
};

// What is in a part, in a few words: a device, a percentage, how many apps. Empty for one that it does not have.
std::wstring WordsFor(const SoundScene& scene, ScenePart part);
// Everything that is in it.
std::wstring WordsFor(const SoundScene& scene);

// The sector `scene`, one `scene.<id>` for each there is at the time, and the scenes they work with.
std::shared_ptr<Scenes> RegisterScenes(Services& services, Actions& actions, Scenes::Parts parts);

}  // namespace soundhud
