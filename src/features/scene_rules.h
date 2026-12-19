// What a scene is, and what is decided when one comes or goes: over lists of devices and sessions, and nothing else.
//
// A scene is a copy of how the sound was at one moment: the output and the input device, the volume of the output device,
// whether the microphone was muted, and the volume and the mute of each app. It has some of these parts or all of them,
// and lives in settings.json, where people may write in it: what makes no sense there is left out, and left as it is.
//
// Bringing a scene on changes many things at once, and the promise is that taking it off brings back exactly what was
// there, except what somebody has changed meanwhile. So there is a record of everything that is taken: what it was, and
// what the scene has made of it. As long as it is still that, it is the scene's, and goes back to what it was. If it is
// something else, somebody else has changed it, and that stays. Another scene on top of the first changes what things are
// and not what they were.
//
// Nothing here assumes that a change it asked for has happened. It goes by the next list, and the records are written so
// that they hold at every moment in between: what is not changed yet has its old value, which is the scene's as well.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "audio/devices.h"
#include "audio/sessions.h"
#include "core/json.h"
#include "core/tr.h"
#include "features/timers_system.h"

namespace soundhud {

// ---------------------------------------------------------------- what a scene is

// The ready ones to choose from: what a scene is for, by its picture and its name.
struct SceneIcon {
    const wchar_t* id;  // in settings.json
    Str name;
    wchar_t glyph;
};
const std::vector<SceneIcon>& SceneIcons();
inline constexpr wchar_t kScenesGlyph = 0xE81E;  // MapLayers: one state of everything laid over another

enum class ScenePart { Output, Volume, Input, Microphone, Apps };
inline constexpr ScenePart kSceneParts[] = {ScenePart::Output, ScenePart::Volume, ScenePart::Input, ScenePart::Microphone, ScenePart::Apps};

struct SoundScene {
    struct Device {
        std::wstring id, name;  // the name is for people, and for when the device is not there
        bool operator==(const Device&) const = default;
    };
    struct Defaults {
        Device device;
        std::wstring calls;  // the id of the one for communications, where that is another
        bool operator==(const Defaults&) const = default;
    };
    struct Volume {  // of this device and no other: 40 % of one is nothing like 40 % of another
        Device device;
        float volume = 1;
        bool operator==(const Volume&) const = default;
    };
    struct App {
        std::wstring name, path;  // of the program as people know it (audio::Session::ownerPath)
        bool system = false;      // the system sounds, which have no path
        std::optional<float> volume;
        std::optional<bool> muted;
        bool operator==(const App&) const = default;
    };

    size_t place = 0;                 // in the list in settings.json
    std::wstring id;                  // as in the sector scene.<id>
    const SceneIcon* icon = nullptr;  // one of SceneIcons
    std::wstring name;                // one that somebody has given it; empty for the icon's
    int number = 1;                   // of those with the same icon and no name of their own

    std::optional<Defaults> output, input;
    std::optional<Volume> volume;
    std::optional<bool> muted;  // the microphone. False: opened, also when it was muted by hand. None: left as it is
    std::optional<std::vector<App>> apps;

