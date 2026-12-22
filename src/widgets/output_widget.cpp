#include "widgets/output_widget.h"

#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>

#include "core/tr.h"
#include "ui/canvas.h"
#include "ui/scene.h"
#include "ui/theme.h"
#include "widgets/card_settings.h"
#include "widgets/ink_lines.h"
#include "widgets/inks.h"
#include "widgets/outlines.h"
#include "widgets/setting_lines.h"

namespace soundhud::widgets {

using namespace ui;

// ---------------------------------------------------------------- where things go

OutputPlan PlanOutput(Size room, bool ring) {
    constexpr float kLeastType = 11, kMostType = 48, kLine = 1.35f;
    constexpr float kWide = 1.8f;  // from here on the name is beside the sign: the width, in heights
    OutputPlan plan;
    if (room.w <= 0 || room.h <= 0) return plan;
    if (room.w >= room.h * kWide) {
        const float type = std::clamp(std::min(room.h * 0.36f, room.w * 0.085f), kLeastType, kMostType);
        const float gap = room.h * 0.2f, x = room.h + gap, w = room.w - x, line = type * kLine;
        if (w >= type * 3.5f && line <= room.h) {
            plan = {.sign = {0, 0, room.h, room.h}, .name = {x, (room.h - line) / 2, w, line}, .type = type};
            const float bar = std::clamp(type * 0.24f, 3.0f, 12.0f), below = plan.name.Bottom(), free = room.h - below - bar;
            // The name stays in the middle, whether there is a bar or not: it must not jump when that comes and goes.
            if (!ring && free >= 0) plan.bar = {x, below + free / 2, w, bar};
            return plan;
        }
    } else {
        const float type = std::clamp(std::min(room.w * 0.1f, room.h * 0.13f), kLeastType, kMostType);
        const float bar = std::clamp(type * 0.24f, 3.0f, 12.0f), over = type * 0.5f, under = type * 0.35f;
        const float below = over + type * kLine + (ring ? 0 : under + bar), side = std::floor(std::min(room.w, room.h - below));
        if (side >= 32 && room.w >= type * 5) {
            float y = std::floor((room.h - side - below) / 2);
            plan = {.sign = {std::floor((room.w - side) / 2), y, side, side}, .type = type, .above = true};
            y += side + over;
            plan.name = {0, y, room.w, type * kLine};
            const float length = std::min(room.w, std::max(side, room.w * 0.6f));
            if (!ring) plan.bar = {std::floor((room.w - length) / 2), plan.name.Bottom() + under, length, bar};
            return plan;
        }
    }
    const float bar = std::clamp(room.h * 0.08f, 3.0f, 12.0f), gap = bar;
    const float side = std::floor(std::min(room.w, ring ? room.h : room.h - bar - gap)), x = std::floor((room.w - side) / 2);
    plan.sign = {x, std::floor((room.h - (ring ? side : side + gap + bar)) / 2), side, side};
    if (!ring) plan.bar = {x, plan.sign.Bottom() + gap, side, bar};
    return plan;
}

WatchOutput DefaultOutput(std::function<audio::VolumeEndpoint()> find) {
    return [find = std::move(find)](std::function<void(const OutputNow&)> changed) -> std::shared_ptr<void> {
        auto volume = std::make_shared<audio::MasterVolume>(find);
        volume->Watch([v = volume.get(), changed = std::move(changed)] {
            OutputNow now;
            // Some outputs are always as loud as they are.
            if (v->Ok()) now = {v->DeviceId(), v->ShortDeviceName(), v->Form(), v->Adjustable() ? v->Percent() : -1, v->Muted()};
            changed(now);
        });
        return volume;
    };
}

namespace {

constexpr wchar_t kMuteGlyph = 0xE74F;  // Mute, as everywhere
constexpr double kVolumeStays = 2;      // seconds
constexpr float kRingWidth = 0.085f;    // in parts of the sign
constexpr float kNothingOpacity = 0.5f;

// ---------------------------------------------------------------- what is seen

struct Volume {
    float level = 0;       // from 0 to 1
    bool muted = false;
    float opacity = 0;     // 0: not there at the moment
    Inks inks;
    bool operator==(const Volume&) const = default;
    Shade Now(Ground ground) const { return muted ? Shade(PaletteOf(ground).off) : inks.Now(ground); }
};

// What is on the disc of the sign has that behind it.
constexpr Ground OnDisc(Ground ground) { return NeedsEdge(ground) ? Ground::Dark : ground; }

// The volume as the scale of a knob, which is open at the bottom: from the left of there round to the right.
void PaintScale(Canvas& canvas, Point middle, float radius, float width, float from, float to, Color color) {
    constexpr float kTurn = std::numbers::pi_v<float> * 1.5f, kStart = std::numbers::pi_v<float> * 0.75f;
    const auto at = [&](float part) {
        const float a = kStart + part * kTurn;
        return D2D1::Point2F(middle.x + radius * std::cos(a), middle.y + radius * std::sin(a));
    };
    using Microsoft::WRL::ComPtr;
    ComPtr<ID2D1Factory> factory;
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    ComPtr<ID2D1StrokeStyle> round;
    canvas.D2D()->GetFactory(&factory);
    if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
    sink->BeginFigure(at(from), D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc({at(to), {radius, radius}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, (to - from) * kTurn > std::numbers::pi_v<float> ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL});
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (FAILED(sink->Close())) return;
    factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND), nullptr, 0, &round);
    canvas.D2D()->DrawGeometry(path.Get(), canvas.Brush(color), width, round.Get());
}
void PaintRingOf(Canvas& canvas, Point middle, float radius, float width, const Volume& volume, Ground ground) {
    canvas.PushOpacity(volume.opacity);
    PaintScale(canvas, middle, radius, width, 0, 1, ground == Ground::Light ? PaletteOf(ground).track : White(0.2f));
    const Shade shade = volume.Now(ground);
    if (volume.level > 0) {
        if (!shade.into) {
            PaintScale(canvas, middle, radius, width, 0, volume.level, shade.ink);
        } else {
            // From the end to the beginning, each piece with the round end of the one after it under its own.
            constexpr int kPieces = 60;
            const int pieces = std::max(1, static_cast<int>(std::ceil(volume.level * kPieces)));
            for (int i = pieces; i-- > 0;) {
                const float from = static_cast<float>(i) / kPieces, to = std::min(volume.level, static_cast<float>(i + 1) / kPieces);
                PaintScale(canvas, middle, radius, width, from, to, shade.At((from + to) / 2));
            }
        }
    }
    canvas.PopOpacity();
}

// The sign of the device on a disc: a dark one where nobody knows what there is behind it.
void PaintSign(Canvas& canvas, const Rect& r, wchar_t glyph, const Volume* ring, bool muted, float halo, Ground ground) {
    const Point middle = r.Center();
    const Palette& palette = PaletteOf(ground);
    const float radius = r.w / 2;
    if (halo > 0) HaloOf(halo, [&](float wider, Color dark) { canvas.Circle(middle, radius + wider / 2, dark); });
    canvas.Circle(middle, radius, palette.disc);
    canvas.GlyphInTheMiddle(muted ? kMuteGlyph : glyph, r, r.w * (ring ? 0.42f : 0.5f), muted ? palette.off : palette.words);
    const float width = r.w * kRingWidth;
    if (ring && ring->opacity > 0) PaintRingOf(canvas, middle, radius - width * 1.1f, width, *ring, OnDisc(ground));
}

class SignView : public View {
public:
    void Show(wchar_t glyph, Volume volume, bool ring, Ground ground) {
        if (!ring) volume = {.muted = volume.muted};  // the rest is not seen here
        if (glyph == glyph_ && volume == volume_ && ring == ring_ && ground == ground_) return;
        Invalidate();  // with the halo that it had
        glyph_ = glyph;
        volume_ = volume;
        ring_ = ring;
        ground_ = ground;
        Invalidate();
    }

protected:
    float PaintOutset() const override { return Halo(); }
    void Paint(Canvas& canvas) override { PaintSign(canvas, LocalBounds(), glyph_, ring_ ? &volume_ : nullptr, volume_.muted, Halo(), ground_); }

private:
    float Halo() const { return NeedsEdge(ground_) ? std::clamp(GetSize().w * 0.06f, 2.0f, 6.0f) : 0; }
    wchar_t glyph_ = 0;
    Volume volume_;
    bool ring_ = false;
    Ground ground_ = Ground::Dark;
};

class VolumeView : public View {
public:
    void Show(const Volume& volume, Ground ground) {
        if (volume == volume_ && ground == ground_) return;
        Invalidate();
        volume_ = volume;
        ground_ = ground;
        Invalidate();
    }

protected:
    float PaintOutset() const override { return NeedsEdge(ground_) ? kBarHalo : 0; }
    void Paint(Canvas& canvas) override {
        if (volume_.opacity <= 0) return;
        canvas.PushOpacity(volume_.opacity);
        PaintBar(canvas, LocalBounds(), volume_.level, volume_.Now(ground_), ground_);
        canvas.PopOpacity();
    }

private:
    Volume volume_;
    Ground ground_ = Ground::Dark;
};

struct Look {
    Inks inks;
    bool ring = false;
    bool always = false;  // the volume is
    bool operator==(const Look&) const = default;
};
Look LookOf(const json::Value& settings) {
    return {LoadInks(settings), settings[L"style"].AsString() == L"ring", settings[L"always"].AsBool(false)};
}

class OutputView : public View {
public:
    OutputView() {
        sign_ = &Add<SignView>();
        name_ = &Add<OutlinedText>();
        bar_ = &Add<VolumeView>();
    }

