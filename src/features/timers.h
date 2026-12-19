// Two things with an end: the output device muted for a while, and a sleep timer. One object runs both, for the sectors
// (`mute.timed`, `sleep.timer`), the panel (panels/timers_panel.h) and the widget (widgets/countdown.h) alike.
//
// Timed mute mutes the default output device and unmutes it when the time is up. When another device becomes the
// default one, that one is muted and the first gets its sound back. Whoever unmutes the device by other means ends the
// timer, without a word. Nothing starts when the device is muted already: there would be nothing to give back.
//
// The sleep timer, when its time is up, takes the master volume down to nothing in half a minute, pauses every player
// that plays, and puts the volume back to what it was. If a program without a player is still playing then, the device
// is muted as well, until somebody unmutes it. Turning the volume up while it falls ends the timer.
//
// What a device has to get back is in state.json before it is taken, and is given back when the timer ends, when SoundHUD
// exits or Windows signs off, when a device that was away is back, and at the next start after a crash. The mute ends
// with SoundHUD; a sleep timer that still has time left goes on when SoundHUD is back.
//
// The time goes by the clock on the wall, also while the computer sleeps. Each timer waits with one timer of the system,
// and nothing else happens until then unless somebody looks (Watch).
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "audio/sessions.h"
#include "features/feature.h"
#include "features/media.h"
#include "features/timers_system.h"

namespace soundhud {

enum class TimerKind { Mute, Sleep };

// What can be chosen.
inline constexpr int kTimerMinutes[] = {5, 10, 15, 30, 45, 60, 90, 120};

inline constexpr wchar_t kTimersGlyph = 0xE916;  // Stopwatch; the timed mute has it too, as Mute is what Mute app has
inline constexpr wchar_t kMutedGlyph = 0xE74F;   // Mute, for a device that stays muted
inline constexpr wchar_t kSleepGlyph = 0xE708;   // QuietHours, a moon
inline wchar_t GlyphOf(TimerKind kind) { return kind == TimerKind::Mute ? kTimersGlyph : kSleepGlyph; }
const std::wstring& NameOf(TimerKind kind);

struct TimerState {
    bool on = false;
    // The sleep timer is through, and has muted the device until somebody unmutes it. No time is left then.
    bool muted = false;
    // In seconds. The sleep timer is over when nothing can be heard any more.
    double left = 0, length = 0;
    bool operator==(const TimerState&) const = default;
};

// A time as it is shown: whole minutes, and from a minute down seconds.
struct TimeShown {
    int count = 0;
    bool minutes = false;
    bool operator==(const TimeShown&) const = default;
};
TimeShown Shown(double seconds);
// "14 min", "45 s"; and the same as "14" and "min", for where the number is larger than its unit.
std::wstring Words(const TimeShown& time);
struct TimeParts {
    std::wstring number, unit;
};
TimeParts PartsOf(const TimeShown& time);
// How long it is from `seconds` left until that shows something else.
double ShownFor(double seconds);

// UI thread only.
class Timers {
public:
    struct Parts {
        std::shared_ptr<TimersSystem> system;
        std::shared_ptr<PlayerSystem> players;
        std::shared_ptr<audio::Sessions> sessions;
        double minute = 60;  // how many seconds one has; checks have short ones
    };
    Timers(Services& services, Parts parts);
    ~Timers();
    Timers(const Timers&) = delete;
    Timers& operator=(const Timers&) = delete;

    TimerState Now(TimerKind kind) const;
    // What it was last started with, or set to since: one of kTimerMinutes.
    int Minutes(TimerKind kind) const { return minutes_[Index(kind)]; }
    void SetMinutes(TimerKind kind, int minutes);

    // Starts it, or starts it anew. What came of it is said on the monitor of `window`.
    void Start(TimerKind kind, int minutes, HWND window);
    // Ends it and gives everything back.
    void Stop(TimerKind kind, HWND window);

    // While the sleep timer takes the volume of a device down, or has not given it back yet: what it will be given back.
    // For whoever else sets volumes (scenes): the volume of the moment is not the one that anybody has set.
    std::optional<float> VolumeToCome(const std::wstring& device) const;
    // Gives it back this volume instead, and is false where there is none to give back: then it is the caller's to set. It
    // is in the store for state.json and not yet in the file, so call Save on that.
    bool SetVolumeToCome(const std::wstring& device, float volume);

    // Calls `changed` when a timer goes on or off, and while one runs, whenever the time left shows something else or a ring
    // that empties with it has moved. For as long as the result is kept; with nobody there, no time passes here.
    [[nodiscard]] std::shared_ptr<void> Watch(std::function<void()> changed);

