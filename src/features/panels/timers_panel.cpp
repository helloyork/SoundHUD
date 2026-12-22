#include "features/panels/timers_panel.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "core/tr.h"
#include "ui/canvas.h"
#include "ui/controls.h"
#include "ui/layout.h"
#include "ui/ring.h"

namespace soundhud {

namespace {

using namespace ui;

constexpr wchar_t kLess = 0xE738, kMore = 0xE710;  // Remove, Add

constexpr float kRingLeast = 56, kRingMost = 132, kRingLine = 4;
constexpr float kNameHeight = 20, kTimeHeight = 36;
constexpr float kAfterRing = 10, kAfterTime = 8;
constexpr float kWidest = 168;  // of what is under the ring

// How much of the time is left, around what the timer is for.
class Dial : public View {
public:
    explicit Dial(wchar_t glyph) : glyph_(glyph) {}
    void Set(wchar_t glyph, float left, std::optional<LiveColor> ink) {
        if (glyph == glyph_ && left == left_ && ink == ink_) return;
        glyph_ = glyph;
        left_ = left;
        ink_ = ink;
        Invalidate();
    }

protected:
    void Paint(Canvas& canvas) override {
        const Rect r = LocalBounds();
        const float radius = r.h / 2 - kRingLine / 2;
        canvas.D2D()->DrawEllipse({{r.Center().x, r.Center().y}, radius, radius}, canvas.Brush(theme::Surface().track), kRingLine);
        if (ink_) PaintRing(canvas, r.Center(), radius, kRingLine, left_, ink_->Now());
        // The sizes the icons are drawn for.
        const float size = r.h >= 100 ? 40.0f : r.h >= 72 ? 32.0f : 24.0f;
        canvas.Glyph(glyph_, r, size, ink_ ? ink_->Now() : theme::kTextDim);
    }

private:
    wchar_t glyph_;
    float left_ = 0;
    std::optional<LiveColor> ink_;  // while it runs
};

// One of the two: what it is, for how long, and a button. While it runs, the time that is left, large.
class Half : public View {
public:
    Half(Timers& timers, TimerKind kind)
        : timers_(timers), kind_(kind), dial_(Add<Dial>(GlyphOf(kind))), name_(Add<Label>(NameOf(kind))), less_(Add<IconButton>(kLess)),
          time_(Add<Label>()), more_(Add<IconButton>(kMore)), button_(Add<Button>(Tr(Str::Start))) {
        name_.SetTextAlign(TextAlign::Center);
        time_.SetTextAlign(TextAlign::Center);
        less_.SetTip(Tr(Str::Shorter));
        more_.SetTip(Tr(Str::Longer));
        less_.onClick = [this] { Choose(-1); };
        more_.onClick = [this] { Choose(1); };
        button_.onClick = [this] { Call(onButton); };
    }
    std::function<void()> onButton;