    bool Has(ScenePart part) const;
    std::wstring Label() const;
    wchar_t Glyph() const { return icon ? icon->glyph : kScenesGlyph; }
    bool operator==(const SoundScene&) const = default;
};

// settings.json's "scenes": what can be made out of it. A scene without an id gets one, the same each time.
std::vector<SoundScene> ReadScenes(const json::Value& all);
// The list with one more, and with the changes to one scene. Everything else stays as somebody has written it, whether it
// makes sense or not.
json::Value AddScene(const json::Value& all, const SoundScene& scene);
json::Value RemoveScene(const json::Value& all, size_t place);
json::Value SetSceneIcon(const json::Value& all, const SoundScene& scene, const SceneIcon& icon);
// Writes the part as `from` has it, or takes it out where `from` does not have it. Apps that are not in `from` stay.
json::Value SetScenePart(const json::Value& all, const SoundScene& scene, const SoundScene& from, ScenePart part);
// An id and a number for a new one with this icon.
SoundScene NewScene(const std::vector<SoundScene>& all, const SceneIcon& icon);

// ---------------------------------------------------------------- how it is now

// Which device is the default one: for everything, and for communications.
struct Defaults {
    std::wstring device, calls;  // empty where there is none
    bool operator==(const Defaults&) const = default;
};
Defaults DefaultsIn(const audio::DeviceList& devices);

// Windows can give a device another id, at a restart for example. Where `scene` means a device that is there under another
// one (audio::Meant), it has that from now on.
void Follow(const audio::OutputList& outputs, const audio::InputList& inputs, SoundScene* scene);

// Whether SoundHUD has muted a session for a while, and nobody else has: SoloStatus::Silenced. That is nobody's wish for this
// program, and whoever does it takes it back.
using Silenced = std::function<bool(const audio::Session&)>;

struct Present {
    audio::OutputList outputs;
    audio::InputList inputs;
    DeviceSounds sounds;        // the volumes as somebody has set them, not as a timer has them at the moment
    std::optional<bool> muted;  // the microphone, for good and not only until a key is held; none: there is none
    audio::Listing sessions;
};
// Everything there is of a scene in it. The microphone is in it only when it is muted: most scenes are made while it is
// open, by people who do not think of it, and such a scene must not open it one day for somebody who has muted it. A scene
// that is to open it says so because somebody has switched that on.
SoundScene SceneOf(const Present& now, const Silenced& silenced);
// That as well, for whoever switches it on.
void AddMicrophone(const Present& now, SoundScene* scene);

// ---------------------------------------------------------------- what a scene has taken

// What something was before the first scene, and what the scene has set it to. `last` is what the scene before has set it
// to, for as long as it is not certain that this one has come that far.
template <class T>
struct Held {
    T before{}, set{};
    std::optional<T> last;
    bool theirs = false;  // somebody has changed it since: it stays as it is, unless the scene is updated to what it is now
    bool wished = false;  // and then it was: `set` is what somebody has wanted since, so `before` has to be wanted anew
};

// Tells whether somebody has made another device the default one, or Windows has because the device has gone. Windows
// tells of both things one after the other, in either order.
class DefaultKeeper {
public:
    static constexpr double kGoing = 3;  // seconds between the one and the other, at most

    explicit DefaultKeeper(std::wstring set = {}, bool byHand = false) : set_(set), expected_(std::move(set)), byHand_(byHand) {}
    // The devices as they are. `now` is a clock in seconds.
    void Look(const audio::DeviceList& devices, double now);
    bool ByHand() const { return byHand_; }

private:
    std::wstring set_, expected_, left_;
    double when_ = -kGoing;
    bool byHand_ = false;
};

// Tells a device that is gone from one that is missing for a moment. Some are there only seconds after the user has signed
// in; and one that has vanished just now may be on its way back, too. One that is there under another id is not missing at
// all: see Follow.
class Presence {
public:
    static constexpr double kReturns = 8;     // seconds that a device has to come back
    static constexpr double kArriving = 120;  // for so long after the start any that is missing may still come

    // `now` is a clock in seconds, also below.
    explicit Presence(double started) : started_(started) {}
    // The devices as they are. `followed`: there has been no other list since the last call.
    void Look(const audio::DeviceList& devices, double now, bool followed);
    // How much longer to wait for this one: 0 when it is there, and when it is gone.
    double Wait(const std::wstring& device, double now) const;

private:
    const double started_;
    std::set<std::wstring> there_;
    std::map<std::wstring, double> seen_;  // when each was there the last time, as far as anybody has looked
};

// The devices and the microphone.
class SceneDevices {
public:
    // What has to be there for `to` to come on, or for everything to go back.
    struct Needs {
        std::vector<SoundScene::Device> outputs, inputs;
    };
    Needs NeedsFor(const SoundScene* to) const;
    // As Follow above, for what is on record. The device that a scene has made the default one is not followed: if that has
    // another id now, then Windows has chosen the default since, and nobody else. Call these before anything is decided by
    // ids. Whether anything has changed.
    bool FollowOutputs(const audio::OutputList& devices);
    bool FollowInputs(const audio::InputList& devices);

