#include "widgets/ink_lines.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <string>
#include <utility>

#include <d2d1_1.h>
#include <wrl/client.h>

#include "core/tr.h"
#include "ui/canvas.h"
#include "ui/theme.h"
#include "widgets/mixture.h"
#include "widgets/setting_lines.h"

namespace soundhud::widgets {

using namespace ui;

namespace {

constexpr wchar_t kBack = 0xE72B, kEdit = 0xE70F, kPlus = 0xE710, kMinus = 0xE738;  // Back, Edit, Add, Remove

// Those that are offered after the single ones.
constexpr std::pair<Spot, Spot> kGradients[] = {
    {Spot::Accent, Spot::Violet}, {Spot::Accent, Spot::Amber}, {Spot::Green, Spot::Amber}, {Spot::Blue, Spot::Violet}, {Spot::Accent, Spot::Blue}};
constexpr size_t kInARow = 6;

// The spots and the strips are as high as each other, so nothing below them moves.
constexpr float kEnds = 32, kStrip = 28, kBetween = 1, kHeight = kEnds + 2 * (kBetween + kStrip), kBetweenRows = 6;
constexpr float kAside = 5;  // what buttons have round their signs beyond the edge of the strips
constexpr float kTrackHeight = 12, kKnob = 20, kKnobRim = 2.5f;
constexpr float kFurther = -0.2f;  // round the hues, from the first colour of a gradient to a second one that goes well with it

// As they were chosen: what can be seen of a black one on the widget is the widget's business.
Shade ShadeOf(const Inks& inks) {
    const auto color = [](const InkColor& c) { return ColorOf(c).value_or(theme::Accent().bright); };
    return inks.into ? Shade(color(inks.ink), color(*inks.into), inks.across) : Shade(color(inks.ink));
}

std::vector<Color> StepsOf(const Shade& shade, int steps) {
    std::vector<Color> colors;
    for (int i = 0; i <= steps; ++i) colors.push_back(shade.At(static_cast<float>(i) / static_cast<float>(steps)));
    return colors;
}

void FillWith(Canvas& canvas, const Rect& r, float radius, const std::vector<Color>& colors, Point from, Point to) {
    std::vector<D2D1_GRADIENT_STOP> stops;
    for (size_t i = 0; i < colors.size(); ++i) {
        const Color& c = colors[i];
        stops.push_back({static_cast<float>(i) / static_cast<float>(colors.size() - 1), {c.r, c.g, c.b, c.a}});
    }
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
    ID2D1DeviceContext* const dc = canvas.D2D();
    if (FAILED(dc->CreateGradientStopCollection(stops.data(), static_cast<UINT32>(stops.size()), &collection)) ||
        FAILED(dc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({from.x, from.y}, {to.x, to.y}), collection.Get(), &brush)))
        return;
    dc->FillRoundedRectangle({{r.x, r.y, r.Right(), r.Bottom()}, radius, radius}, brush.Get());
}

Rect Round(Point middle, float radius) { return {middle.x - radius, middle.y - radius, 2 * radius, 2 * radius}; }

}  // namespace

// ---------------------------------------------------------------- a spot

void InkSpot::Show(std::optional<Inks> inks, wchar_t sign) {
    if (inks == inks_ && sign == sign_) return;
    inks_ = std::move(inks);
    sign_ = sign;
    Invalidate();
}

void InkSpot::SetChosen(bool chosen) {
    if (chosen == chosen_) return;
    chosen_ = chosen;
    Invalidate();
}

ui::Size InkSpot::OnMeasure(ui::Size) {
    const float side = size_ == Size::Large ? (kHeight - kBetweenRows) / 2 : kEnds;
    return {side, side};
}

