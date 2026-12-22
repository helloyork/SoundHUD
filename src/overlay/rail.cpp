#include "overlay/rail.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "overlay/geometry.h"
#include "ui/canvas.h"
#include "ui/controls.h"
#include "ui/scene.h"

namespace soundhud::overlay {

namespace {

using namespace ui;

constexpr float kGlyph = 20, kName = 16, kGlyphToName = 6, kGlyphToNameLeast = 4;
constexpr float kHigh = 58;     // a button with all the room it wants; on a lower one the name is closer to the icon
constexpr float kDragFrom = 4;  // a hand that clicks moves this much without meaning it
constexpr wchar_t kAllGlyph = 0xE71D;

}  // namespace

class Rail::Button : public Pressable {
public:
    // Without a panel it is All.
    Button(Rail& rail, Panel* panel, bool moves)
        : panel(panel), rail_(rail), moves_(moves), glyph_(panel ? panel->Info().glyph : kAllGlyph),
          name_(Tr(panel ? panel->Info().railName.value_or(panel->Info().title) : Str::RailAll), TextStyle::Caption) {
        name_.SetAlign(TextAlign::Center);
        // The whole title where the rail does not show it.
        const std::wstring& title = Tr(panel ? panel->Info().title : Str::AllPanels);
        if (name_.Text() != title) SetTip(title);
    }

    void SetOpen(bool open) {
        if (open == open_) return;
        open_ = open;
        Invalidate();
        if (lifted) rail_.InvalidateHeld();
    }
    std::wstring Id() const { return panel ? panel->Info().id : kAll; }

    // As it is at rest, or as it is in the hand, which is drawn by the rail over the others.
    void Draw(Canvas& canvas, const Rect& r, bool inHand) {
        const theme::Surfaces& s = theme::Surface();
        if (inHand) canvas.Body(r, theme::kRadiusControl - 1, s.raised, theme::kPopupShadow);
        canvas.Fill(r, theme::kRadiusControl - 1, Surface(open_ ? s.rowHover : White(0), s.hover, s.press));
        Color ink = open_ ? theme::kText : Mix(theme::kTextDim, theme::kText, Light()), icons = open_ ? Readable(theme::Accent().bright, s.rowHover) : ink;
        if (Down() && !inHand) ink.a *= 0.7f, icons.a *= 0.7f;
        const float gap = std::clamp(kGlyphToName - (kHigh - r.h) / 4, kGlyphToNameLeast, kGlyphToName);
        const float icon = canvas.Snap(r.y + (r.h - kGlyph - gap - kName) / 2 + 2);
        canvas.Glyph(glyph_, {r.x, icon, r.w, kGlyph}, kGlyph, icons);
        canvas.Text(name_, {r.x, canvas.Snap(icon + kGlyph + gap)}, r.w, ink);
    }

