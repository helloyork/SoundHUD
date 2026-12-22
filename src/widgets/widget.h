// What a widget is, for those who write one.
//
// A widget only shows something: it floats on top of everything, takes no mouse and no focus, and has no switches.
// The user adds as many as they like of each type on the overlay, puts them somewhere and sets them up there.
//
// A type (WidgetType) is there from SoundHUD's start to its end and does nothing by itself. A Widget is one of them
// while it can be seen: Start makes it, and from then on it runs. Out of sight means stopped: when the user hides
// the widgets, it is destroyed, and everything it has opened (a recording, a subscription) goes with it. It gets
// its settings anew the next time.
//
//   Start  ( CreateView  Apply ...  DestroyView )*  ~Widget
//
// A running widget can change places between a window of its own and the overlay, where it is dragged and set up.
// The view is another one after that, so whatever has to go on without a jump belongs in the Widget. The view it
// had stays on the screen for a moment longer, without it.
//
// Everything round the view is the same for all types and not their business: the window, where it is and how
// large, how opaque, the background, fading, hiding (WidgetLook in kept.h). A type only says in which of these looks it
// is at its best (ReadyMade).
//
// UI thread only, and nothing here may wait.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/json.h"
#include "core/tr.h"
#include "ui/geometry.h"
#include "ui/layout.h"
#include "ui/view.h"
#include "widgets/background.h"
#include "widgets/kept.h"

namespace soundhud::widgets {

struct WidgetInfo {
    std::wstring id;         // names the type in state.json; never changes once released
    Str name = Str::Waveform;  // "Waveform", on its card and in the list of those to add
    wchar_t glyph = 0;       // a code point of Segoe Fluent Icons that Segoe MDL2 Assets (Windows 10) has as well
    ui::Size size{360, 96};  // of a new one, in DIPs
    ui::Size least{80, 32};  // the user cannot make it smaller
    bool covers = false;     // it shows covers, and its background can be one (Backing::Cover)
};

class Widget {
public:
    virtual ~Widget() = default;

    // What is seen. It fills whatever size the user has given the widget, and draws no background. The caller owns
    // it; the widget keeps pointers to what it changes in it, until DestroyView. `fades`: it is taken from the screen
    // while WantsToFade says so. Not on the overlay: what cannot be seen cannot be moved.
    virtual std::unique_ptr<ui::View> CreateView(bool fades) = 0;
    virtual void DestroyView() = 0;

    // Other settings, complete ones (WidgetType::Complete). Often: with every step of a slider being dragged.
    // `ground`: what is behind it now, for which it has to choose its colours (Inks::Now, PaletteOf).
    virtual void Apply(const json::Value& settings, Ground ground) = 0;

    // Whether there is nothing to see at the moment and the user wants it to fade away then.
    virtual bool WantsToFade() const { return false; }
    // For under its name on its settings card: in a few words, why it cannot show anything. Empty while all is well.
    struct Status {
        std::wstring text;
        std::wstring detail;  // the tip: an error code, for whoever is asked about it
        bool operator==(const Status&) const = default;
    };
    virtual Status GetStatus() const { return {}; }
    // The cover that is to be seen in it, if it is a type that shows some and there is one.
    virtual std::shared_ptr<const std::vector<uint8_t>> GetCover() const { return nullptr; }
    std::function<void()> onChanged;  // for the widget to call when one of these answers is another
};

// What a widget looks like, small and still: on the tile that stands for it on the panel. It runs nothing and shows no
// sound of anybody's, so it is there also while the widgets are hidden. It fills whatever room it gets.
class Miniature : public ui::View {
public:
    // Complete ones, and what is behind it here, which is somebody else's to draw as well.
    virtual void Show(const json::Value& settings, Backing backing) = 0;
};

// How long it takes to fade away, in seconds.
inline constexpr float kFadeAway = 0.4f;

class WidgetType {
public:
    explicit WidgetType(WidgetInfo info) : info_(std::move(info)) {}
    virtual ~WidgetType() = default;
    WidgetType(const WidgetType&) = delete;
    WidgetType& operator=(const WidgetType&) = delete;

    const WidgetInfo& Info() const { return info_; }

    // The settings with everything in them: the default for what is missing or makes no sense. Of an empty object,
    // the settings of a new widget. Members that this SoundHUD does not know stay.
    virtual json::Value Complete(const json::Value& settings) const = 0;

    // The members of its settings that say what it shows, whose sound it is or which device, and when it goes away, rather
    // than how it looks. They are no part of its style (style.h), so whoever uses, copies or pastes a style neither sees them
    // nor has them changed. Each type has to say it, if only that there are none.
    virtual std::vector<std::wstring> NotStyle() const = 0;

    // In a few words, what tells a widget with these settings from others of its type; or nothing.
    virtual std::wstring Summary(const json::Value& settings) const = 0;
    virtual std::unique_ptr<Miniature> CreateMiniature() const = 0;

    virtual std::unique_ptr<Widget> Start(const json::Value& settings, Ground ground) = 0;

    // Looks that SoundHUD brings with it, three or four of them where there are styles or colours: the first thing on the
    // settings card, and beside the type in the list of those to add (presets.h). The first is that of a new widget. Each
    // says only what is different about it from that one, and they have to differ at a glance, as small as they are there.
    struct ReadyMade {
        const char* settings = "{}";  // as JSON
        WidgetLook look;              // when it hides is no part of it
    };
    virtual std::vector<ReadyMade> ReadyMades() const { return {}; }

    // The type's own controls on the settings card, which show these settings (setting_lines.h has the lines to use). The
    // card has a page for each of these columns that has something in it, and room for five lines on one, beside the tiles
    // of the styles. What every widget has comes after them. `changed` takes all settings with each change; `done` is false
    // while a slider is still being dragged, and only what is done is written down.
    struct CardParts {
        ui::Row& bar;            // the title bar: what it shows, as one compact choice
        ui::Column& style;       // the ways to draw it, and the shape of what is drawn
        ui::Column& color;
        ui::Column& background;  // what is behind it
        ui::Column& behavior;    // when it can be seen
    };
    using Changed = std::function<void(const json::Value& settings, bool done)>;
    virtual void AddControls(const CardParts& to, const json::Value& settings, Changed changed) = 0;

private:
    const WidgetInfo info_;
};

// The look as this type can have it.
inline WidgetLook LookOn(const WidgetType& type, WidgetLook look) {
    if (look.background == Backing::Cover && !type.Info().covers) look.background = Backing::Dark;
    return look;
}

// Every type there is, in the order they are offered in.
class WidgetTypes {
public:
    void Add(std::unique_ptr<WidgetType> type) { all_.push_back(std::move(type)); }
    const std::vector<std::unique_ptr<WidgetType>>& All() const { return all_; }
    WidgetType* Find(const std::wstring& id) const {
        for (const auto& t : all_)
            if (t->Info().id == id) return t.get();
        return nullptr;
    }

private:
    std::vector<std::unique_ptr<WidgetType>> all_;
};

}  // namespace soundhud::widgets
