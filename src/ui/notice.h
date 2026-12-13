// The card that tells what an action just did: "Spotify  Muted". One at a time, near the bottom of
// the screen the user is looking at, gone by itself. It never takes focus or the mouse.
#pragma once

#include <windows.h>

#include <optional>
#include <string>

namespace mixbar::ui {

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

    // How loud something is now, in percent: a bar with the number behind it, in place of `text`. `most` is how loud it can
    // get; 100 when there is no limit. With Tone::Off it is muted. Shown again and again while a key is held, as one notice
    // that moves.
    struct Level {
        int percent = 0;
        int most = 100;
    };
    std::optional<Level> level;
};

class Notices {
public:
    virtual ~Notices() = default;
    // Replaces the card on screen, if there is one. UI thread.
    virtual void Show(const Notice& notice) = 0;
};

}  // namespace mixbar::ui
