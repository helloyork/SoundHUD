// Whose notifications make a sound: the switch "Play a sound when a notification arrives" that Windows has for each app
// under Settings > System > Notifications. Windows keeps it and obeys it; this only reads and flips it.
//
// It is in the user's registry, under Software\Microsoft\Windows\CurrentVersion\Notifications\Settings, in a key for each
// sender that has ever been there. A program without an id is known by its path. That is the name of one key, with slashes,
// or there is a key for each folder of it, below each other. Windows 10 does the second; on Windows 11 there are both.
//
// The text `SoundFile` is what is played: without it the usual sound, and when it is empty, none. So Windows writes an
// empty one to switch the sound off and deletes it to switch it on, and so does this. It is read anew for each
// notification. Nothing else is ever written, and no key is made.
#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace soundhud::rules {

struct AppSound {
    std::vector<std::wstring> ids;  // under which Windows knows it; some apps have several
    std::wstring name;
    std::wstring picture;  // for ui::Picture: its executable, or the app in Start; empty when there is neither
    bool on = true;        // one of them makes a sound
    bool operator==(const AppSound&) const = default;
};

// One sender as it is in the registry.
struct Sender {
    std::wstring id;  // the key, from Settings on
    bool sound = true;
};
// Those whose notifications are on at all. `user` is the user's registry, HKEY_CURRENT_USER outside of tests.
std::vector<Sender> ReadSenders(HKEY user);
// False if the sender has no key or Windows refuses; then nothing has been changed.
bool WriteSound(HKEY user, const std::wstring& id, bool on);

// What is known about the senders: a name and where the picture is. Nothing in `name`: nobody could say whose it is.
struct SenderFace {
    std::wstring name, picture;
};
// As one list to show: by name, those that are the same app put together, and without those that have no name.
std::vector<AppSound> ToShow(const std::vector<std::pair<Sender, SenderFace>>& senders);

// Both of the above, with what Windows knows about each: from Start, from what the app has registered, or from its file.
// Takes long the first time, some tens of milliseconds, so not for the UI thread.
std::vector<AppSound> ReadAppSounds();
// Switches all that belong to one app. False if one of them could not be.
bool SwitchAppSound(const std::vector<std::wstring>& ids, bool on);

}  // namespace soundhud::rules