    struct Plan {
        // In this order. The volumes that go down, the defaults, then the volumes that go up.
        std::optional<bool> mute;  // true: first of all. False: last of all
        bool forNow = false;       // and that is taken back when the scene goes: it was open before
        bool asBefore = false;     // the mute is taken back, rather than the microphone opened
        bool rest = false;         // somebody has opened one of those that a scene has muted: the others are to be open too
        std::vector<SoundChange> down, up;
        std::optional<Defaults> output, input;
        // The output device is at no volume from `down` until `up`.
        bool held = false;
        std::vector<std::wstring> away;  // the names of devices that are not there
    };

    struct Around {
        // The most that a device may be set to, 0 to 1; see rules/volume_limit.h.
        std::function<float(const std::wstring& device)> limit = [](const std::wstring&) { return 1.0f; };
        double now = 0;  // a clock in seconds
        // Something can be heard that is going to move to another output device, and will not be as loud there as it is to
        // be until somebody has told it. Then that device is held at no volume meanwhile.
        bool hold = false;
    };

    // `to` comes on, whatever is on now; or nothing, and everything goes back. The records are complete when this returns:
    // store them before the plan is carried out.
    Plan Turn(const SoundScene* to, const Present& now, const Around& around);
    // The plan has been carried out, as far as it went. Forgets what is as it was, and what could not be changed.
    void Turned(const SoundScene* to, const Present& after);

    // While a scene is on: the devices, or the microphone, are others.
    void LookAtOutputs(const audio::OutputList& devices, double now);
    void LookAtInputs(const audio::InputList& devices, double now);
    void LookAtMicrophone(std::optional<bool> muted);
    // `part` of the scene that is on, which was `old`, has been made anew out of how things are now: that is what it has set
    // them to.
    void Renew(const SoundScene& old, const Present& now, ScenePart part);

    // Volumes of devices that were not there when their scene went, or when they were to be raised again: what to change now
    // that they may be back. Forgets what is as it was.
    std::vector<SoundChange> GiveBack(const DeviceSounds& now, bool on);

    bool HasOutput() const { return output_.has_value(); }
    bool HasInput() const { return input_.has_value(); }
    bool HasMicrophone() const { return microphone_.has_value(); }
    bool OpensMicrophone() const { return microphone_ && !microphone_->theirs && microphone_->set && !microphone_->before; }  // when it goes
    bool OwesVolumes() const { return !volumes_.empty(); }
    // The devices that are at no volume for the moment, and what they are to be raised to; and how they are after that.
    bool Holds() const;
    std::vector<SoundChange> ToRaise() const;
    void Raised(const DeviceSounds& now);

    void Save(json::Value* to) const;
    void Load(const json::Value& from);

private:
    struct Role {
        Held<Defaults> is;
        std::wstring name;  // of the device before
        DefaultKeeper keeper;
    };
    struct Level {
        Held<float> is;
        bool low = false;  // at no volume for the moment
        int tries = 0;
        std::wstring name;  // of the device; empty where state.json is from before there were any
    };

    void TurnDefaults(std::optional<Role>& role, const std::optional<SoundScene::Defaults>& wanted, const audio::DeviceList& now,
                      double time, std::optional<Defaults>* to, std::vector<std::wstring>* away);
    static bool Ours(const Level& level, float now, float limit);

    std::optional<Role> output_, input_;
    std::map<std::wstring, Level> volumes_;  // by device
    std::optional<Held<bool>> microphone_;
};

// The programs. One that starts while a scene is on gets what the scene has for it, and what it had then comes back with
// the rest. One that is not running when the scene goes gets it when it is there again: Windows remembers what a session
// was set to, by device and executable.
//
// Windows 11 does not go by the device: a program that moves to another one while it plays has there what it had on the one
// before. If that is what a scene has given it, it is the scene's there too, though the scene has never set it on this device.
class SceneApps {
public:
    static constexpr double kStarts = 3;  // seconds in which a program that has just started may set itself
    static constexpr int kTimes = 3;      // how often that is undone
    static constexpr double kComes = 5;   // seconds that a program has to come up on another device

    // From the next Look on these are wanted; or nothing is, and everything goes back.
    void Want(const std::optional<std::vector<SoundScene::App>>& apps);
    // The ids of sessions begin with that of the device. Where one is there under another id, the records are about its
    // sessions now. Whether there are such.
    bool Follow(const audio::OutputList& devices);
    // The output device is about to change. The programs that play on `from` with something of a scene's are expected on `to`:
    // one that comes up there with exactly what it has now gets what it had before, and one that comes up with anything else
    // has that. Call this after Want. Whether there are such programs.
    bool Expect(const std::vector<audio::Session>& sessions, const Silenced& silenced, const std::wstring& from, const std::wstring& to);
    // Whether any of them has not come up yet; and they are not waited for any longer.
    bool Expects() const;
    void ExpectNobody();
    bool Wants() const { return !wanted_.empty(); }
    // Whether anything is still to be given back.
    bool Owes() const;

