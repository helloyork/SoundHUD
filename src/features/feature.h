// What a feature is given and what it gives back.
//
// A feature (Solo, the replay buffer, ...) lives in files of its own under features/ and is wired up
// by one line in features.cpp. It talks to the rest of SoundHUD only through Services, and everything
// in it runs on the UI thread unless it says otherwise.
#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/store.h"
#include "ui/notice.h"
#include "wheel/wheel.h"

namespace soundhud {

// The overlay and the widgets, as features see them.
class Shell {
public:
    virtual ~Shell() = default;
    virtual void ToggleOverlay() = 0;
    // Opens the overlay with this panel open and in front; `panel` is the panel's id.
    virtual void ShowPanel(const std::wstring& panel) = 0;
    // Hides all widgets or shows them again, at once. Where there is none yet, the panel to add one opens.
    virtual void ToggleWidgets() = 0;
    virtual bool WidgetsShown() const = 0;
    virtual bool HasWidgets() const { return true; }
    // The window that Mute app and Solo mean at this moment: the one in front, or, while the overlay has
    // the focus, the one that had it before. Ask when it is needed: the user can go to another at any time.
    virtual HWND Foreground() const { return GetForegroundWindow(); }
};

// Keys of the keyboard, for features: one that is held (push to talk), some that are taken over (the volume keys), and
// "press a key" to choose one. One keyboard hook serves them all, and while no feature asks for a key there is nothing to
// it: no timer, no message.
//
// A key is a Windows virtual-key code, with the left and the right modifiers told apart: VK_RCONTROL, never VK_CONTROL.
// wheel/keys.h has its name for settings.json, which is the same in every language (KeyId, ParseKey), and ui/key_picker.h
// the one for people (KeyText) and the control to choose it with (KeyPicker).
//
// Each call gives back a Listening, and lasts as long as that is kept: put it in a member. Letting go of it ends it, at
// once and without a call of the handler. Handlers run on the UI thread, from the message loop, and may do anything, also
// let go of their own Listening. All of it can be asked for while the features are made; keys come once SoundHUD runs.
class Keys {
public:
    using Listening = std::shared_ptr<void>;
    virtual ~Keys() = default;

    // handler(true) once when `key` goes down, handler(false) when it is up again. Any key, also a modifier by itself or
    // Caps Lock. For key 0, which is no key, nothing happens and null comes back.
    //
    // The key is not taken from anybody: the program in front gets it as ever, and it types. Nor does a press count here
    // that SoundHUD keeps from the program in front: the Z of Win+Shift+Z, a hotkey, a key that is taken or picked (below).
    // A modifier is never kept, so it can be held for this and for the wheel at once: with the left Shift as the key,
    // Win+Shift+Z opens the wheel while the key is held. With Z, a Z by itself counts, and Win+Shift+Z is only the wheel.
    //
    // After handler(true) comes handler(false), unless the Listening ends first: then whoever ends it puts back what the
    // key has changed. Where the release cannot be seen (a UAC prompt, the lock screen, a window with more rights than
    // SoundHUD), handler(false) comes a tenth of a second later at most. A key that is down already when this is called
    // counts from its next press. Several features can hold the same key.
    [[nodiscard]] virtual Listening Hold(uint32_t key, std::function<void(bool down)> handler) = 0;

    // These keys are SoundHUD's: Windows and the programs get neither their presses nor their repeats nor their releases.
    // The handler gets each press, and with `repeat` each repeat while the key is held, whatever modifiers are held; ask
    // GetAsyncKeyState if they matter. Not for modifiers themselves, which are left alone. The wheel's keys, the hotkeys
    // and the Esc of the overlay come before this.
    //
    // A press from before belongs to whoever had it, up to its release. One that is going on when this ends is nobody's
    // any more, up to its release. After that the keys are Windows' again. They are by themselves when SoundHUD ends, however
    // it ends, when it has not got round to the last press for half a second, when Windows drops the hook, and while a
    // window with more rights than SoundHUD is in front. A key that is taken twice is the last one's, until that ends.
    [[nodiscard]] virtual Listening Take(std::vector<uint32_t> keys, std::function<void(uint32_t key, bool repeat)> handler) = 0;

