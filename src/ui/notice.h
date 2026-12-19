// The card that tells what an action just did: "Spotify  Muted". One at a time, near the bottom of
// the screen the user is looking at, gone by itself. It never takes focus or the mouse.
//
// And a small one that stays for as long as something goes on that has to be seen all the time, a recording.
#pragma once

#include <windows.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/tr.h"

namespace soundhud::ui {

struct Notice {
    enum class Tone {
        Plain,  // something was turned on, or simply done
        Off,    // something was silenced: the text takes the colour for that
        Quiet,  // nothing happened, and this says why
    };
    // Both go into one line, so they are a few words and no sentence.
    std::wstring title;     // what it is about: a program, a device
    std::wstring text;      // what happened to it; may be empty
    std::wstring iconPath;  // the executable whose icon to show; empty for the glyph
    wchar_t glyph = 0;      // Segoe Fluent Icons code point
    Tone tone = Tone::Plain;
    HWND window = nullptr;   // shown on this window's monitor; null for the cursor's
    std::wstring iconText;   // a letter or two in place of the glyph (Solo's S); empty for the glyph
    // Names that are in `text`. Where there is no room for all of it they are cut short, and what is said about them stays.
    std::vector<std::wstring> names;

    // How loud something is now, in percent: a bar with the number behind it, in place of `text`. `most` is how loud it can
    // get; 100 when there is no limit. With Tone::Off it is muted. Shown again and again while a key is held, as one notice
    // that moves.
    struct Level {
        int percent = 0;
        int most = 100;
    };
    std::optional<Level> level;
};

// "Voice memo  0:45", with a red dot before it.
struct Ongoing {
    Str title{};                      // what is going on
    std::function<double()> seconds;  // for how long; asked once for each second that is shown
    std::optional<Str> trouble;       // why nothing comes of it at the moment: "Muted"
    HWND window = nullptr;            // as in a Notice
    std::wstring name;                // in place of the title, where that is no word of SoundHUD's: the app being recorded
};

// What can go on at the same time. Each has a line of its own.
enum class Going { Microphone, App };
inline constexpr size_t kGoings = 2;

class Notices {
public:
    virtual ~Notices() = default;
    // Replaces the card on screen, if there is one. UI thread.
    virtual void Show(const Notice& notice) = 0;
    // Shows this from now on, until it is called with nothing for the same `line`; given again, it changes what it says.
    // Both lines can be there at once. Other notices come above them meanwhile. UI thread.
    virtual void Stay(const std::optional<Ongoing>& ongoing, Going line = Going::Microphone) { (void)ongoing, (void)line; }
};

}  // namespace soundhud::ui