    struct Around {
        std::wstring output;  // the default output device
        double now = 0;       // a clock in seconds
        // What a rule of SoundHUD's sets a program to that has just started, if one does: that is what it would be without
        // the scene.
        std::function<std::optional<float>(const audio::Session&)> startsAt;
        const std::set<DWORD>* moving = nullptr;  // processes that go along to another device just now: they do not start
        bool solo = false;                        // Solo is on
        bool carries = false;                     // a program that moves has on the other device what it had on the one before
    };
    // These are there already. Whatever else comes is new.
    void Known(const std::vector<audio::Session>& sessions);
    // What to change now, in an order in which nothing is louder in between than before and after. The records are complete
    // when it returns: store them, then carry the changes out.
    //
    // As long as Solo is on, nobody is unmuted here: it may be one of those that are to be silent, and they may all be muted
    // anyway. And one that SoundHUD keeps silent for a while cannot be muted by a scene as well, so that waits for the end of
    // it too.
    std::vector<audio::Change> Look(const std::vector<audio::Session>& sessions, const Silenced& silenced, const Around& around);
    // Those among the changes of the last Look that give back what somebody has wanted before he wanted something else. The
    // rules of SoundHUD that keep the volumes of programs have to be told that it counts again.
    bool ForGood(const audio::Change& change) const { return change.volume && forGood_.count(change.instance); }
    // The scene that is on has been made anew out of these sessions: that is what it has set them to.
    void Renew(const std::vector<SoundScene::App>& apps, const std::vector<audio::Session>& sessions, const Silenced& silenced);
    // The records could not be stored, so the changes that Look has returned are not carried out.
    void TakeBack();

    void Save(json::Value* to) const;
    // `exists` as for Solo: what is recorded of a program that has been removed goes.
    void Load(const json::Value& from, const std::function<bool(const std::wstring& path)>& exists);

private:
    struct Record {  // a session that the scene has to do with
        std::wstring identifier, instance;
        std::wstring path, name;
        std::optional<Held<float>> volume;
        std::optional<Held<bool>> muted;
        std::wstring device;  // what that is called
        // It has another id since. Windows does not know the program there, so what its session has is nobody's choice.
        bool moved = false;
        bool comes = false;  // there is no such session yet: see Expect
    };
    struct There {  // a session that is there
        double since = 0;
        bool young = false;  // it has started while the scene was on
        bool back = false;   // it has run before, and what is on record of it then holds
        std::optional<float> own;     // what a rule sets it to as it starts
        std::optional<float> volume;  // what it is to have: anything else is somebody's doing
        std::optional<bool> muted;
        int undone = 0, tries = 0, triesToMute = 0;
    };
    struct Theirs {  // of a program: what somebody has changed since the scene came
        bool volume = false, muted = false;
    };

    static bool Along(const Record& other, const audio::Session& s, bool muted);
    static void TakeAlong(const audio::Session& s, const Silenced& silenced, Record* r);
    Record* RecordOf(const std::wstring& instance);
    Record& Keep(const audio::Session& s);

    std::map<std::wstring, SoundScene::App> wanted_;  // by the program's key
    std::vector<Record> records_;
    std::map<std::wstring, There> there_;    // by instance
    std::map<std::wstring, Theirs> theirs_;  // by the program's key
    bool on_ = false;
    bool first_ = true;    // no list has been looked at since Want
    bool loaded_ = false;  // nor since Load: what is not as it was set has been changed while nobody was looking
    std::optional<std::set<std::wstring>> seen_;  // the sessions of the last list; none at the start of SoundHUD
    std::set<std::wstring> forGood_;
    // For TakeBack: the sessions that the last Look wanted to change, and what there was before it.
    std::set<std::wstring> changing_;
    std::vector<Record> before_;
    std::map<std::wstring, There> thereBefore_;
};

}  // namespace soundhud
