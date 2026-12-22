#include "widgets/microphone.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "core/tr.h"
#include "ui/canvas.h"
#include "ui/controls.h"
#include "ui/picture.h"
#include "ui/ring.h"
#include "ui/theme.h"
#include "widgets/outlines.h"
#include "widgets/setting_lines.h"

namespace soundhud::widgets {

using namespace ui;
using State = soundhud::Microphone::State;

namespace {

// Parts of the height.
constexpr float kDisc = 0.84f, kGlyph = 0.46f, kRing = 0.055f, kIcon = 0.5f, kGap = 0.2f;
constexpr float kInPadding = 0.17f;  // on a background it takes so much of the room round it on each side: it is to be seen

enum class When { Always, Recording, Muted };
constexpr const wchar_t* kWhen[] = {L"always", L"recording", L"muted"};  // in state.json
When WhenOf(const json::Value& settings) {
    const std::wstring what = settings[L"show"].AsString();
    for (int i = 0; i < 3; ++i)
        if (what == kWhen[i]) return static_cast<When>(i);
    return When::Always;
}

float Height(Size room) { return std::min(room.w, room.h); }
Size SizeOf(const Rect& r) { return {r.w, r.h}; }
// What there is to draw in.
Rect RoomIn(Size view, Ground ground) {
    const Rect all{0, 0, view.w, view.h};
    return HasMargin(ground) ? all.Outset(Height(view) * kInPadding) : all;
}
// Where the disc is: at the left, and alone in the middle where there is no room for anything beside it.
Rect DiscIn(const Rect& room) {
    const float h = Height(SizeOf(room));
    return {IconsBeside(SizeOf(room)) ? room.x : room.x + (room.w - h) / 2, room.y + (room.h - h) / 2, h, h};
}

void PaintSign(Canvas& canvas, const Rect& r, State state, Ground ground) {
    const float h = r.h, radius = h * kDisc / 2;
    const Point middle = r.Center();
    const bool on = state == State::Open || state == State::Talking, muted = state == State::Muted;
    const theme::AccentColors& accent = theme::Accent();
    const Palette& palette = PaletteOf(ground);
    const bool light = ground == Ground::Light;
    const Color fill = on ? light ? accent.onLight : accent.fill : palette.disc;
    const Color ink = on ? light ? White(1) : accent.onFill : muted ? palette.off : palette.sign;
    // On a picture nobody knows: a dark edge, so that the disc does not run into something of its own colour.
    if (NeedsEdge(ground)) HaloOf(std::clamp(h * 0.07f, 2.0f, 8.0f), [&](float wider, Color dark) { canvas.Circle(middle, radius + wider / 2, dark); });
    canvas.Circle(middle, radius, fill);
    if (state == State::Talking) PaintRing(canvas, middle, h * (0.5f - kRing / 2), h * kRing, 1, light ? accent.onLight : accent.bright);
    if (!on) PaintRing(canvas, middle, radius - h * kRing / 2, h * kRing, 1, muted ? palette.off : light ? Black(0.24f) : White(0.26f));
    const float size = h * kGlyph;
    canvas.GlyphInTheMiddle(on ? kMicGlyph : kMicOffGlyph, {middle.x - size / 2, middle.y - size / 2, size, size}, size, ink);
}

class MicrophoneView : public View {
public:
    void Show(State state, const audio::RecorderList& who, Ground ground, float opacity) {
        if (who != who_) {
            who_ = who;
            while (icons_.size() < who_.size()) icons_.push_back(&Add<Picture>());
            for (size_t i = 0; i < who_.size(); ++i) icons_[i]->SetProgram(who_[i].path);
            InvalidateLayout();
        }
        if (std::exchange(ground_, ground) != ground) InvalidateLayout();
        state_ = state;
        opacity_ = opacity;
        for (Picture* p : icons_) {
            p->SetOnPicture(NeedsEdge(ground_));
            p->SetOnLight(ground_ == Ground::Light);
            p->SetOpacity(opacity_);
        }
        Invalidate();
    }

protected:
    void OnLayout() override {
        const Rect room = RoomIn(GetSize(), ground_);
        const int fit = std::min(IconsBeside(SizeOf(room)), static_cast<int>(who_.size()));
        const float h = Height(SizeOf(room)), size = std::round(h * kIcon);
        float x = room.x + h + h * kGap;
        for (size_t i = 0; i < icons_.size(); ++i) {
            icons_[i]->SetVisible(static_cast<int>(i) < fit);
            if (static_cast<int>(i) >= fit) continue;
            icons_[i]->Arrange({std::round(x), std::round(room.y + (room.h - size) / 2), size, size});
            x += size + h * kGap / 2;
        }
        Invalidate();
    }
    float PaintOutset() const override { return HasMargin(ground_) ? Height(GetSize()) * kInPadding : 0; }
    void Paint(Canvas& canvas) override {
        canvas.PushOpacity(opacity_);
        PaintSign(canvas, DiscIn(RoomIn(GetSize(), ground_)), state_, ground_);
        canvas.PopOpacity();
    }

private:
    State state_ = State::Unknown;
    audio::RecorderList who_;
    std::vector<Picture*> icons_;
    Ground ground_ = Ground::Screen;
    float opacity_ = 1;
};

class MicrophoneWidget : public Widget {
public:
    MicrophoneWidget(std::shared_ptr<soundhud::Microphone> microphone, const std::shared_ptr<audio::Recorders>& recorders, const json::Value& settings,
                     Ground ground)
        : microphone_(std::move(microphone)), when_(WhenOf(settings)), ground_(ground) {
        state_ = microphone_->Now();
        watches_.push_back(microphone_->Watch([this] { Changed(); }));
        watches_.push_back(recorders->Watch([this](const audio::RecorderList& list) {
            who_ = list;
            Changed();
        }));
        faded_ = WantsToFade();
        status_ = GetStatus();
    }

