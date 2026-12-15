// What the widgets that show a sound have in common: to whom they listen and for how long, what they say when there is
// nothing to hear, when they go away, and their part of the settings card.
//
// They keep nothing but the last moment. A program is listened to by its process, so this looks after what happens when
// that exits: it waits for the program to play again. The sessions are only followed while there is a process to be found.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "audio/sessions.h"
#include "features/hearing.h"
#include "ui/controls.h"
#include "widgets/sound_settings.h"
#include "widgets/sound_view.h"
#include "widgets/widget.h"

namespace mixbar::widgets {

using mixbar::Ear;
using mixbar::Hearing;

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
    void Apply(const json::Value& settings, bool onBackground) final;
    bool WantsToFade() const final { return settings_.Fades() && quiet_; }
    Status GetStatus() const final;

protected:
    // `settings`: as Load returns them.
    SoundWidget(const SoundParts& parts, std::shared_ptr<SoundFollower> sound, const json::Value& settings, bool onBackground);

    // The views there are: what is seen, and the one in it that follows the sound, which may be the same.
    struct Views {
        std::unique_ptr<ui::View> all;
        SoundView* sound = nullptr;
    };
    virtual Views MakeView() = 0;
    // Takes other settings. True when the sound is to be looked at in another way from now on, and not only drawn so.
    virtual bool Take(const json::Value& settings) = 0;
    // Gives the view the look that was chosen. `bare`: there is no background, and what is white needs a dark edge.
    virtual void ShowLook(const Inks& inks, bool bare) = 0;

private:
    void Show();
    void Listen();
    void Hear(const audio::CaptureSource& source);
    void Again();
    void Heard();
    void Find(DWORD exited);

    const SoundParts parts_;
    const std::shared_ptr<SoundFollower> sound_;
    SoundSettings settings_;
    bool onBackground_;

    std::unique_ptr<audio::Subscription> listing_;  // while a process is being looked for
    std::unique_ptr<Ear> ear_;
    DWORD pid_ = 0;  // of the program being listened to

    SoundView* view_ = nullptr;
    bool fades_ = false;
    bool quiet_ = false;
};

// The settings a card is about, for all the controls on it.
class CardSettings {
public:
    CardSettings(json::Value all, WidgetType::Changed changed) : all_(std::move(all)), changed_(std::move(changed)) {}

    const json::Value& All() const { return all_; }
    // A control has changed this one. `done` is false while a slider is being dragged.
    void Set(const wchar_t* key, json::Value value, bool done = true) { Set({{key, std::move(value)}}, done); }
    void Set(std::vector<std::pair<const wchar_t*, json::Value>> values, bool done = true);
    // Calls it now and after each change: for what on the card depends on the settings.
    void Follow(std::function<void(const json::Value& all)> show);

private:
    json::Value all_;
    const WidgetType::Changed changed_;
    std::vector<std::function<void(const json::Value&)>> followers_;
};

class SoundType : public WidgetType {
public:
    std::wstring Summary(const json::Value& settings) const final;
    void AddControls(const CardParts& to, const json::Value& settings, Changed changed) final;

protected:
    SoundType(WidgetInfo info, SoundParts parts) : WidgetType(std::move(info)), parts_(std::move(parts)) {}
    const SoundParts& Parts() const { return parts_; }

    // The ways to draw it, if there are several: the setting "style", and what each is called. Shown by drawing them.
    struct Style {
        const wchar_t* id;
        Str name;
    };
    virtual std::vector<Style> Styles() const { return {}; }
    // Of the settings of a tile that stands for a style: what would make two of them look alike is taken out.
    virtual void Plain(json::Value*) const {}
    // Lines of its own, after the source and the colours.
    virtual void AddLines(const CardParts&, const std::shared_ptr<CardSettings>&) const {}

private:
    const SoundParts parts_;
};

}  // namespace mixbar::widgets
