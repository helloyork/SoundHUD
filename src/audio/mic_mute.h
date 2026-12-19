// The microphone, muted for everybody.
//
// A program may record from any device, whichever is the default. So the microphone counts as muted only while every
// recording device that is plugged in is, and muting it mutes them all. Windows keeps these mutes: they outlast
// SoundHUD and a restart, and belong to everybody who uses the computer. Therefore:
//   - What SoundHUD mutes is handed to the caller first, to be kept where a crash does not reach it.
//   - Opening the microphone opens the default devices, which is what was asked for, and the others only where it was
//     SoundHUD that muted them. What somebody had muted before stays muted.
//   - There are mutes for now, which whoever asked for them takes back (a scene, push to talk), and mutes by hand. Taking
//     back the one opens nothing that is muted by the other, and nothing that was only opened for a while by a scene.
//   - A device that is plugged in while SoundHUD's mute is on is muted as well. One that was muted and has gone by the
//     time the microphone is opened is opened when it comes back.
//   - Windows may give a device another id while SoundHUD is not running, and has it muted under that one as well. The next
//     SoundHUD finds it by its name, but opens it only if it cannot be one that somebody else has muted: see Recognise. When
//     in doubt it stays muted.
//   - SoundHUD never opens or mutes a device because somebody else has opened one. From then on its mute is over: the
//     other devices stay muted until they are opened from here, and new ones are left alone.
//
// Nothing records here, and nothing is registered with Windows unless somebody watches, SoundHUD's mute is on, or a
// device is still to be opened when it comes back. UI thread only. A SoundHUD that runs for a check sees and changes
// only the microphones it was told to use (core/reach.h).
#pragma once

#include <windows.h>
#include <endpointvolume.h>
#include <wrl/client.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace soundhud::audio {

// A recording device that is plugged in.
struct Mic {
    std::wstring id;    // InputDevice::id
    bool main = false;  // the default one, for recording or for calls
    bool muted = false;
    bool operator==(const Mic&) const = default;
};

// What SoundHUD has done to the microphones and has to undo.
struct MicHold {
    enum class Stage {
        Open,    // not muted by SoundHUD. Those in `muted` were not plugged in when it opened the others
        Muted,   // SoundHUD's mute is on
        Broken,  // it was, until somebody else opened a device. Those in `muted` are still muted by SoundHUD
    } stage = Stage::Open;
    std::vector<std::wstring> muted;  // the devices SoundHUD muted and has not opened again, but for those in `byHand`
    // The other way round: those that somebody else had muted, and that Talk has opened since. To be muted in the end, also
    // by the next SoundHUD if this one is killed while they are open.
    std::vector<std::wstring> lent;
    // Those that SoundHUD muted because somebody wanted them muted, and not only for now: GiveBack leaves them alone.
    std::vector<std::wstring> byHand;
    // Those that somebody else had muted and that Lend has opened. SoundHUD may mute them for a while, but nobody wants them
    // open after Return.
    std::vector<std::wstring> borrowed;
    bool own = false;  // the mute that is on is one by hand: a device that comes now belongs to `byHand`
    // Every device that has been there while there was something to keep, and the name it has when no other is there
    // (InputName). One that is in none of the lists above is somebody else's. Without a name if it has been found under
    // another id since.
    std::map<std::wstring, std::wstring> known;

    // SoundHUD looks out for devices that come, whether or not anybody watches.
    bool LooksOut() const { return stage == Stage::Muted || (stage == Stage::Open && !(muted.empty() && lent.empty())); }
    // There is nothing to keep.
    bool Nothing() const { return stage == Stage::Open && muted.empty() && lent.empty() && byHand.empty() && borrowed.empty(); }
    bool operator==(const MicHold&) const = default;
};

// ---- What is decided, without Windows.

// Every one that is there; false if there is none.
bool AllMuted(const std::vector<Mic>& mics);