    std::unique_ptr<View> CreateView(bool fades) override {
        auto view = std::make_unique<MicrophoneView>();
        view_ = view.get();
        fades_ = fades;
        Show();
        return view;
    }
    void DestroyView() override { view_ = nullptr; }
    void Apply(const json::Value& settings, Ground ground) override {
        ground_ = ground;
        when_ = WhenOf(settings);
        Changed();
    }
    bool WantsToFade() const override {
        if (state_ == State::Unknown) return true;
        switch (when_) {
        case When::Always: return false;
        case When::Recording: return who_.empty();
        case When::Muted: return state_ != State::Muted && state_ != State::Waiting;
        }
        return false;
    }
    Status GetStatus() const override { return state_ == State::None ? Status{Tr(Str::NoMicrophone)} : Status{}; }

private:
    void Changed() {
        state_ = microphone_->Now();
        Show();
        const bool faded = std::exchange(faded_, WantsToFade());
        const Status status = std::exchange(status_, GetStatus());
        if (faded != faded_ || status != status_) Call(onChanged);
    }
    void Show() {
        if (!view_) return;
        const bool gone = WantsToFade();
        if (!gone) view_->Show(state_, who_, ground_, 1);
        // On the overlay something has to be there to take hold of. Elsewhere what was there last fades away.
        else if (!fades_) view_->Show(state_ == State::Unknown ? State::Open : state_, who_, ground_, 0.5f);
    }

    const std::shared_ptr<soundhud::Microphone> microphone_;
    When when_;
    Ground ground_;
    State state_ = State::Unknown;
    audio::RecorderList who_;
    bool faded_ = false;  // what was last told
    Status status_;
    std::vector<std::shared_ptr<void>> watches_;
    MicrophoneView* view_ = nullptr;
    bool fades_ = false;
};

class MicrophoneMiniature : public Miniature {
public:
    void Show(const json::Value&, Backing backing) override {
        ground_ = GroundOf(backing);
        Invalidate();
    }

protected:
    void Paint(Canvas& canvas) override {
        const Size room = GetSize();
        const float h = std::min(room.w, room.h);
        PaintSign(canvas, {(room.w - h) / 2, (room.h - h) / 2, h, h}, State::Open, ground_);
    }

private:
    Ground ground_ = Ground::Dark;
};

class MicrophoneType : public WidgetType {
public:
    MicrophoneType(std::shared_ptr<soundhud::Microphone> microphone, std::shared_ptr<audio::Recorders> recorders)
        : WidgetType({.id = L"microphone", .name = Str::Microphone, .glyph = kMicGlyph, .size = {136, 48}, .least = {32, 32}}),
          microphone_(std::move(microphone)),
          recorders_(std::move(recorders)) {}

    std::vector<std::wstring> NotStyle() const override { return {}; }
    json::Value Complete(const json::Value& settings) const override {
        json::Value all = settings.IsObject() ? settings : json::Value::Object();
        all.Set(L"show", kWhen[static_cast<int>(WhenOf(all))]);
        return all;
    }
    // One that is always there is simply the microphone; the others are told apart by when they are there.
    std::wstring Summary(const json::Value& settings) const override {
        const When when = WhenOf(settings);
        return when == When::Always ? std::wstring(Tr(Str::Microphone)) : Words(when);
    }
    std::vector<ReadyMade> ReadyMades() const override {
        return {{}, {.look = {.background = Backing::Dark, .corners = 48}}, {.look = {.background = Backing::Tint, .corners = 48}},
                {.look = {.background = Backing::Light, .corners = 48}}};
    }
    std::unique_ptr<Miniature> CreateMiniature() const override { return std::make_unique<MicrophoneMiniature>(); }
    std::unique_ptr<Widget> Start(const json::Value& settings, Ground ground) override {
        return std::make_unique<MicrophoneWidget>(microphone_, recorders_, settings, ground);
    }
    void AddControls(const CardParts& to, const json::Value& settings, Changed changed) override {
        std::vector<Choice> choices;
        for (int i = 0; i < 3; ++i) choices.push_back({Words(static_cast<When>(i))});
        auto& choice = AddLine(to.behavior, Tr(Str::ShowWhen)).Add<DropDown>(std::move(choices), static_cast<int>(WhenOf(settings)));
        choice.SetGrow(1);
        choice.onSelect = [settings = json::Value(settings), changed = std::move(changed)](int i) mutable {
            settings.Set(L"show", kWhen[std::clamp(i, 0, 2)]);
            changed(settings, true);
        };
    }

private:
    static std::wstring Words(When when) {
        return Tr(when == When::Always ? Str::Always : when == When::Recording ? Str::WhileRecording : Str::WhileMuted);
    }
    const std::shared_ptr<soundhud::Microphone> microphone_;
    const std::shared_ptr<audio::Recorders> recorders_;
};

}  // namespace

int IconsBeside(Size room) {
    const float h = Height(room);
    if (h <= 0) return 0;
    const float left = room.w - h * (1 + kGap), each = h * (kIcon + kGap / 2);
    return std::max(0, static_cast<int>((left + h * kGap / 2 + 0.01f) / each));
}

std::unique_ptr<WidgetType> MakeMicrophone(std::shared_ptr<soundhud::Microphone> microphone, std::shared_ptr<audio::Recorders> recorders) {
    return std::make_unique<MicrophoneType>(std::move(microphone), std::move(recorders));
}

}  // namespace soundhud::widgets