    void Show() {
        const TimerState now = timers_.Now(kind_);
        const int minutes = timers_.Minutes(kind_);
        less_.SetVisible(!now.on);
        more_.SetVisible(!now.on);
        less_.SetEnabled(minutes > kTimerMinutes[0]);
        more_.SetEnabled(minutes < std::end(kTimerMinutes)[-1]);
        time_.SetStyle(now.on ? TextStyle::Value : TextStyle::Title);
        time_.SetText(!now.on ? Tr(Str::Minutes, minutes) : now.muted ? Tr(Str::MutedValue) : Words(Shown(now.left)));
        button_.SetText(Tr(!now.on ? Str::Start : now.muted ? Str::Unmute : Str::Cancel));
        // Silence has the colour of what is silenced, and a timer that only counts the one of what is on.
        const bool silent = now.muted || kind_ == TimerKind::Mute;
        dial_.Set(now.muted ? kMutedGlyph : GlyphOf(kind_), now.muted ? 1 : now.on ? static_cast<float>(now.left / now.length) : 0,
                  now.on ? std::optional(silent ? LiveColor(theme::kOff) : LiveColor(BrightAccent)) : std::nullopt);
    }

protected:
    Size OnMeasure(Size available) override { return {available.w, Under() + kRingLeast}; }
    void OnLayout() override {
        const Rect r = LocalBounds();
        const float ring = std::clamp(std::min(r.h - Under(), r.w - 16), 0.0f, kRingMost);
        const float width = std::min(r.w, kWidest), left = std::round((r.w - width) / 2);
        float y = std::floor(std::max(0.0f, (r.h - ring - Under()) / 2));
        dial_.Arrange({std::round((r.w - ring) / 2), y, ring, ring});
        y += ring + kAfterRing;
        name_.Arrange({0, y, r.w, kNameHeight});
        y += kNameHeight;
        const float side = theme::kControlHeight, in = (kTimeHeight - side) / 2;
        const float line = LineHeight(time_.Text().empty() || !less_.Visible() ? TextStyle::Value : TextStyle::Title);
        less_.Arrange({left, y + in, side, side});
        more_.Arrange({left + width - side, y + in, side, side});
        time_.Arrange({0, y + std::round((kTimeHeight - line) / 2), r.w, line});
        y += kTimeHeight + kAfterTime;
        button_.Arrange({left, y, width, theme::kControlHeight});
    }
    // Anywhere in it.
    bool TakesPointer() const override { return true; }
    bool OnWheel(const PointerEvent& e, float notches) override {
        if (e.sideways || timers_.Now(kind_).on) return false;
        turned_ += notches;
        const int whole = static_cast<int>(turned_);
        turned_ -= static_cast<float>(whole);
        if (whole) Choose(whole);
        return true;
    }

private:
    static constexpr float Under() { return kAfterRing + kNameHeight + kTimeHeight + kAfterTime + theme::kControlHeight; }
    void Choose(int steps) {
        const int at = static_cast<int>(std::ranges::find(kTimerMinutes, timers_.Minutes(kind_)) - std::begin(kTimerMinutes));
        timers_.SetMinutes(kind_, kTimerMinutes[std::clamp(at + steps, 0, static_cast<int>(std::size(kTimerMinutes)) - 1)]);
    }

    Timers& timers_;
    const TimerKind kind_;
    Dial& dial_;
    Label& name_;
    IconButton& less_;
    Label& time_;
    IconButton& more_;
    Button& button_;
    float turned_ = 0;
};

class Halves : public View {
protected:
    void OnLayout() override {
        const Rect r = LocalBounds().Inset({theme::kPadding, 4, theme::kPadding, theme::kPadding});
        const float each = std::floor((r.w - 2 * theme::kPadding) / 2);
        Children()[0]->Arrange({r.x, r.y, each, r.h});
        Children()[1]->Arrange({r.Right() - each, r.y, each, r.h});
    }
    void Paint(Canvas& canvas) override {
        const Rect r = LocalBounds().Inset({0, 4, 0, theme::kPadding});
        canvas.Fill({canvas.Snap(r.w / 2), r.y, canvas.Hairline(), r.h}, 0, theme::Surface().divider);
    }
};

class TimersPanel : public Panel {
public:
    TimersPanel(Services& services, std::shared_ptr<Timers> timers)
        : Panel(services, {.id = L"timers",
                           .title = Str::Timers,
                           .glyph = kTimersGlyph,
                           .intent = Intent::Control,
                           .size = {360, 268},
                           .least = {300, 226}}),
          timers_(std::move(timers)) {}

    std::unique_ptr<View> CreateView() override {
        auto view = std::make_unique<Halves>();
        for (const TimerKind kind : {TimerKind::Mute, TimerKind::Sleep}) {
            auto& half = view->Add<Half>(*timers_, kind);
            half.onButton = [this, kind] {
                const HWND front = services_.shell.Foreground();
                if (timers_->Now(kind).on) timers_->Stop(kind, front);
                else timers_->Start(kind, timers_->Minutes(kind), front);
            };
            halves_[static_cast<size_t>(kind)] = &half;
        }
        watch_ = timers_->Watch([this] { Refresh(); });
        return view;
    }
    void DestroyView() override {
        watch_.reset();
        halves_[0] = halves_[1] = nullptr;
    }
    void Refresh() override {
        for (Half* half : halves_)
            if (half) half->Show();
    }

private:
    const std::shared_ptr<Timers> timers_;
    std::shared_ptr<void> watch_;  // only while it is seen
    Half* halves_[2] = {};
};

}  // namespace

std::unique_ptr<Panel> MakeTimersPanel(Services& services, std::shared_ptr<Timers> timers) {
    return std::make_unique<TimersPanel>(services, std::move(timers));
}

}  // namespace soundhud