void InkSpot::Paint(Canvas& canvas) {
    constexpr float kRingLine = 2, kRingGap = 2.5f;
    const Point middle = LocalBounds().Center();
    float radius = size_ == Size::Large ? 13.0f : 10.5f;
    if (!inks_) return PaintPlace(canvas, Round(middle, radius), Light(), Down(), Surface(White(0), theme::Surface().rowHover, theme::Surface().press), 12, kPlus, radius);
    if (const float ring = chosen_ ? 1.0f : 0.35f * Light(); ring > 0) {
        const float round = radius + kRingGap + kRingLine / 2;
        canvas.D2D()->DrawEllipse({{middle.x, middle.y}, round, round}, canvas.Brush(White(ring)), kRingLine);
    }
    if (Down()) radius -= 1;
    const Shade shade = ShadeOf(*inks_);
    const Rect all = Round(middle, radius);
    if (!shade.into) canvas.Circle(middle, radius, shade.ink);
    else if (shade.across) FillWith(canvas, all, radius, StepsOf(shade, 6), {all.x, 0}, {all.Right(), 0});
    else FillWith(canvas, all, radius, StepsOf(shade, 6), {0, all.Bottom()}, {0, all.y});
    // One that is nearly black has an edge, or nobody would find it here.
    const Color card = theme::Surface().solid;
    if (std::min(Contrast(shade.ink, card), Contrast(shade.At(1), card)) < 1.8f) canvas.Border(all, radius, White(0.3f));
    if (sign_) canvas.Glyph(sign_, all, 12, Contrast(shade.At(0.5f), White(1)) > 2.6f ? White(1) : Rgb(0x15161A));
}

// ---------------------------------------------------------------- a strip

void ColorStrip::SetColors(std::vector<Color> colors, const Color& chosen) {
    if (chosen == chosen_ && colors == colors_) return;
    colors_ = std::move(colors);
    chosen_ = chosen;
    Invalidate();
}

SliderTrack ColorStrip::Track() const { return {0, Bounds().w, kKnob}; }

ui::Size ColorStrip::OnMeasure(ui::Size) { return {160, kStrip}; }

void ColorStrip::Paint(Canvas& canvas) {
    if (colors_.size() < 2) return;
    const SliderTrack track = Track();
    const Rect all = canvas.Snap(Rect{0, (Bounds().h - kTrackHeight) / 2, Bounds().w, kTrackHeight});
    FillWith(canvas, all, all.h / 2, colors_, {track.CapCenter(0), 0}, {track.CapCenter(1), 0});
    canvas.Border(all, all.h / 2, White(0.16f + 0.14f * Light()));
    const Point middle = CapAt(Value());
    const float radius = kKnob / 2 + 0.5f * Light() + 0.5f * Hold();
    canvas.Circle(middle, radius + 1, Black(0.35f));  // apart from a strip that is white there
    canvas.Circle(middle, radius, White(1));
    canvas.Circle(middle, radius - kKnobRim, chosen_);
}

// ---------------------------------------------------------------- all of it

namespace {

// Between the two ends of a gradient: what it is like.
class Between : public View {
public:
    Between() {
        SetGrow(1);
        SetHeight(kTrackHeight);
    }
    void Show(const Inks& inks) {
        if (inks == inks_) return;
        inks_ = inks;
        Invalidate();
    }

protected:
    void Paint(Canvas& canvas) override {
        const Rect all = canvas.Snap(LocalBounds());
        // Going out while there is no second one.
        const Shade shade = ShadeOf(inks_);
        FillWith(canvas, all, all.h / 2, shade.into ? StepsOf(shade, 12) : std::vector{shade.ink, shade.ink.Alpha(0)}, {all.x, 0}, {all.Right(), 0});
    }

private:
    Inks inks_;
};

// Adds the second colour, and where there is one, takes one away. Both in the same place, so whoever did not mean it presses it
// again. Not the second click of a double one, which would undo what the first has done.
class PlusOrMinus : public Pressable {
public:
    PlusOrMinus() { SetSize(kStrip, kStrip); }
    void Show(bool minus) {
        if (minus == minus_) return;
        minus_ = minus;
        SetTip(Tr(minus ? Str::Remove : Str::Gradient));
        Invalidate();
    }

protected:
    void OnPress(const PointerEvent& e) override {
        if (e.clicks == 1) Pressable::OnPress(e);
    }
    void OnRelease(const PointerEvent& e) override {
        if (e.clicks == 1) Pressable::OnRelease(e);
    }
    void Paint(Canvas& canvas) override {
        constexpr float kRadius = 11;
        PaintPlace(canvas, Round(LocalBounds().Center(), kRadius), Light(), Down(), Surface(White(0), theme::Surface().rowHover, theme::Surface().press), 12, minus_ ? kMinus : kPlus, kRadius);
    }

private:
    bool minus_ = true;
};

class InkChoice : public View {
public:
    explicit InkChoice(std::shared_ptr<CardSettings> now) : now_(std::move(now)), spots_(&Add<Column>(kBetweenRows)), mixer_(&Add<Column>(kBetween)) {
        SetHeight(kHeight);
        AddSpots();
        AddMixer();
        mixer_->SetVisible(false);
        now_->Follow([this](const json::Value&) { ShowNow(); });
    }

protected:
    void OnLayout() override {
        for (View* part : {static_cast<View*>(spots_), static_cast<View*>(mixer_)})
            if (part->Visible()) part->Arrange(LocalBounds());
    }

private:
    void AddSpots() {
        std::vector<Inks> all;
        for (const Spot spot : kSpots) all.push_back({spot});
        for (const auto& [from, to] : kGradients) all.push_back({from, to});
        Row* row = nullptr;
        size_t there = 0;
        const auto add = [&]() -> InkSpot& {
            if (there++ % kInARow == 0) row = &spots_->Add<Row>();
            auto& spot = row->Add<InkSpot>(InkSpot::Size::Large);
            spot.SetGrow(1);
            return spot;
        };
        for (const Inks& inks : all) {
            auto& spot = add();
            spot.SetTip(inks.into ? Tr(Str::GradientFromTo, Tr(NameOf(inks.ink)), Tr(NameOf(*inks.into))) : Tr(NameOf(inks.ink)));
            spot.onClick = [this, inks] { Choose(inks); };
            offered_.emplace_back(inks, &spot);
        }
        own_ = &add();
        own_->SetTip(Tr(Str::CustomColor));
        own_->onClick = [this] { Mix(); };
    }

