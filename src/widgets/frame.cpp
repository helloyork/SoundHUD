#include "widgets/frame.h"

#include <algorithm>
#include <utility>

#include "ui/canvas.h"
#include "ui/scene.h"
#include "ui/theme.h"

namespace soundhud::widgets {

namespace {

using namespace ui;

constexpr float kPadding = 10;  // from its edge to the view
constexpr float kGoesOver = 0.6f;  // seconds, from the colours of one cover to those of the next
// The outline runs round the widget, so that it covers nothing of it.
constexpr float kOutline = 3;
constexpr float kHandle = 4;  // the radius of the dots at the corners of the one that is selected

}  // namespace

void WidgetBody::SetContent(std::unique_ptr<View> content) {
    RemoveAll();
    Insert(0, std::move(content));
}

void WidgetBody::SetBackground(Backing backing, float corners, const Inks& inks) {
    if (backing == backing_ && corners == corners_ && inks == inks_) return;
    backing_ = backing;
    corners_ = corners;
    inks_ = inks;
    InvalidateLayout();
    Invalidate();
    AskForTones();
}

void WidgetBody::SetCover(std::shared_ptr<const cover_tones::Cover> cover) {
    if (cover == cover_) return;
    cover_ = std::move(cover);
    asked_.reset();
    AskForTones();
}

void WidgetBody::SetCoverTones(const std::optional<Tones>& tones) {
    from_ = to_ = tones;
    over_.Set(1);
    Invalidate();
}

// Only for a background that has them: a cover has to be unpacked for that.
void WidgetBody::AskForTones() {
    if (backing_ != Backing::Cover || asked_) return;
    if (!cover_) return GoOverTo({});
    asked_ = std::make_shared<int>(0);
    std::optional<Tones> now;
    if (cover_tones::Get(cover_, &now, [this, asked = std::weak_ptr<int>(asked_)](const std::optional<Tones>& tones) {
            if (!asked.expired()) GoOverTo(tones);
        }))
        GoOverTo(now);
}

void WidgetBody::GoOverTo(const std::optional<Tones>& tones) {
    if (tones == to_) return;
    // A view that nobody has seen yet begins with them.
    if (!GetScene() || GetSize().w <= 0) return SetCoverTones(tones);
    const float at = over_.At(Now());
    from_ = at < 1 ? Mix(from_.value_or(DarkTones()), to_.value_or(DarkTones()), at) : to_;
    to_ = tones;
    over_.Set(0);
    Animate(over_, 1, kGoesOver, {0, 3, -2});
}

void WidgetBody::OnFrame(double now) {
    if (over_.Moving(now) && !pace_.Due(now)) return RequestFrame();
    Invalidate();
    if (over_.Moving(now)) RequestFrame();
}

void WidgetBody::SetOpacity(float opacity) {
    if (opacity == opacity_) return;
    opacity_ = opacity;
    Invalidate();
}

float WidgetBody::Radius() const {
    return std::min({backing_ != Backing::None ? corners_ : WidgetLook{}.corners, LocalBounds().w / 2, LocalBounds().h / 2});
}

void WidgetBody::OnLayout() {
    // Where it is very round, so far in that the corners of the view are still on the background: a circle leaves 0.29 of its
    // radius between it and the corner of its square.
    const Rect room = backing_ != Backing::None ? LocalBounds().Inset(std::max(std::min(kPadding, LocalBounds().h / 5), 0.3f * Radius())) : LocalBounds();
    for (auto& c : Children()) c->Arrange(room);
}

void WidgetBody::Paint(Canvas& canvas) {
    canvas.PushOpacity(opacity_);
    const Rect all = LocalBounds();
    const float radius = Radius();
    const auto card = [&](Color body, Color edge) {
        canvas.Fill(all, radius, body);
        canvas.Border(all, radius, edge);
    };
    switch (backing_) {
    case Backing::None: return;
    case Backing::Dark: return card(theme::kBody, theme::kEdge);
    case Backing::Light: return card(theme::kLight, Black(0.12f));
    case Backing::Clear: return card(Rgb(0x0A0B0E, 0.58f), White(0.17f));
    case Backing::Outline: {
        // White, and dark on both sides, so that it is seen on a white page too.
        const float pixel = canvas.Pixel(), line = std::round(1.6f * canvas.Scale()) * pixel, seam = std::max(1.0f, std::round(0.75f * canvas.Scale())) * pixel;
        const float in = seam + line / 2, round = std::max(0.0f, radius - in);
        const Rect path = all.Inset(in);
        if (path.w <= 0 || path.h <= 0) return;
        const D2D1_ROUNDED_RECT way{{path.x, path.y, path.Right(), path.Bottom()}, round, round};
        canvas.D2D()->DrawRoundedRectangle(way, canvas.Brush(Black(0.38f)), line + 2 * seam);
        canvas.D2D()->DrawRoundedRectangle(way, canvas.Brush(White(0.88f)), line);
        return;
    }
    case Backing::Tint: return PaintTones(canvas, TintOf(inks_.Own().ink), false);
    case Backing::Gradient: {
        const Shade own = inks_.Own();
        return PaintTones(canvas, GradientOf(own.ink, own.into), false);
    }
    case Backing::Cover: {
        const double now = Now();
        if (over_.Moving(now)) return PaintTones(canvas, Mix(from_.value_or(DarkTones()), to_.value_or(DarkTones()), over_.At(now)), true);
        if (to_) return PaintTones(canvas, *to_, false);
        return card(theme::kBody, theme::kEdge);
    }
    }
}

void WidgetBody::PaintTones(Canvas& canvas, const Tones& tones, bool moving) {
    const Rect all = canvas.Snap(LocalBounds());
    const float radius = Radius() * canvas.Scale();
    const bool again = painted_ != tones || radius != paintedRadius_;
    const bool there = sheet_.Prepare(canvas, all, again, [&](Pixels& out) { PaintBackdrop(tones, radius, canvas.Hairline() * canvas.Scale(), out); });
    if (!moving) sheet_.Rest();
    if (!there) return painted_.reset();
    painted_ = tones;
    paintedRadius_ = radius;
    sheet_.Draw(canvas, all);
}

void WidgetBody::PaintOver(Canvas& canvas) {
    canvas.PopOpacity();
}

void ShowSmall(const WidgetType& type, const WidgetLook& look, const json::Value& settings, WidgetBody* body) {
    if (body->Children().empty()) body->SetContent(type.CreateMiniature());
    // One without a background has the tile behind it.
    static_cast<Miniature&>(*body->Children().front()).Show(settings, look.background == Backing::None ? Backing::Dark : look.background);
    body->SetBackground(look.background, look.corners, LoadInks(settings));
    body->SetCoverTones(TonesOfSunset());
}

WidgetFrame::WidgetFrame() : body_(&Add<WidgetBody>()) {}

void WidgetFrame::SetSelected(bool selected) {
    if (selected == selected_) return;
    selected_ = selected;
    Invalidate();
}

void WidgetFrame::Retire() {
    onGrab = nullptr;
    onDrag = nullptr;
    onDrop = nullptr;
    retired_ = true;
    Reset();
}

void WidgetFrame::OnAttached() {
    GetLayer()->SetOutset(PaintOutset());
    GetLayer()->SetReach(kGripOutside);
}

View* WidgetFrame::HitTest(Point p) {
    // Nothing in a widget takes the pointer, whatever it is made of.
    return !retired_ && (SidesAt(GetSize(), p) || LocalBounds().Contains(p)) ? this : nullptr;
}

Cursor WidgetFrame::CursorAt(Point p) const {
    return CursorFor(held_ ? sides_ : SidesAt(GetSize(), p), Cursor::Move);
}

void WidgetFrame::OnPress(const PointerEvent& e) {
    held_ = true;
    sides_ = SidesAt(GetSize(), e.at);
    Call(onGrab, sides_, e.window);
}

void WidgetFrame::OnDrag(const PointerEvent& e) {
    if (held_) Call(onDrag, e.window);
}

void WidgetFrame::OnCancel() {
    if (std::exchange(held_, false)) Call(onDrop);
}

float WidgetFrame::PaintOutset() const {
    return kOutline + kHandle + 1;
}

void WidgetFrame::PaintOver(Canvas& canvas) {
    const Rect r = canvas.Snap(LocalBounds().Outset(kOutline));
    const float radius = body_->Radius() + kOutline;
    if (!selected_) return canvas.Border(r, radius, White(Hovered() ? 0.6f : 0.22f));
    const Color accent = theme::Accent().bright;
    canvas.Border(r, radius, accent);
    canvas.Border(r.Inset(canvas.Hairline()), radius - canvas.Hairline(), accent.Alpha(0.45f));
    for (const Point at : {r.Origin(), Point{r.Right(), r.y}, Point{r.x, r.Bottom()}, Point{r.Right(), r.Bottom()}}) {
        // On the curve of the corner, not on the point that it cuts off.
        const float in = radius * 0.29f;
        const Point on{at.x + (at.x == r.x ? in : -in), at.y + (at.y == r.y ? in : -in)};
        canvas.Circle(on, kHandle, accent);
        canvas.Circle(on, kHandle - 1.5f, White(1));
    }
}

}  // namespace soundhud::widgets