    // "Press a key": the next key that goes down is the answer, and does nothing else, whatever it is: no hotkey, no Start
    // menu, no letter. handler(0) is for none: Esc, a click of the mouse anywhere, 10 s without a key, or the wheel is
    // open. The handler is called once, and then this is over. One at a time: from inside this call, the one before hears 0.
    [[nodiscard]] virtual Listening Pick(std::function<void(uint32_t key)> handler) = 0;
};

// Where there is no keyboard: nothing is ever pressed.
inline Keys& NoKeys() {
    class None : public Keys {
        Listening Hold(uint32_t, std::function<void(bool)>) override { return nullptr; }
        Listening Take(std::vector<uint32_t>, std::function<void(uint32_t, bool)>) override { return nullptr; }
        Listening Pick(std::function<void(uint32_t)>) override { return nullptr; }
    };
    static None none;
    return none;
}

struct Services {
    Store& settings;  // settings.json: what the user chose
    Store& state;     // state.json: what has to survive a restart or a crash
    ui::Notices& notices;
    Shell& shell;
    // For a sector whose state takes longer to find out than Describe may take: Describe answers with
    // what is known and has the rest looked up on a thread, and when the answer is there the feature
    // calls this on the UI thread. The wheel then asks every sector again, with the window that is the
    // foreground now; while it is closed nothing happens. The wheel may have closed and opened over
    // another window since the question was put, so keep an answer together with the window it is
    // about, and have Describe use it for that window only.
    std::function<void()> sectorsChanged = [] {};
    // The language was changed in the settings (core/language.h has the new one already). Whatever can be seen is made
    // again, panels included: called from a panel, the panel's view is gone when this returns. Empty where nothing is
    // seen but the panel, as in tests.
    std::function<void()> languageChanged;
    Keys& keys = NoKeys();
};

// What a wheel sector does. `foreground` is always the window that was in front when the wheel was
// summoned; it may have gone since.
class SectorAction {
public:
    virtual ~SectorAction() = default;

    // How the sector looks now: its label and glyph, and whether what it switches is on. Asked as the
    // wheel opens, before it is on screen, so the answer is what is known already; sectorsChanged asks
    // again once there is more. Never asked while the wheel stays closed, and after each opening
    // either Run or Dismiss is called: what Describe starts, they can end.
    virtual wheel::Item Describe(HWND foreground) = 0;

    // The sector was chosen. The wheel is already fading.
    virtual void Run(HWND foreground) = 0;

    // The mouse wheel turned by `steps` notches (positive is away from the user) while this sector
    // was selected. A sector with several things to choose from moves through them, puts the
    // candidate in `center`, and returns true; Run then takes the candidate. The others return false
    // and the notches go to the master volume. An empty `center` says that the candidate is not known
    // yet; after a sectorsChanged the wheel calls again with 0 steps, for the candidate as it is then.
    virtual bool Scroll(int steps, wheel::Center* center) {
        (void)steps, (void)center;
        return false;
    }

    // The wheel closed without running this, or, after a Scroll, another sector was selected: forget
    // what Scroll picked.
    virtual void Dismiss() {}
};

// Every action a sector can point at, by the id that settings.json uses for it.
class Actions {
public:
    void Add(std::wstring id, std::unique_ptr<SectorAction> action) { actions_[std::move(id)] = std::move(action); }
    // For ids that come and go while SoundHUD runs, such as one for each scene. Asked each time for an id that nobody has
    // added: null for one that there is not at the moment. What it gives has to stay for as long as the finder does.
    using Finder = std::function<SectorAction*(const std::wstring& id)>;
    void AddFinder(Finder finder) { finders_.push_back(std::move(finder)); }
    SectorAction* Find(const std::wstring& id) const {
        if (const auto it = actions_.find(id); it != actions_.end()) return it->second.get();
        for (const Finder& finder : finders_)
            if (SectorAction* action = finder(id)) return action;
        return nullptr;
    }

private:
    std::map<std::wstring, std::unique_ptr<SectorAction>> actions_;
    std::vector<Finder> finders_;
};

}  // namespace soundhud
