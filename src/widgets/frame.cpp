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
// The outline runs round the widget, so that it covers nothing of it.
constexpr float kOutline = 3;
constexpr float kHandle = 4;  // the radius of the dots at the corners of the one that is selected

}  // namespace

void WidgetBody::SetContent(std::unique_ptr<View> content) {
    RemoveAll();
    Insert(0, std::move(content));
}

void WidgetBody::SetBackground(bool background, float corners) {
    if (background == background_ && corners == corners_) return;
    background_ = background;
    corners_ = corners;
    InvalidateLayout();
    Invalidate();
}

void WidgetBody::SetOpacity(float opacity) {
    if (opacity == opacity_) return;
    opacity_ = opacity;
    Invalidate();
}

float WidgetBody::Radius() const {
    return std::min({background_ ? corners_ : WidgetLook{}.corners, LocalBounds().w / 2, LocalBounds().h / 2});
}

void WidgetBody::OnLayout() {
    // Where it is very round, so far in that the corners of the view are still on the background: a circle leaves 0.29 of its
    // radius between it and the corner of its square.
    const Rect room = background_ ? LocalBounds().Inset(std::max(std::min(kPadding, LocalBounds().h / 5), 0.3f * Radius())) : LocalBounds();
    for (auto& c : Children()) c->Arrange(room);
}

void WidgetBody::Paint(Canvas& canvas) {
    canvas.PushOpacity(opacity_);
    if (!background_) return;
    canvas.Fill(LocalBounds(), Radius(), theme::kBody);
    canvas.Border(LocalBounds(), Radius(), theme::kEdge);
}

void WidgetBody::PaintOver(Canvas& canvas) {
    canvas.PopOpacity();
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