struct MicPlan {
    std::vector<std::wstring> mute, open;
    MicHold hold;  // as it has to be kept before `mute` is carried out
    bool operator==(const MicPlan&) const = default;
};
MicPlan PlanMute(const std::vector<Mic>& mics, const MicHold& hold);
// `defaults`: those too, whoever muted them. Without, everything is to be as it was before: those that were lent are muted.
MicPlan PlanOpen(const std::vector<Mic>& mics, const MicHold& hold, bool defaults);
// Something has changed without SoundHUD's doing. `before`: the ids of those that were there until now.
MicPlan PlanChange(const std::vector<std::wstring>& before, const std::vector<Mic>& mics, const MicHold& hold);
// After a plan has been carried out, as far as it went: those that are open now are no longer SoundHUD's business, nor are
// those that were lent and are muted again.
MicHold AfterOpening(const std::vector<Mic>& mics, MicHold hold);
// What the SoundHUD before this one has kept, with the devices that have another id now: those that nobody has seen yet and
// that are called like ones that have gone. `there`: the ids and names of those that are there now. With two of a kind
// nobody can tell which is which. So they are taken for those that SoundHUD may open only if each that has gone was one of
// them, and for those that are to be muted in the end if any was. The old ids stay, as a device may have its old one again,
// but each stands for another one only once: what happens to that one later is not about the old one.
MicHold Recognise(const std::map<std::wstring, std::wstring>& there, MicHold hold);

// ---- Windows, or what a test makes up in its place.

struct MicEndpoint {
    std::wstring id;
    bool main = false;
    Microsoft::WRL::ComPtr<IAudioEndpointVolume> volume;
    std::wstring name;  // as in MicHold::known. One without is never taken for another
};
class MicSystem {
public:
    virtual ~MicSystem() = default;
    // Both are called in the background and may take their time.
    virtual std::vector<MicEndpoint> Find() = 0;
    // Calls `changed`, on any thread, whenever a device comes or goes or becomes a default one, until what is returned
    // is destroyed.
    virtual std::shared_ptr<void> Listen(std::function<void()> changed) = 0;
};
std::shared_ptr<MicSystem> WindowsMics();

// ----

enum class MicOutcome {
    Done,
    NoMicrophone,  // none is plugged in. Muting is remembered all the same, for one that comes
    NotKept,       // what would have to be undone could not be kept, so nothing was muted
    Refused,       // Windows did not do it, or not for every device
};

class MicMute {
public:
    using Keep = std::function<bool(const MicHold&)>;

    // `kept`: what `keep` was last given, by this SoundHUD or the one before it. `keep` is called before anything is muted
    // and whenever there is less to undo. If it returns false, what was about to be muted is not.
    explicit MicMute(MicHold kept, Keep keep, std::shared_ptr<MicSystem> system = WindowsMics());
    // The microphones stay as they are. Someone who wants them back calls GiveBack before.
    ~MicMute();
    MicMute(const MicMute&) = delete;
    MicMute& operator=(const MicMute&) = delete;

    // Until what is returned is destroyed, the answers below are kept current. `changed` is called when they are known
    // for the first time and each time they change, whoever changed them; it may destroy anything. Any number at once.
    [[nodiscard]] std::shared_ptr<void> Watch(std::function<void()> changed);

    bool Known() const;  // whether the next three mean anything yet
    const std::vector<Mic>& Mics() const;
    bool Muted() const { return AllMuted(Mics()); }  // also when it was not SoundHUD
    bool Talking() const;                            // open because of Talk
    const MicHold& Hold() const;
    const std::vector<Mic>& AsFound() const;  // as they were when they became known, before anything was done to them

    // Mutes them all for now, or opens those described at the top. Done before it returns while somebody watches or the mute
    // is on; otherwise the devices have to be found first, which takes some milliseconds. `done` is called in either case.
    void Set(bool muted, std::function<void(MicOutcome)> done = {});
    // Opens only those that SoundHUD muted for now: everything is as it was before the mute.
    void GiveBack(std::function<void(MicOutcome)> done = {});
    // Whose the mute is that is on, with everything that SoundHUD has muted: by hand from here on, or for now. Nothing while
    // none is on.
    void Own(bool byHand);
    // Opens what Set(false) would, until Return: what somebody else had muted is nobody's to open after that.
    void Lend(std::function<void(MicOutcome)> done = {});
    void Return();
    // For push to talk: while the mute is on, opens what Set(false) would, and mutes it again, without the mute being over.
    // What was kept says all the time what to undo, also should SoundHUD be killed while it is open: a device that somebody
    // else had muted is kept as lent before it is opened for the first time, and is not opened if that cannot be. After that
    // `keep` is not called any more, unless a new device has come. Done before it returns; does nothing before Known, or
    // while nothing is muted from here.
    void Talk(bool open);

    struct State;

private:
    std::shared_ptr<State> state_;
};

}  // namespace soundhud::audio