    // Cheap when only the volume is another one: while somebody drags it, this comes many times a second.
    void Show(const OutputNow& device, const Look& look, Ground ground) {
        const bool there = !device.id.empty(), was = !device_.id.empty();
        device_ = device;
        name_->SetText(there ? device.name : Tr(Str::NoOutputDevices));
        name_->SetLook(PaletteOf(ground).words, NeedsEdge(ground));
        if (there != was) Invalidate();
        if (look.ring != look_.ring || ground != ground_) InvalidateLayout();
        look_ = look;
        ground_ = ground;
        Update();
    }
    // At once, or away in a moment.
    void ShowVolume(bool shown) {
        if (shown || !GetScene()) volume_.Set(shown ? 1.0f : 0.0f);
        else if (volume_.Target() > 0) Animate(volume_, 0, kFadeAway, kEaseIn);
        Update();
    }

protected:
    void OnLayout() override {
        const Size size = GetSize();
        const float edge = !HasMargin(ground_) ? std::clamp(std::min(size.w, size.h) * 0.05f, 2.0f, 6.0f) : 0;
        const Rect room = LocalBounds().Inset(edge);
        const OutputPlan plan = PlanOutput({room.w, room.h}, look_.ring);
        const auto place = [&](View* view, const Rect& at) {
            view->SetVisible(!at.Empty());
            if (!at.Empty()) view->Arrange(at.Offset(room.Origin()));
        };
        name_->SetType(plan.type, plan.above ? TextAlign::Center : TextAlign::Near);
        place(sign_, plan.sign);
        place(name_, plan.name);
        hasBar_ = !plan.bar.Empty();
        if (hasBar_) bar_->Arrange(plan.bar.Offset(room.Origin()));
        Update();
    }
    void OnFrame(double now) override {
        Update();
        if (volume_.Moving(now)) RequestFrame();
    }
    void Paint(Canvas& canvas) override { canvas.PushOpacity(device_.id.empty() ? kNothingOpacity : 1); }
    void PaintOver(Canvas& canvas) override { canvas.PopOpacity(); }

private:
    void Update() {
        const bool any = device_.percent >= 0;
        const Volume now{static_cast<float>(std::max(0, device_.percent)) / 100, device_.muted, any ? volume_.At(Now()) : 0, look_.inks};
        sign_->Show(audio::Glyph(device_.form), now, look_.ring, ground_);
        bar_->Show(now, ground_);
        bar_->SetVisible(hasBar_ && now.opacity > 0);
    }

