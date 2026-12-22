#include "ui/controls.h"

#include <algorithm>
#include <cmath>
#include <numeric>

#include <d2d1_1.h>
#include <wrl/client.h>

#include "ui/canvas.h"
#include "ui/scene.h"
#include "ui/scroll.h"

namespace soundhud::ui {

namespace {

// Glyphs: Segoe Fluent Icons code points, all of them in Segoe MDL2 Assets too.
constexpr wchar_t kChevronDown = 0xE70D;
constexpr wchar_t kCheckMark = 0xE73E;

constexpr float kTextPadding = 14;  // from a button's edge to its text
constexpr float kMainIcon = 20;
constexpr float kSegmentRim = 12;  // the least there is beside the words of a segment, both sides together
constexpr float kCompactHeight = 26, kCompactLeft = 9, kCompactRight = 24;

// Sliders.
constexpr float kSliderHeight = 28, kSliderWidth = 120;
constexpr float kTrackHeight = 8;
constexpr float kCapWidth = 6, kCapHeight = 18;
constexpr float kCapGap = 3;  // clear space between the cap and the track on either side

// Faders.
constexpr float kFaderWidth = 40, kFaderLeast = 48;
constexpr float kFaderTrack = 22, kFaderRadius = 7;
constexpr float kFaderBar = 28, kFaderBarHeight = 5;
constexpr float kFaderCapHeight = kFaderBarHeight + 2;  // with the dark line round it, for which there is room at both ends
constexpr float kFaderGrab = 9;  // a thin bar is hard to hit: so far from its middle a press still means it
// The cap covers the track, so its colours are solid.
constexpr Color kFaderCap = Rgb(0xF0F1F3), kFaderCapMuted = Rgb(0x9A9CA2), kFaderCapLine = Black(0.55f);

// Meters, in seconds: how long it takes to cover two thirds of the way.
constexpr double kRise = 0.015, kFall = 0.16;
constexpr float kStill = 0.003f;

constexpr float kMenuItemHeight = 34;
constexpr float kMenuPadding = 5;
constexpr float kMenuMaxHeight = 8 * kMenuItemHeight + 2 * kMenuPadding;

// What is dark on a light accent: the knob of a switch.
constexpr Color kKnobOnAccent = Rgb(0x15161A);

// A surface with a little light on it, whether it is solid or lets through what is behind it.
Color Lit(Color surface, float light) {
    const float a = light + surface.a * (1 - light);
    if (a <= 0) return surface;
    const auto part = [&](float v) { return (light + v * surface.a * (1 - light)) / a; };
    return {part(surface.r), part(surface.g), part(surface.b), a};
}
// On the way from one surface to another. A colour that is hardly there hardly counts: from a trace of white to a solid dark
// grey it does not go through a bright one.
Color Between(Color from, Color to, float t) {
    const float a = from.a + (to.a - from.a) * t;
    if (a <= 0) return to.Alpha(0);
    const auto part = [&](float x, float y) { return (x * from.a * (1 - t) + y * to.a * t) / a; };
    return {part(from.r, to.r), part(from.g, to.g), part(from.b, to.b), a};
}

// The part of a track below its cap, where nothing is lit: a dim shade of the accent. And of one that is muted: grey. Both lie on
// what the slider lies on, in place of the track; where something shines through that, there is more of them.
bool SeenThrough() { return theme::Surface().body.a < 1; }
Color DimAccent() { return theme::Accent().bright.Alpha(SeenThrough() ? 0.5f : 0.42f); }
Color MutedPart() { return White(SeenThrough() ? 0.25f : 0.21f); }

}  // namespace

Color Readable(Color ink, Color on, float contrast) {
    const Color body = theme::Surface().body;
    if (body.a >= 1) return ink;
    constexpr Color kWhitePage = Rgb(0xB2B2B2);  // as the veil of the overlay leaves it
    const auto over = [](Color under, Color top) { return Mix(under, top.Alpha(1), top.a).Alpha(1); };
    const Color ground = over(over(kWhitePage, body), on);
    Color c = ink.Alpha(1);
    for (float by = 0.02f; by < 1 && Contrast(c, ground) < contrast; by += 0.02f) c = Lighten(ink.Alpha(1), by);
    return c.Alpha(ink.a);
}

Color BrightAccent() { return theme::Accent().bright; }

Color InkOnChosen() { return Readable(theme::Accent().bright, theme::Surface().chosen); }

// ---- Label and Icon

Label::Label(std::wstring text, TextStyle style) : text_(std::move(text), style) {}

void Label::SetText(std::wstring text) {
    if (!text_.SetText(std::move(text))) return;
    if (tips_) SetTip(L"");
    Invalidate();
    InvalidateLayout();
}

void Label::SetStyle(TextStyle style) {
    if (!text_.SetStyle(style)) return;
    Invalidate();
    InvalidateLayout();
}

void Label::SetColor(LiveColor color) {
    if (color_ == color) return;
    color_ = color;
    Invalidate();
}

bool Label::Trimmed() const {
    TextBlock all(Text(), text_.Style());
    all.SetWrap(wrap_);
    if (maxLines_) all.SetMaxLines(1000);  // with a limit, breaks in the text are not breaks
    const Size size = all.Measure(wrap_ ? Bounds().w : kUnbounded);
    return wrap_ ? size.h > Bounds().h + 0.5f : size.w > Bounds().w + 0.5f;
}

void Label::OnHoverChanged() {
    if (tips_ && Hovered()) SetTip(Trimmed() ? Text() : L"");
}

void Label::SetWrap(bool wrap, int maxLines) {
    wrap_ = wrap;
    maxLines_ = maxLines;
    const bool lines = text_.SetMaxLines(maxLines);
    if (text_.SetWrap(wrap) || lines) InvalidateLayout();
}

void Label::SetTextAlign(TextAlign align) {
    if (text_.SetAlign(align)) Invalidate();
}

Size Label::OnMeasure(Size available) {
    text_.SetMaxLines(maxLines_);
    return text_.Measure(available.w);
}

void Label::Paint(Canvas& canvas) {
    if (maxLines_) text_.SetMaxLines(std::clamp(static_cast<int>((Bounds().h + 0.5f) / LineHeight(text_.Style())), 1, maxLines_));
    canvas.Text(text_, {0, 0}, Bounds().w,
                color_ ? color_->Now() : text_.Style() == TextStyle::Caption ? theme::kTextDim : theme::kText);
}

Icon::Icon(wchar_t glyph, float size, LiveColor color) : glyph_(glyph), size_(size), color_(color) {}

void Icon::SetGlyph(wchar_t glyph) {
    if (glyph == glyph_) return;
    glyph_ = glyph;
    Invalidate();
}

void Icon::SetIconText(std::wstring text) {
    if (text == text_) return;
    text_ = std::move(text);
    Invalidate();
}

void Icon::SetColor(LiveColor color) {
    if (color == color_) return;
    color_ = color;
    Invalidate();
}

void Icon::Paint(Canvas& canvas) {
    if (!text_.empty()) canvas.IconText(text_, LocalBounds(), size_, color_.Now());
    else canvas.Glyph(glyph_, LocalBounds(), size_, color_.Now());
}

// ---- Pressable

void Pressable::OnHoverChanged() {
    Animate(light_, Hovered() ? 1.0f : 0.0f, Hovered() ? 0 : theme::kFade);
}

void Pressable::OnPress(const PointerEvent&) {
    down_ = true;
    Invalidate();
}

void Pressable::OnDrag(const PointerEvent& e) {
    const bool down = LocalBounds().Contains(e.at);
    if (down == down_) return;
    down_ = down;
    Invalidate();
}

void Pressable::OnRelease(const PointerEvent& e) {
    down_ = false;
    Invalidate();
    if (!LocalBounds().Contains(e.at)) return;
    OnClick();
    Call(onClick);
}

void Pressable::OnCancel() {
    down_ = false;
    Invalidate();
}

void Pressable::OnReset() {
    down_ = false;
    light_.Set(0);
}

void Pressable::OnFrame(double now) {
    Invalidate();
    if (light_.Moving(now)) RequestFrame();
}

Color Pressable::Surface(Color rest, Color hover, Color press) const {
    return down_ ? press : Between(rest, hover, Light());
}

// ---- IconButton

IconButton::IconButton(wchar_t glyph, float glyphSize) : glyph_(glyph), glyphSize_(glyphSize) {}

void IconButton::SetGlyph(wchar_t glyph) {
    if (glyph == glyph_) return;
    glyph_ = glyph;
    Invalidate();
}

void IconButton::SetIconText(std::wstring text) {
    if (text == text_) return;
    text_ = std::move(text);
    Invalidate();
}

void IconButton::SetTint(std::optional<LiveColor> tint) {
    if (tint == tint_) return;
    tint_ = tint;
    Invalidate();
}

void IconButton::SetQuiet(bool quiet) {
    if (quiet == quiet_) return;
    quiet_ = quiet;
    Invalidate();
}

void IconButton::SetInk(std::optional<LiveColor> ink) {
    if (ink == ink_) return;
    ink_ = ink;
    Invalidate();
}

void IconButton::SetFilled(bool filled) {
    if (filled == filled_) return;
    filled_ = filled;
    Invalidate();
}

void IconButton::SetChosen(bool chosen) {
    if (chosen == chosen_) return;
    chosen_ = chosen;
    Invalidate();
}

void IconButton::SetRound(bool round) {
    if (round == round_) return;
    round_ = round;
    Invalidate();
}

void IconButton::Paint(Canvas& canvas) {
    const Rect r = LocalBounds();
    const float radius = round_ ? std::min(r.w, r.h) / 2 : theme::kRadiusControl;
    if (filled_) {
        const theme::AccentColors& accent = theme::Accent();
        canvas.Fill(r, radius, Enabled() ? Surface(accent.fill, Lighten(accent.fill, 0.05f), Mix(accent.fill, Black(1), 0.18f))
                                         : White(0.16f));
        Color ink = Enabled() ? accent.onFill : theme::kText;
        if (Down()) ink.a *= 0.72f;
        // Alone in a circle, a glyph that is off the middle of its square looks like a mistake.
        PaintIcon(canvas, r, ink, round_);
        return;
    }
    const theme::Surfaces& s = theme::Surface();
    if (chosen_) {
        canvas.Fill(r, radius, Surface(s.chosen, s.chosenHover, s.chosenPress));
        canvas.Border(r, radius, s.chosenEdge);
        const Color ink = InkOnChosen();
        PaintIcon(canvas, r, Down() ? ink.Alpha(0.7f) : ink, false);
        return;
    }
    const Color own = tint_ ? tint_->Now() : ink_ ? ink_->Now() : Color{};
    const Color fill = tint_  ? Surface(own.Alpha(0.15f), own.Alpha(0.24f), own.Alpha(0.11f))
                       : ink_ ? Surface(own.Alpha(0), own.Alpha(0.16f), own.Alpha(0.10f))
                              : Surface(White(0), s.hover, s.press);
    canvas.Fill(r, radius, fill);
    // At rest one with a colour of its own is a little dimmer, and has to be read all the same.
    const Color ink = ink_ ? Readable(own, White(0), 3.8f) : Color{};
    const Color icon = tint_  ? Readable(own, own.Alpha(0.15f))
                       : ink_ ? Mix(ink.Alpha(0.8f * ink.a), ink, Light())
                              : Mix(quiet_ ? theme::kTextFaint : White(0.78f), White(1), Light());
    PaintIcon(canvas, r, Down() ? icon.Alpha(icon.a * 0.7f) : icon, false);
}

void IconButton::PaintIcon(Canvas& canvas, const Rect& r, Color c, bool inTheMiddle) {
    if (!text_.empty()) canvas.IconText(text_, r, glyphSize_, c);
    else if (inTheMiddle) canvas.GlyphInTheMiddle(glyph_, r, glyphSize_, c);
    else canvas.Glyph(glyph_, r, glyphSize_, c);
}

// ---- Button

Button::Button(std::wstring text, Kind kind, wchar_t glyph)
    : text_(std::move(text), kind == Kind::Main ? TextStyle::Title : TextStyle::Body), kind_(kind), glyph_(glyph) {}

void Button::SetText(std::wstring text) {
    if (!text_.SetText(std::move(text))) return;
    Invalidate();
    InvalidateLayout();
}

Size Button::OnMeasure(Size available) {
    const bool main = kind_ == Kind::Main;
    const float extra = 2 * kTextPadding + (glyph_ ? (main ? kMainIcon : theme::kIcon) + theme::kGap : 0);
    return {text_.Measure(available.w - extra).w + extra, main ? theme::kMainHeight : theme::kControlHeight};
}

void Button::Paint(Canvas& canvas) {
    const Rect r = LocalBounds();
    // One that cannot be used is grey: a faded accent would still say that this is the thing to press.
    const bool main = kind_ == Kind::Main, lit = main && Enabled();
    const theme::AccentColors& accent = theme::Accent();
    const theme::Surfaces& s = theme::Surface();
    canvas.Fill(r, theme::kRadiusControl,
                lit ? Surface(accent.fill, Lighten(accent.fill, 0.05f), Mix(accent.fill, Black(1), 0.18f))
                    : Surface(s.control, s.controlHover, s.controlPress));
    Color ink = lit ? accent.onFill : theme::kText;
    if (Down()) ink.a *= 0.72f;
    const float icon = main ? kMainIcon : theme::kIcon, iconRoom = glyph_ ? icon + theme::kGap : 0;
    const float width = std::min(text_.Measure(kUnbounded).w, std::max(0.0f, r.w - 2 * kTextPadding - iconRoom));
    const float x = canvas.Snap((r.w - width - iconRoom) / 2);
    canvas.Glyph(glyph_, {x, 0, icon, r.h}, icon, ink);
    canvas.Text(text_, {x + iconRoom, (r.h - LineHeight(text_.Style())) / 2}, width, ink);
}

// ---- Tile

void Tile::SetMark(Mark mark) {
    if (mark == mark_) return;
    mark_ = mark;
    Invalidate();
    OnLook();
}

void Tile::SetFaint(bool faint) {
    if (faint == faint_) return;
    faint_ = faint;
    Invalidate();
    OnLook();
}

Color Tile::Ink() const { return faint_ && mark_ != Mark::Chosen ? theme::kTextFaint : theme::kText; }

Color Tile::InkDim() const { return faint_ && mark_ != Mark::Chosen ? theme::kTextFaint : theme::kTextDim; }

LiveColor Tile::InkIcon() const { return mark_ == Mark::Chosen ? LiveColor(InkOnChosen) : LiveColor(Ink()); }

void Tile::Paint(Canvas& canvas) {
    const Rect r = LocalBounds();
    const theme::Surfaces& s = theme::Surface();
    if (mark_ == Mark::Chosen) {
        canvas.Fill(r, theme::kRadiusControl, Surface(s.chosen, s.chosenHover, s.chosenPress));
        canvas.Border(r, theme::kRadiusControl, s.chosenEdge);
        return;
    }
    canvas.Fill(r, theme::kRadiusControl, Surface(faint_ ? s.control.Alpha(0.45f * s.control.a) : s.control, s.controlHover, s.controlPress));
    if (mark_ != Mark::Selected) return canvas.Border(r, theme::kRadiusControl, s.controlEdge);
    constexpr float kLine = 2;
    if (ID2D1SolidColorBrush* brush = canvas.Brush(theme::Accent().bright)) {
        const Rect path = r.Inset(kLine / 2);
        const float radius = theme::kRadiusControl - kLine / 2;
        canvas.D2D()->DrawRoundedRectangle({{path.x, path.y, path.Right(), path.Bottom()}, radius, radius}, brush, kLine);
    }
}

void PaintPlace(Canvas& canvas, const Rect& r, float light, bool down, Color fill, float size, wchar_t sign, float radius) {
    canvas.Fill(r, radius, fill);
    const float line = canvas.Hairline(), dashes[] = {4 / line, 4 / line};
    const Rect path = r.Inset(line / 2);
    radius -= line / 2;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> dashed;
    canvas.D2D()->GetFactory(&factory);
    auto style = D2D1::StrokeStyleProperties();
    style.dashStyle = D2D1_DASH_STYLE_CUSTOM;
    factory->CreateStrokeStyle(style, dashes, 2, &dashed);
    if (ID2D1SolidColorBrush* brush = canvas.Brush(Mix(White(0.28f), White(0.5f), light)))
        canvas.D2D()->DrawRoundedRectangle({{path.x, path.y, path.Right(), path.Bottom()}, radius, radius}, brush, line, dashed.Get());
    const Color ink = Mix(theme::kTextDim, theme::kText, light);
    canvas.Glyph(sign, r, size, down ? ink.Alpha(ink.a * 0.7f) : ink);
}

// ---- Toggle

Size Toggle::OnMeasure(Size) {
    return {40, 22};
}

void Toggle::Move(bool on) {
    on_ = on;
    Animate(knob_, on ? 1.0f : 0.0f, seen_ ? theme::kMove : 0);
}

void Toggle::SetOn(bool on) {
    if (on != on_) Move(on);
}

void Toggle::OnClick() {
    Move(!on_);
    Call(onChange, on_);
}

void Toggle::OnFrame(double now) {
    Pressable::OnFrame(now);
    if (knob_.Moving(now)) RequestFrame();
}

void Toggle::Paint(Canvas& canvas) {
    seen_ = true;
    const Rect r = LocalBounds();
    const float at = knob_.At(Now());
    // On, it is bright with a dark knob, whatever the accent: a dark one with a white knob is hard to tell from a switch that is
    // off. A yellow is bright as it is, and only pale in its lighter shade.
    const theme::AccentColors& accent = theme::Accent();
    const Color on = accent.onFill == White(1) ? accent.bright : accent.fill;
    canvas.Fill(r, r.h / 2, Between(Lit(theme::Surface().track, 0.06f * Light()), Lighten(on, 0.05f * Light()), at));
    if (at < 1) canvas.Border(r, r.h / 2, White(0.20f * (1 - at)));
    // The knob stretches towards the middle while it is pressed, and while it travels.
    const float size = r.h - 8 + 1.5f * Light(), stretch = Down() ? 4.0f : 0.0f;
    const float inset = (r.h - size) / 2, travel = r.w - 2 * inset - size - stretch;
    canvas.Fill({inset + at * travel, inset, size + stretch, size}, size / 2, Between(White(0.85f), kKnobOnAccent, at));
}

// ---- Slider

float StepByPercent(float value, float notches, float* remainder) {
    if (*remainder * notches < 0) *remainder = 0;  // turned round: nothing of the other way is left over
    *remainder += notches;
    const float whole = std::trunc(*remainder + (*remainder > 0 ? 1e-4f : -1e-4f));
    if (whole == 0) return value;
    *remainder -= whole;
    return std::clamp((std::round(value * 100) + whole) / 100, 0.0f, 1.0f);
}

Slider::Slider(float value) : value_(std::clamp(value, 0.0f, 1.0f)) {}

void Slider::SetValue(float value) {
    value = std::clamp(value, 0.0f, 1.0f);
    if (dragging_ || value == value_ || std::isnan(value)) return;
    value_ = value;
    Invalidate();
}

void Slider::SetMuted(bool muted) {
    if (muted == muted_) return;
    muted_ = muted;
    Invalidate();
}

Size Slider::OnMeasure(Size) {
    return {kSliderWidth, kSliderHeight};
}

Rect Slider::TrackRect() const {
    return {0, SnapToPixel((Bounds().h - kTrackHeight) / 2, Scale()), Bounds().w, kTrackHeight};
}

SliderTrack Slider::Track() const {
    return {0, Bounds().w, kCapWidth, kCapWidth / 2 + kCapGap};
}

Point Slider::CapAt(float value) const {
    return {Track().CapCenter(value), Bounds().h / 2};
}

void Slider::Follow(float value) {
    if (value == value_) return;
    value_ = value;
    Invalidate();
    Call(onChange, value_);
}

void Slider::OnHoverChanged() {
    MoveCap(light_, Hovered() ? 1.0f : 0.0f, Hovered() ? 0 : theme::kFade);
    if (!Hovered()) wheelRemainder_ = 0;
}

void Slider::MoveCap(Transition& value, float to, float seconds) {
    Animate(value, to, seconds);
    capMoving_ = true;
}

void Slider::OnPress(const PointerEvent& e) {
    const float off = Along(e.at) - Track().CapCenter(value_);
    // The cap is thin: a few DIPs beside it still mean the cap.
    grab_ = std::fabs(off) <= Track().grab ? off : 0;
    dragging_ = true;
    MoveCap(hold_, 1, 0.06f);
    Follow(Track().ValueAt(Along(e.at) - grab_));
}

void Slider::OnDrag(const PointerEvent& e) {
    Follow(Track().ValueAt(Along(e.at) - grab_));
}

void Slider::OnRelease(const PointerEvent&) {
    OnCancel();
}

void Slider::OnCancel() {
    if (!dragging_) return;
    dragging_ = false;
    MoveCap(hold_, 0, theme::kFade);
    Call(onCommit, value_);
}

void Slider::OnReset() {
    dragging_ = false;
    wheelRemainder_ = 0;
    light_.Set(0);
    hold_.Set(0);
}

void Slider::Turn(float notches) {
    const float value = StepByPercent(value_, notches, &wheelRemainder_);
    if (value == value_) return;
    Follow(value);
    Call(onCommit, value);
}

bool Slider::OnWheel(const PointerEvent& e, float notches) {
    if (e.sideways) return false;
    Turn(notches);
    return true;  // at the end of its range too: the list behind must not start to move instead
}

void Slider::OnFrame(double now) {
    if (!capMoving_) return;
    Invalidate();  // also once after it has arrived
    capMoving_ = light_.Moving(now) || hold_.Moving(now);
    if (capMoving_) RequestFrame();
}

float Slider::FillEnd() const {
    return SnapToPixel(Track().CapCenter(value_) - kCapWidth / 2, Scale()) - kCapGap;
}

void Slider::PaintFill(Canvas& canvas, const Rect& r) {
    canvas.Fill(r, r.h / 2, theme::Accent().bright);
}

void Slider::Paint(Canvas& canvas) {
    const float light = Light(), hold = Hold();
    const Rect track = TrackRect();
    const float center = canvas.Snap(Track().CapCenter(value_) - kCapWidth / 2) + kCapWidth / 2;

    const float restStart = center + kCapWidth / 2 + kCapGap;
    canvas.Fill({restStart, track.y, track.Right() - restStart, track.h}, track.h / 2,
                Lit(theme::Surface().track, 0.05f * light));
    if (const Rect fill{0, track.y, FillEnd(), track.h}; !fill.Empty()) {
        if (muted_) canvas.Fill(fill, fill.h / 2, MutedPart());
        else PaintFill(canvas, fill);
    }

    // Held, the cap gets slimmer and taller: the finger has it.
    const float w = kCapWidth - 2 * hold, h = kCapHeight + 2 * light + 2 * hold;
    canvas.Fill({center - w / 2, (Bounds().h - h) / 2, w, h}, w / 2, Mix(White(0.88f), White(1), light));
}

// ---- LevelSlider

float MeterLength(float peak) {
    return std::sqrt(std::clamp(peak, 0.0f, 1.0f));
}

void LevelSlider::SetLevel(float peak) {
    const float target = Muted() || std::isnan(peak) ? 0 : MeterLength(peak);
    if (target == target_) return;
    target_ = target;
    if (std::fabs(target_ - level_) <= kStill && target_ > 0) return;
    if (!levelMoving_) last_ = Now();
    levelMoving_ = true;
    RequestFrame();
}

void LevelSlider::SetMuted(bool muted) {
    if (muted) target_ = level_ = 0;
    Slider::SetMuted(muted);
}

void LevelSlider::OnFrame(double now) {
    if (levelMoving_) {
        const double tau = target_ > level_ ? kRise : kFall;
        const float was = level_;
        level_ = target_ + (level_ - target_) * static_cast<float>(std::exp((last_ - now) / tau));
        last_ = now;
        if (std::fabs(target_ - level_) <= kStill) {
            level_ = target_;
            levelMoving_ = false;
        } else {
            RequestFrame();
        }
        if (const Rect moved = LevelRect(was, level_); !moved.Empty()) Invalidate(moved);  // the rest stays as it is
    }
    Slider::OnFrame(now);
}

void LevelSlider::OnReset() {
    Slider::OnReset();
    target_ = level_ = 0;
    levelMoving_ = false;
}

// It ends in a half circle, and is never shorter than a whole one.
Rect LevelSlider::LevelRect(float from, float to) const {
    const Rect track = TrackRect();
    const float room = std::max(0.0f, FillEnd()), low = std::min(from, to) * room, high = std::max(from, to) * room;
    const float left = std::max(0.0f, low - track.h / 2 - 1), right = std::min(track.w, std::max(high, track.h) + 1);
    return {track.x + left, track.y, right - left, track.h};
}

void LevelSlider::PaintFill(Canvas& canvas, const Rect& r) {
    canvas.Fill(r, r.h / 2, DimAccent());
    const float lit = r.w * level_;
    if (lit > 0.5f)
        canvas.Fill({r.x, r.y, std::max(lit, std::min(r.w, r.h)), r.h}, r.h / 2, theme::Accent().bright);
}

// ---- Fader

void Fader::SetMetered(bool metered) {
    if (metered == metered_) return;
    metered_ = metered;
    Invalidate();
}

Size Fader::OnMeasure(Size) {
    return {kFaderWidth, kFaderLeast};
}

SliderTrack Fader::Track() const {
    return {0, Bounds().h, kFaderCapHeight, kFaderGrab};
}

Point Fader::CapAt(float value) const {
    return {Bounds().w / 2, Bounds().h - Track().CapCenter(value)};
}

Rect Fader::TrackRect() const {
    return {SnapToPixel((Bounds().w - kFaderTrack) / 2, Scale()), 0, kFaderTrack, Bounds().h};
}

// From where the cap's middle is down to the end of the track, and on a whole pixel, so that what is drawn below it and above
// it meet.
float Fader::LevelTop(float level) const {
    const float bottom = Bounds().h, middle = SnapToPixel(CapAt(Value()).y, Scale());
    return SnapToPixel(bottom - (bottom - middle) * level, Scale());
}

Rect Fader::LevelRect(float from, float to) const {
    const Rect track = TrackRect();
    const float top = LevelTop(std::max(from, to));
    return {track.x, top, track.w, LevelTop(std::min(from, to)) - top};
}

void Fader::Paint(Canvas& canvas) {
    const float light = Light();
    const Rect track = TrackRect();
    // One shape in three colours, each drawn where nothing else is, so that nothing shines through at the round ends.
    const auto part = [&](float from, float to, Color c) {
        if (to <= from) return;
        canvas.PushClip({track.x, from, track.w, to - from});
        canvas.Fill(track, kFaderRadius, c);
        canvas.PopClip();
    };
    const float middle = LevelTop(1), level = Muted() ? track.h : metered_ ? LevelTop(Level()) : middle;
    part(0, middle, Lit(theme::Surface().track, 0.05f * light));
    part(middle, level, Muted() ? MutedPart() : DimAccent());
    part(level, track.h, theme::Accent().bright);

    // Held, it is a little wider: the finger has it.
    const float w = kFaderBar + 2 * Hold(), h = canvas.Snap(kFaderBarHeight), line = canvas.Hairline();
    const Rect bar{(Bounds().w - w) / 2, canvas.Snap(CapAt(Value()).y - h / 2), w, h};
    canvas.Fill(bar.Outset(line), h / 2 + line, kFaderCapLine);
    canvas.Fill(bar, h / 2, Mix(Muted() ? kFaderCapMuted : kFaderCap, White(1), light));
}

// ---- Segmented

Segmented::Segmented(std::vector<Choice> choices, int selected) : selected_(selected), pill_(static_cast<float>(selected)) {
    SetChoices(std::move(choices));
}

void Segmented::SetChoices(std::vector<Choice> choices) {
    if (choices == choices_) return;
    choices_ = std::move(choices);
    texts_.clear();
    needs_.clear();
    for (const Choice& c : choices_) {
        const float icon = c.glyph ? theme::kIcon + (c.text.empty() ? 0 : 6) : 0;
        needs_.push_back(std::ceil(texts_.emplace_back(c.text, TextStyle::Body).Measure(kUnbounded).w) + icon);
    }
    hot_ = -1;
    Invalidate();
    InvalidateLayout();
}

void Segmented::SetSelected(int selected) {
    if (selected == selected_) return;
    selected_ = selected;
    Animate(pill_, static_cast<float>(selected), seen_ ? theme::kMove : 0);
}

Size Segmented::OnMeasure(Size) {
    const float widest = needs_.empty() ? 0 : *std::ranges::max_element(needs_);
    return {(widest + 2 * kTextPadding) * choices_.size() + 4, theme::kControlHeight};
}

std::vector<Rect> Segmented::Segments() const {
    if (needs_.empty()) return {};
    const Rect inner = LocalBounds().Inset(2);
    const float each = inner.w / needs_.size(), all = std::accumulate(needs_.begin(), needs_.end(), 0.0f);
    const bool alike = *std::ranges::max_element(needs_) + kSegmentRim <= each;
    const float round = (inner.w - all) / needs_.size();
    std::vector<Rect> segments;
    float x = inner.x;
    for (const float need : needs_) {
        const float w = alike ? each : std::max(0.0f, need + round);
        segments.push_back({x, inner.y, w, inner.h});
        x += w;
    }
    return segments;
}

int Segmented::At(Point p) const {
    const std::vector<Rect> all = Segments();
    for (int i = 0; i < static_cast<int>(all.size()); ++i)
        if (p.x < all[i].Right() || i + 1 == static_cast<int>(all.size())) return i;
    return -1;
}

void Segmented::OnHoverChanged() {
    if (!Hovered()) hot_ = -1;
    Invalidate();
}

void Segmented::OnMove(const PointerEvent& e) {
    const int hot = At(e.at);
    if (hot == hot_) return;
    hot_ = hot;
    Invalidate();
}

void Segmented::OnPress(const PointerEvent& e) {
    const int at = At(e.at);
    if (at < 0 || at == selected_) return;
    SetSelected(at);
    Call(onSelect, at);
}

void Segmented::OnFrame(double now) {
    Invalidate();
    if (pill_.Moving(now)) RequestFrame();
}

void Segmented::Paint(Canvas& canvas) {
    seen_ = true;
    const Rect r = LocalBounds();
    const theme::Surfaces& s = theme::Surface();
    canvas.Fill(r, theme::kRadiusControl, s.control);
    const std::vector<Rect> all = Segments();
    if (selected_ >= 0 && selected_ < static_cast<int>(all.size())) {
        // On its way from one to another it goes over from the place and width of the one to those of the other.
        const float at = std::clamp(pill_.At(Now()), 0.0f, static_cast<float>(all.size() - 1)), part = at - std::floor(at);
        const Rect &from = all[static_cast<size_t>(at)], &to = all[static_cast<size_t>(std::ceil(at))];
        const Rect pill{from.x + (to.x - from.x) * part, from.y, from.w + (to.w - from.w) * part, from.h};
        canvas.Fill(canvas.Snap(pill), theme::kRadiusControl - 2, White(0.11f));  // over the one below
    }
    for (int i = 0; i < static_cast<int>(choices_.size()); ++i) {
        const Rect& place = all[i];
        const Color ink = i == selected_ ? theme::kText : i == hot_ ? White(0.85f) : theme::kTextDim;
        const wchar_t glyph = choices_[i].glyph;
        const float iconRoom = glyph ? theme::kIcon + (choices_[i].text.empty() ? 0 : 6) : 0;
        const float w = std::min(texts_[i].Measure(kUnbounded).w, std::max(0.0f, place.w - kSegmentRim - iconRoom));
        const float x = canvas.Snap(place.x + (place.w - w - iconRoom) / 2);
        canvas.Glyph(glyph, {x, 0, theme::kIcon, r.h}, theme::kIcon, ink);
        canvas.Text(texts_[i], {x + iconRoom, (r.h - LineHeight(TextStyle::Body)) / 2}, w, ink);
    }
}

// ---- DropDown

namespace {

class MenuItem : public View {
public:
    MenuItem(const Choice& choice, bool selected, std::function<void()> choose)
        : text_(choice.text, TextStyle::Body), note_(choice.note, TextStyle::Body), glyph_(choice.glyph), selected_(selected),
          choose_(std::move(choose)) {}

protected:
    Size OnMeasure(Size available) override {
        const float extra = kLeft + (glyph_ ? theme::kIcon + 10 : 0) + NoteRoom() + kRight;
        return {text_.Measure(available.w - extra).w + extra, kMenuItemHeight};
    }
    bool TakesPointer() const override { return true; }
    void OnHoverChanged() override { Invalidate(); }
    void OnPress(const PointerEvent&) override { Invalidate(); }
    void OnRelease(const PointerEvent& e) override {
        if (LocalBounds().Contains(e.at)) Call(choose_);
    }
    void OnDrop(const PointerEvent&) override { Call(choose_); }
    void Paint(Canvas& canvas) override {
        const Rect r = LocalBounds();
        if (Hovered()) canvas.Fill(r, theme::kRadiusControl - 2, Pressed() ? theme::Surface().press : theme::Surface().hover);
        const Color ink = selected_ ? theme::Accent().bright : theme::kText;
        float x = kLeft;
        if (glyph_) {
            canvas.Glyph(glyph_, {x, 0, theme::kIcon, r.h}, theme::kIcon, selected_ ? ink : White(0.8f));
            x += theme::kIcon + 10;
        }
        const float y = (r.h - LineHeight(TextStyle::Body)) / 2, note = NoteRoom(), room = r.w - x - note - kRight;
        canvas.Text(text_, {x, y}, room, ink);
        if (note > 0)
            canvas.Text(note_, {canvas.Snap(x + std::min(room, text_.Measure(kUnbounded).w) + kNoteGap), y}, note - kNoteGap, theme::kTextFaint);
        if (selected_) canvas.Glyph(kCheckMark, {r.w - kRight, 0, kRight, r.h}, 12, ink);
    }

private:
    static constexpr float kLeft = 10, kRight = 34, kNoteGap = 10;
    float NoteRoom() { return note_.Text().empty() ? 0 : std::ceil(note_.Measure(kUnbounded).w) + kNoteGap; }

