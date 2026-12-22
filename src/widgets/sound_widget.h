// What the widgets that show a sound have in common: to whom they listen and for how long, what they say when there is
// nothing to hear, when they go away, and their part of the settings card.
//
// They keep nothing but the last moment. A program is listened to by its process, so this looks after what happens when
// that exits: it waits for the program to play again. What the program had started may go on playing, and is listened to
// until that has exited too. The sessions are only followed while there is a process to be found.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "audio/sessions.h"
#include "features/hearing.h"
#include "ui/controls.h"
#include "widgets/card_settings.h"
#include "widgets/sound_settings.h"
#include "widgets/sound_view.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

using soundhud::Ear;
using soundhud::Hearing;

// Who plays and how to listen to it: the same for every widget of a type.
struct SoundParts {
    std::shared_ptr<audio::Sessions> sessions;
    // The view reads a little at a time. Two seconds are for when it was held up.
    Hearing hearing = Hearing::Real(2);
};

class SoundWidget : public Widget {
public:
    std::unique_ptr<ui::View> CreateView(bool fades) final;
    void DestroyView() final;
    void Apply(const json::Value& settings, Ground ground) final;
    bool WantsToFade() const final { return settings_.Fades() && quiet_; }
    Status GetStatus() const final;

protected:
    // `settings`: as Load returns them.
    SoundWidget(const SoundParts& parts, std::shared_ptr<SoundFollower> sound, const json::Value& settings, Ground ground);

    // The views there are: what is seen, and the one in it that follows the sound, which may be the same.
    struct Views {
        std::unique_ptr<ui::View> all;
        SoundView* sound = nullptr;
    };
    virtual Views MakeView() = 0;
    // Takes other settings. True when the sound is to be looked at in another way from now on, and not only drawn so.
    virtual bool Take(const json::Value& settings) = 0;
    // Gives the view the look that was chosen, for what is behind it.
    virtual void ShowLook(const Inks& inks, Ground ground) = 0;

private:
    void Show();
    void Listen();
    void Hear(const audio::CaptureSource& source);
    void Hush();
    void LetGo();
    void Forget();
    void Again();
    void Heard();
    void Find(DWORD exited);

    const SoundParts parts_;
    const std::shared_ptr<SoundFollower> sound_;
    SoundSettings settings_;
    Ground ground_;

    std::unique_ptr<audio::Subscription> listing_;  // while a process is being looked for
    std::unique_ptr<Ear> ear_;
    DWORD pid_ = 0;  // of the program being listened to
    std::unique_ptr<audio::Subscription> end_;  // of that program and of all it has started
    bool over_ = false;                         // that has come

    SoundView* view_ = nullptr;
    bool fades_ = false;
    bool quiet_ = false;
};

class SoundType : public WidgetType {
public:
    std::vector<std::wstring> NotStyle() const final;
    std::wstring Summary(const json::Value& settings) const final;
    void AddControls(const CardParts& to, const json::Value& settings, Changed changed) final;

protected:
    SoundType(WidgetInfo info, SoundParts parts) : WidgetType(std::move(info)), parts_(std::move(parts)) {}
    const SoundParts& Parts() const { return parts_; }

    // The ways to draw it, if there are several.
    virtual std::vector<Style> Styles() const { return {}; }
    // Of the settings of a tile that stands for a style: what would make two of them look alike is taken out.
    virtual void Plain(json::Value*) const {}
    // Lines of its own, after the styles and the colours.
    virtual void AddLines(const CardParts&, const std::shared_ptr<CardSettings>&) const {}

private:
    const SoundParts parts_;
};

}  // namespace soundhud::widgets