    SignView* sign_;
    OutlinedText* name_;
    VolumeView* bar_;
    bool hasBar_ = false;  // there is room for it
    OutputNow device_;
    Look look_;
    Ground ground_ = Ground::Dark;
    Transition volume_{0};  // how much of it is to be seen
};

// ---------------------------------------------------------------- the widget

class OutputWidget : public Widget {
public:
    OutputWidget(const WatchOutput& watch, const json::Value& settings, Ground ground) : look_(LookOf(settings)), ground_(ground) {
        watch_ = watch([this](const OutputNow& now) { Changed(now); });
    }

    std::unique_ptr<View> CreateView(bool) override {
        auto view = std::make_unique<OutputView>();
        view_ = view.get();
        view_->Show(device_, look_, ground_);
        view_->ShowVolume(look_.always);
        return view;
    }
    void DestroyView() override {
        if (Scene* scene = view_->GetScene()) scene->Cancel(timer_);
        timer_ = 0;
        view_ = nullptr;
    }
    void Apply(const json::Value& settings, Ground ground) override {
        const bool other = std::exchange(look_, LookOf(settings)) != look_;
        ground_ = ground;
        if (!view_) return;
        view_->Show(device_, look_, ground_);
        if (other) ShowVolume();  // or nobody would see what has been chosen
    }
    // For the few milliseconds until the device is known.
    bool WantsToFade() const override { return !known_; }
    Status GetStatus() const override { return known_ && device_.id.empty() ? Status{Tr(Str::NoOutputDevices)} : Status{}; }

private:
    void Changed(const OutputNow& now) {
        const bool first = !std::exchange(known_, true);
        const OutputNow before = std::exchange(device_, now);
        if (!first && before == device_) return;
        if (view_) view_->Show(device_, look_, ground_);
        // Another device has a volume of its own, and with that another one is heard.
        if (!first) ShowVolume();
        if (first || before.id.empty() != device_.id.empty()) Call(onChanged);
    }
    void ShowVolume() {
        Scene* scene = view_ ? view_->GetScene() : nullptr;
        if (!scene) return;
        view_->ShowVolume(true);
        scene->Cancel(std::exchange(timer_, 0));
        if (look_.always) return;
        timer_ = scene->After(kVolumeStays, [this, alive = std::weak_ptr<int>(alive_)] {
            if (alive.expired() || !view_) return;
            timer_ = 0;
            view_->ShowVolume(false);
        });
    }