    // SoundHUD exits: gives everything back, waiting for it, and does nothing from then on. The services may go afterwards.
    void Close();

private:
    enum class Stage { Off, Counting, Fading, Settling, Muted };
    struct Run {
        bool on = false;
        double ends = 0, length = 0;
    };
    // What a device has to get back.
    struct Owed {
        enum class Try { None, Asked, Failed };
        std::wstring device;
        bool muted = false;           // it was heard before
        std::optional<float> volume;  // and this loud
        Try unmute = Try::None, louder = Try::None;
    };
    struct Request {
        double length = 0;
        HWND window = nullptr;
    };
    static size_t Index(TimerKind kind) { return kind == TimerKind::Mute ? 0 : 1; }

    void Load();
    bool Write();
    void Put();  // into the store, without writing the file
    Owed& OwedOf(const std::wstring& device);
    // In the file before anything is taken from the device. False if it cannot be written, and then nothing is owed.
    bool Owe(const std::wstring& device, bool muted, std::optional<float> volume);

    bool WantsSilence() const { return mute_.on || stage_ == Stage::Muted; }
    bool Lowered() const { return stage_ == Stage::Fading || stage_ == Stage::Settling; }

    // ---- what is done with the devices, each time they are heard of
    void Listen();
    void Step();
    void Begin(const DeviceSound* now);
    void Hold(const DeviceSound* now, std::vector<SoundChange>* changes);
    void Lower(const DeviceSound* now, std::vector<SoundChange>* changes);
    void GiveBack(std::vector<SoundChange>* changes);

    // ---- the ends
    void Arm();
    void MuteIsUp();
    void SleepIsUp();
    void Fade();
    void PausePlayers();
    void ListenForOthers();
    void LookForOthers();
    void Silence();
    void EndSleep();

    void Say(TimerKind kind, const std::wstring& text, ui::Notice::Tone tone, HWND window);
    void Changed();
    void Report();
    void Tell();
    void Tick();

    // Callbacks can be on their way when Windows shuts down and the features are destroyed.
    template <typename F>
    auto Alive(F f) {
        return [alive = std::weak_ptr<int>(alive_), f = std::move(f)](const auto&... a) {
            if (!alive.expired()) f(a...);
        };
    }

    Services& services_;
    const Parts parts_;
    std::shared_ptr<int> alive_ = std::make_shared<int>();
    int minutes_[2] = {15, 30};

    Run mute_, sleep_;  // sleep_.on while the stage is not Off
    Stage stage_ = Stage::Off;
    std::optional<Request> request_;  // a mute that waits for the devices
    std::shared_ptr<void> muteEnd_, sleepEnd_;

    std::shared_ptr<void> devices_;  // while there is something to do with them
    bool known_ = false;
    DeviceSounds sounds_;
    uint64_t applied_ = 0;  // the ticket of our last change
    std::vector<Owed> owed_;
    bool stepping_ = false;
    bool unsaved_ = false;  // state.json has something else
    bool news_ = false;     // and those who look do not know yet

    // The device that is to be silent: the default one at the moment.
    std::wstring held_;
    bool silent_ = false;  // it has been seen muted
    // What is to be said once it is.
    std::optional<HWND> sayMute_;
    bool saySleep_ = false;

    // The volume on its way down.
    std::wstring lowered_;   // the device
    float level_ = 1;        // how much of it is to be left
    float last_ = 1;         // what it was when last seen
    bool wasMuted_ = false;  // and whether it was
    bool canLower_ = true;
    uint64_t lowering_ = 0;  // the ticket of the last change of it
    double fadeFrom_ = 0;    // Awake()
    double clock_ = 0;       // Now() - Awake()
    std::shared_ptr<void> next_;

    // After it: who still plays.
    std::shared_ptr<void> players_;
    bool asked_ = false;
    int waiting_ = 0, paused_ = 0, looks_ = -1;

    std::vector<std::weak_ptr<std::function<void()>>> watchers_;
    std::shared_ptr<void> tick_;
    bool closed_ = false;
};

// The two sectors, and the timers they run. `--short-minutes` on the command line makes a minute last a second, for
// checks, which cannot wait; the half minute in which the volume falls stays what it is.
std::shared_ptr<Timers> RegisterTimers(Services& services, Actions& actions, const std::shared_ptr<audio::Sessions>& sessions);
// The same with parts of one's own, for tests.
std::shared_ptr<Timers> RegisterTimers(Services& services, Actions& actions, Timers::Parts parts);
// Those that RegisterTimers has put there.
std::shared_ptr<Timers> TimersOf(const Actions& actions);

}  // namespace soundhud