    void AddMixer() {
        auto& ends = mixer_->Add<Row>(4.0f);
        ends.SetHeight(kEnds);
        auto& back = ends.Add<IconButton>(kBack);
        back.SetSize(kStrip, kStrip);
        back.SetMargin({-kAside, 0, 0, 0});
        back.SetQuiet(true);
        back.SetTip(Tr(Str::Back));
        back.onClick = [this] { Turn(false); };
        ends_[0] = &ends.Add<InkSpot>(InkSpot::Size::Small);
        between_ = &ends.Add<Between>();
        ends_[1] = &ends.Add<InkSpot>(InkSpot::Size::Small);
        ends_[0]->onClick = [this] { Take(0); };
        ends_[1]->onClick = [this] { Take(1); };
        second_ = &ends.Add<PlusOrMinus>();
        second_->SetMargin({0, 0, -kAside, 0});
        second_->onClick = [this] { Now().into ? RemoveTaken() : AddSecond(); };

        const auto strip = [this](Str name, void (InkChoice::*change)(float)) {
            auto& s = mixer_->Add<ColorStrip>();
            s.SetTip(Tr(name));
            // Taking hold of the knob and letting it go changes nothing: an accent stays the accent.
            s.onChange = [this, &s, change](float value) {
                if (std::fabs(value - std::exchange(before_[&s == shades_], value)) < 1e-4f && !changed_) return;
                (this->*change)(value);
                changed_ = true;
                Put(false);
            };
            s.onCommit = [this](float) {
                if (std::exchange(changed_, false)) Put(true);
            };
            return &s;
        };
        hues_ = strip(Str::Hue, &InkChoice::SetHue);
        shades_ = strip(Str::Lightness, &InkChoice::SetShade);
    }

    Inks Now() const {
        Inks inks = LoadInks(now_->All());
        // Where nobody is asked which way it goes, it goes along something that lies.
        if (now_->All()[L"direction"].IsNull()) inks.across = true;
        return inks;
    }

    void Choose(const Inks& inks) { now_->Set({{L"colour", IdOf(inks.ink)}, {L"gradient", inks.into ? IdOf(*inks.into) : L"none"}}); }

    // Opens the mixer: with the last colours that were mixed here, and before there are any, with those the widget has.
    void Mix() {
        if (mine_ && !own_->Chosen()) Choose(*mine_);
        const Inks now = Now();
        const Color accent = theme::Accent().bright;
        const float hue = MixtureOf(accent, 0).hue;
        for (size_t i = 0; i < 2; ++i) mixtures_[i] = MixtureOf(ColorOf(i && now.into ? *now.into : now.ink).value_or(accent), hue);
        taken_ = 0;
        Turn(true);
    }
    void Turn(bool mixes) {
        spots_->SetVisible(!mixes);
        mixer_->SetVisible(mixes);
        InvalidateLayout();
        ShowNow();
    }

