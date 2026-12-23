// The overlay's background: what lies over the screen behind the rail and the panels, so that it is plain that the
// overlay is up; and beside it the look of the panels, which one of them needs a certain background for. The user chooses
// both in Settings, and settings.json keeps them:
//
//   "overlay": { "background": "dim", "look": "layers" }      // or "blur"; or "glass", "tinted"
//
// More kinds of background can follow (a colour, a picture): each is a name in the file and a BackgroundLook.
//
// Header only: the settings panel, which is a feature, uses it as well as the overlay.
#pragma once

#include <algorithm>
#include <functional>

#include "core/json.h"
#include "ui/theme.h"

namespace soundhud::overlay {

enum class Background {
    Dim,   // a dark veil: one colour, which DWM stretches over the screen, so there is nothing to draw. The default
    Blur,  // the screen behind blurred by DWM, under a lighter veil, so that the panels stand out from it
};

// What a background is made of.
struct BackgroundLook {
    float veil = 0;          // the opacity of the black over the screen
    bool blur = false;       // DWM blurs what is behind the overlay's window
    bool busiesGpu = false;  // DWM works on it for every frame the overlay is shown, not only when something changes
};

inline BackgroundLook LookOf(Background background) {
    switch (background) {
    case Background::Blur: return {.veil = 0.30f, .blur = true, .busiesGpu = true};
    case Background::Dim: break;
    }
    return {.veil = 0.45f};
}

// Its name in settings.json.
inline const wchar_t* NameOf(Background background) {
    return background == Background::Blur ? L"blur" : L"dim";
}

// From the root of settings.json. Missing, not a string, or a name this SoundHUD does not know (a newer one wrote it):
// Dim. What is in the file stays as it is until the user chooses something else.
inline Background ReadBackground(const json::Value& settings) {
    return settings[L"overlay"][L"background"].AsString() == NameOf(Background::Blur) ? Background::Blur : Background::Dim;
}
// Into the object "overlay" of settings.json.
inline void WriteBackground(json::Value& overlay, Background background) {
    overlay.Set(L"background", NameOf(background));
}

// The same for the look of the panels, whose names are the theme's: one it does not know is the default, and stays as well.
inline ui::theme::Look ReadLook(const json::Value& settings) {
    return ui::theme::LookNamed(settings[L"overlay"][L"look"].AsString());
}
inline void WriteLook(json::Value& overlay, ui::theme::Look look) {
    overlay.Set(L"look", ui::theme::NameOf(look));
}

// What is behind the panels: what the user has chosen, or the blur for those one can see through, which could not be read
// over anything sharp.
inline Background Behind(Background chosen, ui::theme::Look look) {
    return look == ui::theme::Look::Glass ? Background::Blur : chosen;
}

// Whether choosing it has to be confirmed first: it keeps the GPU busy, and there is no discrete GPU to take that.
inline bool AskBeforeChoosing(Background background, bool discreteGpu) {
    return LookOf(background).busiesGpu && !discreteGpu;
}

// The background and the look the user has chosen, between the settings panel, which reads and writes settings.json, and
// the overlay, which follows a change at once, also while it is shown. UI thread only.
class BackgroundChoice {
public:
    Background Get() const { return chosen_; }
    ui::theme::Look Look() const { return look_; }
    // What the two come to.
    overlay::Background Behind() const { return overlay::Behind(chosen_, look_); }
    // Both tell onChanged when it is another than before.
    void Set(Background background) {
        if (background == chosen_) return;
        chosen_ = background;
        if (onChanged) onChanged();
    }
    void SetLook(ui::theme::Look look) {
        if (look == look_) return;
        look_ = look;
        if (onChanged) onChanged();
    }
    std::function<void()> onChanged;

private:
    Background chosen_ = Background::Dim;
    ui::theme::Look look_ = ui::theme::Look::Layers;
};

// What the overlay has on while it is shown.
struct Worn {
    float veil = 0;
    bool blurred = false;  // so the bodies of a look one can see through are seen through
};
// `blur` has the window blur what is behind it, or stop, and returns whether it does now: Windows may refuse. Without the
// blur, the lighter veil that goes with it would leave the panels on a busy screen.
inline Worn PutOn(const BackgroundChoice& chosen, const std::function<bool(bool on)>& blur) {
    const BackgroundLook look = LookOf(chosen.Behind());
    const bool blurred = blur(look.blur);
    return {look.blur && !blurred ? std::max(look.veil, LookOf(Background::Dim).veil) : look.veil, blurred};
}

// Has the window blur what is behind it from now on, or not any more, where that is not so already. `set` does it and returns
// whether Windows did. A blur goes with the next picture of the screen, and what is painted comes with one after that: so
// `paintSolid` is called before, where the bodies are seen through, or the screen would be sharp in them for a moment.
// Returns whether there is a blur now.
inline bool ChangeBlur(bool there, bool wanted, bool seenThrough, const std::function<void()>& paintSolid, const std::function<bool(bool on)>& set) {
    if (there == wanted) return there;
    if (there && seenThrough) paintSolid();
    return set(wanted) ? wanted : there;
}

}  // namespace soundhud::overlay
