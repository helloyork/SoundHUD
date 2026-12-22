#include "widgets/countdown.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "core/tr.h"
#include "ui/canvas.h"
#include "ui/ring.h"
#include "ui/theme.h"
#include "widgets/inks.h"
#include "widgets/outlines.h"

namespace soundhud::widgets {

using namespace ui;

Placing PlaceIn(Size room, const std::vector<float>& widths) {
    constexpr float kBeside = 0.5f, kBelow = 0.22f;  // between two of them, in heights
    if (widths.empty()) return {};
    const float n = static_cast<float>(widths.size());
    float across = kBeside * (n - 1), widest = 0;
    for (const float w : widths) across += w, widest = std::max(widest, w);
    const float down = n + kBelow * (n - 1);
    const float beside = std::min(room.h, room.w / across), below = std::min(room.h / down, room.w / widest);
    Placing p{.height = std::max(beside, below)};
    Point at = beside >= below ? Point{(room.w - across * p.height) / 2, (room.h - p.height) / 2}
                               : Point{(room.w - widest * p.height) / 2, (room.h - down * p.height) / 2};
    for (const float w : widths) {
        p.at.push_back(at);
        if (beside >= below) at.x += (w + kBeside) * p.height;
        else at.y += (1 + kBelow) * p.height;
    }
    return p;
}

namespace {

// Parts of the height of one timer.
constexpr float kLine = 0.085f, kIcon = 0.46f, kGap = 0.24f;
constexpr float kNumber = 0.80f, kUnit = 0.42f, kWord = 0.50f, kSpace = 0.13f;  // type sizes, and what is between the two

// One timer as it is drawn.
struct Face {
    TimerKind kind = TimerKind::Mute;
    float left = 1;      // of the ring
    bool muted = false;  // for good: a word in place of the time
    TimeShown time;
    int digits = 2;      // as many as there is room for, so that nothing moves when there is one less
    bool operator==(const Face&) const = default;
};

Face FaceOf(TimerKind kind, const TimerState& now) {
    if (now.muted) return {.kind = kind, .muted = true};
    const double length = std::max(now.length, 1.0);
    // In 240 steps, as the timers tell of them.
    return {.kind = kind,
            .left = static_cast<float>(std::ceil(now.left / length * 240) / 240),
            .time = Shown(now.left),
            .digits = std::max(2, static_cast<int>(std::to_wstring(Shown(now.length).count).size()))};
}

float WidthOf(const Face& face) {
    if (face.muted) return 1 + kGap + kWord * widgets::WidthOf(Tr(Str::MutedValue));
    const float unit = std::max(widgets::WidthOf(PartsOf({1, true}).unit), widgets::WidthOf(PartsOf({1, false}).unit));
    return 1 + kGap + kNumber * widgets::WidthOf(std::wstring(static_cast<size_t>(face.digits), L'0')) + kSpace + kUnit * unit;
}

void PaintFace(Canvas& canvas, const Face& face, Point at, float h, float halo, Ground ground) {
    Microsoft::WRL::ComPtr<ID2D1Factory> factory;
    canvas.D2D()->GetFactory(&factory);
    struct Piece {
        Microsoft::WRL::ComPtr<ID2D1Geometry> shape;
        Point at;
        float size;
        Color ink;
    };
    const Point middle{at.x + h / 2, at.y + h / 2};
    const float radius = h * (0.5f - kLine / 2), line = h * kLine;
    const bool silent = face.muted || face.kind == TimerKind::Mute;
    const Palette& palette = PaletteOf(ground);
    std::vector<Piece> pieces{{ShapeOf(face.muted ? kMutedGlyph : GlyphOf(face.kind), factory.Get()), middle, h * kIcon, palette.words}};
    const float x = at.x + h * (1 + kGap);
    const auto add = [&](const std::wstring& text, float from, float size, float baseline) {
        const TextShape words = ShapeOf(text, factory.Get());
        pieces.push_back({words.shape, {from, baseline}, size, palette.words});
        return from + words.width * size;
    };
    if (face.muted) {
        add(Tr(Str::MutedValue), x, h * kWord, middle.y + h * kWord * kCap / 2);
    } else {
        const auto [number, unit] = PartsOf(face.time);
        const float baseline = middle.y + h * kNumber * kCap / 2;
        add(unit, add(number, x, h * kNumber, baseline) + h * kSpace, h * kUnit, baseline);
    }
    // First the dark round all of it, then the shapes: none of them is under the halo of another.
    if (halo > 0) {
        HaloOf(halo, [&](float wider, Color dark) { PaintRing(canvas, middle, radius, line + wider, 1, dark); });
        // The icon is small and lies in the ring: it gets a dark ground instead.
        canvas.Circle(middle, radius, Black(0.55f));
        for (size_t i = 1; i < pieces.size(); ++i) PaintHalo(canvas, pieces[i].shape.Get(), pieces[i].at, pieces[i].size, halo);
    }
    PaintRing(canvas, middle, radius, line, 1, palette.track);
    PaintRing(canvas, middle, radius, line, face.left, silent ? palette.off : Inks{}.Now(ground).ink);
    for (const Piece& p : pieces) PaintShape(canvas, p.shape.Get(), p.at, p.size, p.ink);
}

// How far the halo goes round what is in so much room. It may go into the margin of a card.
float HaloIn(Size room) { return std::clamp(std::min(room.w, room.h) * 0.09f, 2.0f, 12.0f); }

void PaintFaces(Canvas& canvas, const std::vector<Face>& faces, Size room, Ground ground) {
    std::vector<float> widths;
    for (const Face& f : faces) widths.push_back(WidthOf(f));
    // Without one it is cut off at the edge of the widget, so there has to be room for it inside.
    const float edge = HasMargin(ground) ? 0 : HaloIn(room), halo = NeedsEdge(ground) ? HaloIn(room) : 0;
    const Placing place = PlaceIn({room.w - 2 * edge, room.h - 2 * edge}, widths);
    for (size_t i = 0; i < faces.size(); ++i)
        PaintFace(canvas, faces[i], place.at[i] + Point{edge, edge}, place.height, std::min(halo, place.height * 0.1f), ground);
}

// What stands for it while nothing runs: a timer that has been going for a while.
Face Example() { return {.kind = TimerKind::Sleep, .left = 0.75f, .time = {15, true}}; }

class CountdownView : public View {
public:
    void Show(std::vector<Face> faces, Ground ground, float opacity) {
        if (faces == faces_ && ground == ground_ && opacity == opacity_) return;
        Invalidate();  // with the halo that it had
        faces_ = std::move(faces);
        ground_ = ground;
        opacity_ = opacity;
        Invalidate();
    }

protected:
    float PaintOutset() const override { return ground_ == Ground::Glass ? HaloIn(GetSize()) : 0; }
    void Paint(Canvas& canvas) override {
        canvas.PushOpacity(opacity_);
        PaintFaces(canvas, faces_, GetSize(), ground_);
        canvas.PopOpacity();
    }

private:
    std::vector<Face> faces_;
    Ground ground_ = Ground::Screen;
    float opacity_ = 1;
};

class Countdown : public Widget {
public:
    Countdown(std::shared_ptr<Timers> timers, Ground ground) : timers_(std::move(timers)), ground_(ground) {
        Look();
        watch_ = timers_->Watch([this] {
            const bool ran = !now_.empty();
            Look();
            Show();
            if (ran == now_.empty()) Call(onChanged);
        });
    }