    void Take(size_t end) {
        taken_ = end;
        ShowNow();
    }
    void AddSecond() {
        const float hue = mixtures_[0].hue + kFurther;
        mixtures_[1] = WithHue(mixtures_[0], hue - std::floor(hue));
        taken_ = 1;
        Put(true);
    }
    void RemoveTaken() {
        Inks inks = Now();
        if (!inks.into) return;
        if (taken_ == 0) {
            inks.ink = *inks.into;
            mixtures_[0] = mixtures_[1];
        }
        inks.into.reset();
        taken_ = 0;
        Choose(inks);
    }
    void SetHue(float hue) { mixtures_[taken_] = WithHue(mixtures_[taken_], hue); }
    void SetShade(float shade) { mixtures_[taken_].shade = shade; }
    void Put(bool done) { now_->Set(taken_ ? L"gradient" : L"colour", IdOf(InkColor::Own(ColorOf(mixtures_[taken_]))), done); }

    void ShowNow() {
        const Inks now = Now();
        Inks plain = now;
        if (plain.into == plain.ink) plain.into.reset();
        bool offered = false;
        for (auto& [inks, spot] : offered_) {
            inks.across = now.across;
            const bool same = plain.ink == inks.ink && plain.into == inks.into;
            offered |= same;
            spot->Show(inks);
            spot->SetChosen(same);
        }
        if (!offered) mine_ = plain;
        if (mine_) mine_->across = now.across;
        own_->Show(mine_, kEdit);
        own_->SetChosen(!offered);

        ends_[0]->Show(Inks{now.ink});
        ends_[1]->SetVisible(now.into.has_value());
        if (now.into) ends_[1]->Show(Inks{*now.into});
        ends_[0]->SetTip(Tr(now.into ? Str::StartColor : Str::Color));
        ends_[1]->SetTip(Tr(Str::EndColor));
        for (size_t i = 0; i < 2; ++i) ends_[i]->SetChosen(i == taken_ && now.into);
        between_->Show(now);
        second_->Show(now.into.has_value());
        if (!mixer_->Visible()) return;
        const Mixture& mixture = mixtures_[taken_];
        before_ = {mixture.hue, mixture.shade};
        hues_->SetValue(mixture.hue);
        hues_->SetColors(Hues(), HueOf(mixture.hue));
        shades_->SetValue(mixture.shade);
        shades_->SetColors(Shades(mixture), ColorOf(mixture));
    }

    static const std::vector<Color>& Hues() {
        static const std::vector<Color> all = [] {
            std::vector<Color> colors;
            for (int i = 0; i <= 48; ++i) colors.push_back(HueOf(static_cast<float>(i) / 48));
            return colors;
        }();
        return all;
    }
    static std::vector<Color> Shades(Mixture mixture) {
        std::vector<Color> colors;
        for (int i = 0; i <= 24; ++i) {
            mixture.shade = static_cast<float>(i) / 24;
            colors.push_back(ColorOf(mixture));
        }
        return colors;
    }

    const std::shared_ptr<CardSettings> now_;
    Column *const spots_, *const mixer_;
    std::vector<std::pair<Inks, InkSpot*>> offered_;
    InkSpot* own_ = nullptr;
    std::optional<Inks> mine_;  // the last that are not among those offered, for as long as the card is there

    std::array<InkSpot*, 2> ends_{};
    Between* between_ = nullptr;
    PlusOrMinus* second_ = nullptr;
    ColorStrip *hues_ = nullptr, *shades_ = nullptr;
    // What the strips say. A colour alone does not say all of it: white has no hue, and is to have one again when it gets darker.
    std::array<Mixture, 2> mixtures_;
    size_t taken_ = 0;  // which of the two ends is being mixed
    std::array<float, 2> before_{};  // where the knobs are
    bool changed_ = false;           // by the drag that is going on
};

}  // namespace

void AddInkLines(Column& to, const std::shared_ptr<CardSettings>& now) {
    to.Add<InkChoice>(now);
    if (now->All()[L"direction"].IsNull()) return;
    auto& ways = AddLine(to, Tr(Str::Direction)).Add<Segmented>(std::vector<Choice>{{Tr(Str::Vertical)}, {Tr(Str::Horizontal)}});
    ways.SetGrow(1);
    ways.onSelect = [now](int way) { now->Set(L"direction", way ? L"horizontal" : L"vertical"); };
    now->Follow([&ways](const json::Value& all) {
        const Inks inks = LoadInks(all);
        ways.SetSelected(inks.across ? 1 : 0);
        ways.SetEnabled(inks.into && inks.into != inks.ink);  // a single colour has no direction, and keeps it for the next gradient
    });
}

}  // namespace soundhud::widgets