    TextBlock text_, note_;
    wchar_t glyph_;
    bool selected_;
    std::function<void()> choose_;
};

// Opens the list of these at the view that was pressed for it. `choose` gets the index, once the list has closed.
void OpenList(View& at, const std::vector<Choice>& choices, int selected, const std::function<void(int)>& choose, std::function<void()> closed,
              const std::function<std::unique_ptr<View>(int)>& beside = {}) {
    Scene& scene = *at.GetScene();
    auto card = std::make_unique<Card>(&theme::Surfaces::raised, theme::kRadiusControl + 3, theme::kPopupShadow);
    card->SetPadding(kMenuPadding);
    card->SetMinWidth(at.Bounds().w);
    auto& list = card->Add<ScrollView>();
    list.SetGrow(1);
    View* current = nullptr;
    std::vector<View*> first;  // of the lines with something beside the choice
    float widest = 0;
    for (int i = 0; i < static_cast<int>(choices.size()); ++i) {
        auto item = std::make_unique<MenuItem>(choices[i], i == selected, [&scene, choose, i] {
            scene.ClosePopup();
            Call(choose, i);
        });
        if (i == selected) current = item.get();
        widest = std::max(widest, item->Measure({kUnbounded, kMenuItemHeight}).w);
        std::unique_ptr<View> more = beside ? beside(i) : nullptr;
        Column& lines = list.Content();
        if (!more) {
            lines.Insert(lines.Children().size(), std::move(item));
            continue;
        }
        item->SetAlign(Align::Start);
        first.push_back(item.get());
        auto& line = lines.Add<Row>(theme::kGap);
        line.Insert(0, std::move(item));
        line.Insert(1, std::move(more));
    }
    for (View* item : first) item->SetWidth(widest);  // so that what is beside them is in line
    // One with more on its lines is there to be looked through, so it is as high as it has to be, if the window is.
    if (first.empty()) card->SetMaxHeight(kMenuMaxHeight);
    // Give the pointer up, so that a button still held can be dragged into the list.
    scene.ReleasePointer(at);
    scene.OpenPopup(std::move(card), at.WindowBounds(), theme::kPopupShadow, std::move(closed));
    scene.Layout();
    if (current) list.ScrollIntoView(*current);
}

}  // namespace

DropDown::DropDown(std::vector<Choice> choices, int selected) : choices_(std::move(choices)), selected_(selected) {
    ShowSelected();
}

DropDown::~DropDown() = default;

void DropDown::ShowSelected() {
    const bool any = selected_ >= 0 && selected_ < static_cast<int>(choices_.size());
    if (!text_.SetText(any ? choices_[selected_].text : placeholder_)) return;
    Invalidate();
    InvalidateLayout();
}

void DropDown::SetChoices(std::vector<Choice> choices) {
    if (choices == choices_) return;
    choices_ = std::move(choices);
    CloseList();
    ShowSelected();
    Invalidate();
    InvalidateLayout();
}

void DropDown::SetSelected(int selected) {
    if (selected == selected_) return;
    selected_ = selected;
    Invalidate();  // the glyph can differ where the text is the same
    ShowSelected();
}

void DropDown::SetPlaceholder(std::wstring text) {
    placeholder_ = std::move(text);
    ShowSelected();
}

void DropDown::SetCompact(bool compact) {
    if (compact == compact_) return;
    compact_ = compact;
    Invalidate();
    InvalidateLayout();
}

Size DropDown::OnMeasure(Size available) {
    if (compact_) {
        const bool glyph = selected_ >= 0 && selected_ < static_cast<int>(choices_.size()) && choices_[selected_].glyph;
        const float extra = kCompactLeft + (glyph ? theme::kIcon + 6 : 0) + kCompactRight;
        return {std::min(available.w, text_.Measure(kUnbounded).w + extra), kCompactHeight};
    }
    // As wide as its widest entry, so that choosing another does not move what is next to it.
    float widest = 0;
    for (const Choice& c : choices_) {
        TextBlock t(c.text, TextStyle::Body);
        widest = std::max(widest, t.Measure(kUnbounded).w + (c.glyph ? theme::kIcon + theme::kGap : 0));
    }
    return {std::min(available.w, std::max(widest, text_.Measure(kUnbounded).w) + 12 + 34), theme::kControlHeight};
}

void DropDown::OnPress(const PointerEvent&) {
    const auto ask = onOpening;
    if (!ask || ask()) Open();
}

void DropDown::Open() {
    if (!GetScene() || choices_.empty() || open_) return;
    open_ = true;
    Invalidate();
    OpenList(*this, choices_, selected_, [this](int i) { Choose(i); }, [this] {
        open_ = false;
        Invalidate();
    });
}

void DropDown::Choose(int index) {
    if (index == selected_) return;
    SetSelected(index);
    Call(onSelect, index);
}

void DropDown::OnReset() {
    Pressable::OnReset();
    CloseList();
}

void DropDown::CloseList() {
    if (!open_) return;
    if (Scene* scene = GetScene()) scene->ClosePopup();
    open_ = false;
}

void DropDown::Paint(Canvas& canvas) {
    const Rect r = LocalBounds();
    const theme::Surfaces& s = theme::Surface();
    canvas.Fill(r, compact_ ? theme::kRadiusControl - 2 : theme::kRadiusControl,
                open_ ? s.controlPress : Surface(s.control, s.controlHover, s.controlPress));
    const bool any = selected_ >= 0 && selected_ < static_cast<int>(choices_.size());
    const float right = compact_ ? kCompactRight : 34;
    float x = compact_ ? kCompactLeft : 12;
    if (any && choices_[selected_].glyph) {
        canvas.Glyph(choices_[selected_].glyph, {x, 0, theme::kIcon, r.h}, theme::kIcon, White(0.8f));
        x += theme::kIcon + (compact_ ? 6 : theme::kGap);
    }
    const Color ink = !any ? theme::kTextDim : compact_ ? Mix(White(0.78f), White(1), Light()) : theme::kText;
    canvas.Text(text_, {x, (r.h - LineHeight(TextStyle::Body)) / 2}, r.w - x - right, ink);
    const float chevron = compact_ ? 8.0f : 10.0f;
    canvas.Glyph(kChevronDown, {r.w - right + (compact_ ? 2 : 4), 0, right - 4, r.h}, chevron, White(open_ ? 0.9f : 0.6f));
}

// ---- MenuButton

void MenuButton::OnPress(const PointerEvent&) {
    const auto ask = menu;
    if (!GetScene() || !ask || open_) return;
    const Menu offer = ask();
    if (offer.choices.empty()) return;
    open_ = true;
    Invalidate();
    OpenList(*this, offer.choices, offer.selected, offer.onSelect, [this] {
        open_ = false;
        Invalidate();
    }, offer.beside);
}

void MenuButton::OnReset() {
    IconButton::OnReset();
    if (!std::exchange(open_, false)) return;
    if (Scene* scene = GetScene()) scene->ClosePopup();
}

void MenuButton::Paint(Canvas& canvas) {
    // The pointer has gone to the list, and this is what the list belongs to.
    if (open_) canvas.Fill(LocalBounds(), theme::kRadiusControl, theme::Surface().hover);
    IconButton::Paint(canvas);
}

}  // namespace soundhud::ui
