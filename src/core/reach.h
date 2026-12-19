// How far this process may reach into what somebody is listening to, and to whom it may listen itself.
//
// Checks run SoundHUD beside a person who is using the computer. What such a SoundHUD may change must not depend on its
// settings, because it has others than the check meant as soon as it cannot read them, and the default wheel has a
// sector that switches the output device. So the functions below are asked right where Windows is told to change
// something, and whatever is above them (sectors, panels, scripts that press them) cannot get past.
//
// A refusal is logged, and to the caller it looks like a device or a player that refuses.
//
// The microphone is not only a setting: whoever opens one hears the person in front of it. So a SoundHUD that runs for a
// check does not even know which recording devices there are, except those that --microphone names, with or without
// --change-sound. To everything above audio/devices.h it is as if the others were not plugged in.
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace soundhud {

enum class Reach {
    Everything,  // the user's own SoundHUD
    OwnOnly,     // one started for a check: no output device, no master volume, and only the check's programs and players
};

// The user's SoundHUD is started without arguments, so any argument at all, even a misspelt one, makes it one for a
// check. --change-sound takes that back, for checks on a virtual machine that have to switch a device; but not
// together with --sessions-under, which is for computers in use.
Reach ReachFor(const std::vector<std::wstring>& args);

// Everything until it is set. From any thread, but before anything that could change a sound.
void SetReach(Reach reach);
Reach CurrentReach();

// Whether the output device or its volume may be changed. `what` is for the log: "the master volume".
bool MayChangeOutput(const wchar_t* what);
// The recording devices named by "--microphone <id>", which may be there several times.
std::vector<std::wstring> MicrophonesIn(const std::vector<std::wstring>& args);
// From now on there are no recording devices but these, by their whole ids. Where Reach is OwnOnly there are none at all
// without this call. Before anything that asks for one; from any thread. Nothing in place of a list takes it back, for tests.
void LimitMicrophonesTo(std::optional<std::vector<std::wstring>> ids);

// Whether this recording device exists for us. Asked where they are listed and again right where one is opened.
bool KnowsMicrophone(const std::wstring& id);
bool KnowsAllMicrophones();  // there is no limit
// Whether it may be opened and listened to.
bool MayOpenMicrophone(const std::wstring& id);
// Whether this recording device may be muted, unmuted or turned up and down; `what` as below: "the mute".
bool MayChangeMicrophone(const std::wstring& id, const wchar_t* what);
// Whether another recording device may become the default: for nobody's check on a computer in use.
bool MayChangeDefaultMicrophone();

// Whether the sound of a program may be changed. `limited`: only programs of the check are visible in the first place.
bool MayChangeProgram(const std::wstring& name, bool limited);
// Whether this player exists for us: what somebody listens to is nothing for the pictures and the logs of a check. Those of
// checks have ids that begin with "SoundHUD.Test.".
bool KnowsPlayer(const std::wstring& id);
// Whether it may be told something.
bool MayCommandPlayer(const std::wstring& id);
// Whether the clipboard may be read and written: what is put there takes the place of what somebody has copied, and the
// history of the clipboard keeps it.
bool MayUseClipboard();
// Whether the settings that Windows has for the notifications of apps may be changed.
bool MayChangeNotifications();

}  // namespace soundhud