    std::unique_ptr<View> CreateView(bool fades) override {
        auto view = std::make_unique<CountdownView>();
        view_ = view.get();
        fades_ = fades;
        Show();
        return view;
    }
    void DestroyView() override { view_ = nullptr; }
    void Apply(const json::Value&, Ground ground) override {
        ground_ = ground;
        Show();
    }
    bool WantsToFade() const override { return now_.empty(); }

private:
    void Look() {
        now_.clear();
        for (const TimerKind kind : {TimerKind::Mute, TimerKind::Sleep})
            if (const TimerState s = timers_->Now(kind); s.on) now_.push_back(FaceOf(kind, s));
    }
    void Show() {
        if (!view_) return;
        if (!now_.empty()) view_->Show(now_, ground_, 1);
        // On the overlay something has to be there to take hold of. Elsewhere the last moment fades away.
        else if (!fades_) view_->Show({Example()}, ground_, 0.5f);
    }

    const std::shared_ptr<Timers> timers_;
    Ground ground_;
    std::vector<Face> now_;  // the timers that run
    std::shared_ptr<void> watch_;
    CountdownView* view_ = nullptr;
    bool fades_ = false;
};

class CountdownMiniature : public Miniature {
public:
    void Show(const json::Value&, Backing backing) override {
        ground_ = GroundOf(backing);
        Invalidate();
    }

protected:
    // Whatever is round it, there is no room to lose here.
    void Paint(Canvas& canvas) override { PaintFaces(canvas, {Example()}, GetSize(), ground_ == Ground::Screen ? Ground::Glass : ground_); }

private:
    Ground ground_ = Ground::Dark;
};

class CountdownType : public WidgetType {
public:
    explicit CountdownType(std::shared_ptr<Timers> timers)
        : WidgetType({.id = L"countdown", .name = Str::Countdown, .glyph = kTimersGlyph, .size = {216, 72}, .least = {72, 28}}), timers_(std::move(timers)) {}

    // There is nothing to set but what every widget has.
    std::vector<std::wstring> NotStyle() const override { return {}; }
    json::Value Complete(const json::Value& settings) const override { return settings.IsObject() ? settings : json::Value::Object(); }
    std::wstring Summary(const json::Value&) const override { return Tr(Str::Countdown); }
    std::vector<ReadyMade> ReadyMades() const override {
        return {{}, {.look = {.background = Backing::Dark, .corners = 48}}, {.look = {.background = Backing::Tint, .corners = 24}},
                {.look = {.background = Backing::Light, .corners = 24}}};
    }
    std::unique_ptr<Miniature> CreateMiniature() const override { return std::make_unique<CountdownMiniature>(); }
    std::unique_ptr<Widget> Start(const json::Value&, Ground ground) override { return std::make_unique<Countdown>(timers_, ground); }
    void AddControls(const CardParts&, const json::Value&, Changed) override {}

private:
    const std::shared_ptr<Timers> timers_;
};

}  // namespace

std::unique_ptr<WidgetType> MakeCountdown(std::shared_ptr<Timers> timers) { return std::make_unique<CountdownType>(std::move(timers)); }

}  // namespace soundhud::widgets