    Panel* const panel;
    float top = 0;         // its place
    Transition way;        // from where it is seen to there
    Transition seen{1};    // it fades in
    float seenLast = 1;    // as it was last drawn
    bool lifted = false;   // the rail draws it

protected:
    void Paint(Canvas& canvas) override {
        if (lifted) return;
        const float seenNow = seen.At(Now());
        if (seenNow < 1) canvas.PushOpacity(seenNow);
        Draw(canvas, LocalBounds(), false);
        if (seenNow < 1) canvas.PopOpacity();
    }
    void OnPress(const PointerEvent& e) override {
        pressedAt_ = e.window.y;
        offset_ = e.at.y;
        carried_ = false;
        if (!panel) return Call(rail_.onAll, *this);  // as every list, which can be opened, dragged into and let go in
        Pressable::OnPress(e);
    }
    void OnDrag(const PointerEvent& e) override {
        if (moves_ && !carried_ && std::fabs(e.window.y - pressedAt_) > kDragFrom) {
            carried_ = true;
            Pressable::OnCancel();  // it is no click any more
            rail_.Take(*this);
        }
        if (!carried_) return Pressable::OnDrag(e);
        if (lifted) rail_.Carry(e.window.y - rail_.WindowBounds().y - offset_);
    }
    void OnRelease(const PointerEvent& e) override {
        if (!std::exchange(carried_, false)) return Pressable::OnRelease(e);
        rail_.Drop();
    }
    void OnCancel() override {
        Pressable::OnCancel();
        carried_ = false;
        rail_.BreakOff();
    }
    void OnReset() override {
        Pressable::OnReset();
        carried_ = false;
    }

private:
    Rail& rail_;
    const bool moves_;
    const wchar_t glyph_;
    TextBlock name_;
    bool open_ = false;
    float pressedAt_ = 0, offset_ = 0;  // where the pointer was, in the window and from the button's top
    bool carried_ = false;              // it was dragged since it was pressed
};

Rail::Rail(Panel* settings) : fixed_(settings ? 2 : 1) {
    buttons_.push_back(&Add<Button>(*this, nullptr, false));
    if (settings) {
        auto& gear = Add<Button>(*this, settings, false);
        gear.onClick = [this, settings] { Call(onClick, *settings); };
        buttons_.push_back(&gear);
    }
}

void Rail::Set(const std::vector<Panel*>& panels, const RailPlan& plan, const Rect& bounds, float seconds) {
    BreakOff();
    Released();
    const auto below = buttons_.end() - fixed_;
    std::vector<Button*> now, before(buttons_.begin(), below);
    const std::vector<Button*> last(below, buttons_.end());
    for (int i = 0; i < plan.panels; ++i) {
        Panel* panel = panels[static_cast<size_t>(i)];
        const auto old = std::find_if(before.begin(), before.end(), [panel](const Button* b) { return b && b->panel == panel; });
        if (old != before.end()) {
            now.push_back(std::exchange(*old, nullptr));
            continue;
        }
        auto& button = Add<Button>(*this, panel, true);
        button.onClick = [this, panel] { Call(onClick, *panel); };
        button.top = plan.Top(i);
        button.seen.Set(seconds > 0 ? 0.0f : 1.0f);
        button.seen.To(1, Now(), seconds);
        button.seenLast = button.seen.At(Now());
        now.push_back(&button);
    }
    for (Button* gone : before)
        if (gone) Remove(*gone);
    now.insert(now.end(), last.begin(), last.end());
    buttons_ = std::move(now);
    plan_ = plan;
    for (size_t i = 0; i < buttons_.size(); ++i) Put(*buttons_[i], plan_.Top(static_cast<int>(i)), seconds);

    Layer& layer = *GetLayer();
    start_ = layer.Bounds();
    end_ = SnapToPixel(bounds, Scale());
    way_.Set(0);
    if (seconds > 0 && !start_.Empty()) way_.To(1, Now(), seconds);
    else layer.SetBounds(end_);
    InvalidateLayout();
    Invalidate();
    if (seconds > 0) RequestFrame();
}

// What a button is at, and everything else that moves, is worked out anew in each layout.
void Rail::Put(Button& button, float top, float seconds) {
    const double now = Now();
    const float at = button.top + button.way.At(now);
    button.top = top;
    button.way.Set(at - top);
    button.way.To(0, now, seconds);
}

void Rail::OnLayout() {
    const double now = Now();
    for (Button* b : buttons_) b->Arrange({plan_.around, b->top + b->way.At(now), kRailWidth - 2 * plan_.around, plan_.button});
}

void Rail::OnFrame(double now) {
    if (way_.Moving(now)) {
        const float s = way_.At(now);
        const auto between = [s](float a, float b) { return a + (b - a) * s; };
        GetLayer()->SetBounds({end_.x, between(start_.y, end_.y), end_.w, between(start_.h, end_.h)});
    } else if (!end_.Empty()) {
        GetLayer()->SetBounds(end_);
    }
    if (held_ && !inHand_ && !top_.Moving(now)) Released();
    bool moving = way_.Moving(now) || (held_ && !inHand_);
    for (Button* b : buttons_) {
        moving = moving || b->way.Moving(now) || b->seen.Moving(now);
        if (b->seen.Target() != b->seenLast) b->Invalidate(), b->seenLast = b->seen.At(now);
    }
    InvalidateHeld();
    InvalidateLayout();
    if (moving) RequestFrame();
}

void Rail::Paint(Canvas& canvas) {
    Card::Paint(canvas);
    if (plan_.line <= 0) return;
    const float above = plan_.Top(plan_.panels) - plan_.LineTop(), inset = plan_.around + plan_.lineRoom;
    const float top = buttons_[static_cast<size_t>(plan_.panels)]->Bounds().y - above;
    canvas.Fill({inset, top, GetSize().w - 2 * inset, plan_.line}, 0, theme::Surface().divider);
}

void Rail::PaintOver(Canvas& canvas) {
    if (!held_) return;
    drawn_ = canvas.Snap(top_.At(Now()));
    held_->Draw(canvas, {plan_.around, drawn_, kRailWidth - 2 * plan_.around, plan_.button}, true);
}

void Rail::SetOpen(const Panel& panel, bool open) {
    for (Button* b : buttons_)
        if (b->panel == &panel) b->SetOpen(open);
}

void Rail::SetListOpen(bool open) {
    for (Button* b : buttons_)
        if (!b->panel) b->SetOpen(open);
}

// ---- a button in the hand

void Rail::Take(Button& button) {
    Released();
    const auto at = std::find(buttons_.begin(), buttons_.end(), &button);
    if (at == buttons_.end()) return;
    held_ = &button;
    held_->lifted = inHand_ = true;
    from_ = place_ = static_cast<int>(at - buttons_.begin());
    top_.Set(button.Bounds().y);
    InvalidateHeld();
}

// Where it is now and where it was drawn last, with its shadow.
void Rail::InvalidateHeld() {
    if (!held_) return;
    const float top = top_.At(Now()), from = std::min(top, drawn_), to = std::max(top, drawn_) + plan_.button;
    Invalidate(Rect{0, from, GetSize().w, to - from}.Outset(theme::kPopupShadow.Extent()));
}

void Rail::Carry(float top) {
    if (!inHand_) return;
    InvalidateHeld();
    // Not past the first one, and not below the line.
    top_.Set(std::clamp(top, plan_.Top(0), plan_.Top(plan_.panels - 1)));
    GoTo(PlaceInHand((top_.Target() - plan_.Top(0)) / (plan_.button + plan_.gap), place_, plan_.panels));
    InvalidateHeld();
}

void Rail::GoTo(int place) {
    if (place == place_) return;
    const auto at = buttons_.begin() + place_, to = buttons_.begin() + place;
    if (at < to) std::rotate(at, at + 1, to + 1);
    else std::rotate(to, at, at + 1);
    place_ = place;
    for (int i = 0; i < plan_.panels; ++i) {
        Button& b = *buttons_[static_cast<size_t>(i)];
        if (b.top != plan_.Top(i)) Put(b, plan_.Top(i), &b == held_ ? 0 : theme::Seconds(theme::kMove));
    }
    InvalidateLayout();
    RequestFrame();
}

void Rail::Drop() {
    if (!inHand_) return;
    inHand_ = false;
    top_.To(plan_.Top(place_), Now(), theme::Seconds(theme::kMove));
    RequestFrame();
    if (place_ != from_) Call(onMoved, from_, place_);
}

bool Rail::BreakOff() {
    if (!inHand_) return false;
    GoTo(from_);
    Drop();
    return true;
}

void Rail::Released() {
    if (!held_) return;
    InvalidateHeld();
    held_->lifted = inHand_ = false;
    held_ = nullptr;
}

void Rail::OnReset() {
    if (!held_) return;
    held_->lifted = inHand_ = false;
    held_ = nullptr;
}

std::vector<std::pair<std::wstring, Point>> Rail::Places() const {
    std::vector<std::pair<std::wstring, Point>> places;
    for (const Button* b : buttons_) places.emplace_back(b->Id(), Point{end_.x + kRailWidth / 2, end_.y + b->top + plan_.button / 2});
    return places;
}

}  // namespace soundhud::overlay