    Look look_;
    Ground ground_;
    bool known_ = false;
    OutputNow device_;

    const std::shared_ptr<int> alive_ = std::make_shared<int>(0);
    OutputView* view_ = nullptr;
    Scene::Timer timer_ = 0;  // until the volume goes
    std::shared_ptr<void> watch_;
};

// ---------------------------------------------------------------- its type

// A line stands for the name.
class OutputMiniature : public Miniature {
public:
    void Show(const json::Value& settings, Backing backing) override {
        look_ = LookOf(settings);
        ground_ = GroundOf(backing);
        Invalidate();
    }

protected:
    void Paint(Canvas& canvas) override {
        const Size size = GetSize();
        const float h = std::min(size.h, size.w / 2.2f), y = (size.h - h) / 2;
        const Volume volume{0.6f, false, 1, look_.inks};
        PaintSign(canvas, {0, y, h, h}, audio::Glyph(audio::DeviceForm::Speakers), look_.ring ? &volume : nullptr, false, 0, ground_);
        const float x = h * 1.22f, w = size.w - x, line = std::max(3.0f, h * 0.14f);
        canvas.Fill({x, y + (h - line) / 2, w * 0.8f, line}, line / 2, MiniatureWords(ground_, 0.8f));
        if (!look_.ring) PaintBar(canvas, {x, y + h * 0.82f - line / 2, w, line}, volume.level, volume.Now(ground_), ground_);
    }

private:
    Look look_;
    Ground ground_ = Ground::Dark;
};

class OutputType : public WidgetType {
public:
    explicit OutputType(WatchOutput watch)
        : WidgetType({.id = L"output", .name = Str::OutputDevice, .glyph = audio::Glyph(audio::DeviceForm::Speakers), .size = {240, 56}, .least = {32, 24}}),
          watch_(std::move(watch)) {}

    std::vector<std::wstring> NotStyle() const override { return {}; }
    json::Value Complete(const json::Value& settings) const override {
        json::Value all = settings.IsObject() ? settings : json::Value::Object();
        const Look look = LookOf(all);
        SaveInks(look.inks, &all);
        all.Set(L"style", look.ring ? L"ring" : L"bar");
        all.Set(L"always", look.always);
        return all;
    }
    std::wstring Summary(const json::Value&) const override { return Tr(Str::OutputDevice); }
    std::vector<ReadyMade> ReadyMades() const override {
        return {{},
                {R"({ "style": "ring" })"},
                {R"({ "always": true, "colour": "violet", "gradient": "amber" })", {.background = Backing::Gradient, .corners = 14}},
                {R"({ "style": "ring", "always": true })", {.background = Backing::Light, .corners = 48}}};
    }
    std::unique_ptr<Miniature> CreateMiniature() const override { return std::make_unique<OutputMiniature>(); }
    std::unique_ptr<Widget> Start(const json::Value& settings, Ground ground) override {
        return std::make_unique<OutputWidget>(watch_, settings, ground);
    }
    void AddControls(const CardParts& to, const json::Value& settings, Changed changed) override {
        const auto now = std::make_shared<CardSettings>(settings, std::move(changed));
        AddStyles(to.style, *this, now, {{L"bar", Str::VolumeBar}, {L"ring", Str::CircleStyle}});
        AddInkLines(to.color, now);
        AddSwitch(to.style, Tr(Str::VolumeAlways), LookOf(settings).always, [now](bool on) { now->Set(L"always", on); });
    }

private:
    const WatchOutput watch_;
};

}  // namespace

std::unique_ptr<WidgetType> MakeOutput(WatchOutput watch) { return std::make_unique<OutputType>(std::move(watch)); }

}  // namespace soundhud::widgets
