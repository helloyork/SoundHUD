// The sector that silences everybody but the program in front, and gives it all back: `solo`. The volume panel does the
// same for any program through SoloStatus.
//
// What it mutes and gives back is decided in solo_rules.h and carried out in silencer.h.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "audio/sessions.h"
#include "features/feature.h"

namespace soundhud {

// What stands for Solo wherever it is shown, in place of an icon: the letter S, as on the solo buttons of mixing desks
// and audio software. The headphones glyph means a device of that kind.
inline constexpr wchar_t kSoloIcon[] = L"S";

// Whether Solo is on and for whom, and ways to start and to end it, for whoever shows it. It may outlive the sector, and
// then Solo is off. UI thread only.
class SoloStatus {
public:
    // What the silencer does for it.
    class Control {
    public:
        virtual void Start(const std::wstring& program, HWND window) = 0;
        virtual void End(HWND window) = 0;
        virtual bool Heard(const audio::Session& session) const = 0;
        virtual bool Silenced(const audio::Session& session) const = 0;

    protected:
        ~Control() = default;
    };

    bool On() const { return on_; }
    const audio::Target& Target() const { return target_; }  // while it is on

    // For all of one program (audio::Program::key) and nothing else; or while A/B is on and the program is in one of its
    // groups, for that group. If Solo is on, it goes over to that one. As from the
    // wheel, what has to be restored is in state.json before anybody is muted, and the card comes up on the monitor of
    // `window`. Nothing happens if the program has gone meanwhile.
    void Start(const std::wstring& program, HWND window) {
        if (control_) control_->Start(program, window);
    }
    // As releasing on the sector does. Nothing while it is off.
    void End(HWND window) {
        if (on_ && control_) control_->End(window);
    }

    // Whether this session is of the program that Solo is for.
    bool Heard(const audio::Session& session) const { return control_ && control_->Heard(session); }
    // Whether it is muted because of Solo or of A/B (ab.h), and by nobody else. Also for a moment after they have ended.
    bool Silenced(const audio::Session& session) const { return control_ && control_->Silenced(session); }

    // Calls `changed` when Solo goes on or off, or over to another program or another process of the same, for as long as
    // the result is kept.
    [[nodiscard]] std::shared_ptr<void> Watch(std::function<void()> changed);

    // For the silencer.
    void Set(bool on, const audio::Target& target);
    void SetControl(Control* control) { control_ = control; }

private:
    bool on_ = false;
    audio::Target target_;
    Control* control_ = nullptr;
    std::vector<std::weak_ptr<std::function<void()>>> watchers_;
};

class Silencer;

std::shared_ptr<SoloStatus> RegisterSolo(Actions& actions, std::shared_ptr<Silencer> silencer);
// With a silencer of its own, where there is no A/B. `exists` tells whether an executable is still there; tests have
// executables of their own.
std::shared_ptr<SoloStatus> RegisterSolo(Services& services, Actions& actions, std::shared_ptr<audio::Sessions> sessions,
                                         std::function<bool(const std::wstring&)> exists = {});

}  // namespace soundhud
