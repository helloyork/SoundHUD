#include "features/panels/mic_panel.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/log.h"
#include "core/tr.h"
#include "features/panels/panel_parts.h"
#include "ui/canvas.h"
#include "ui/controls.h"
#include "ui/key_picker.h"
#include "ui/layout.h"
#include "ui/picture.h"

namespace soundhud {

namespace {

using namespace ui;
using State = Microphone::State;
using Stage = MicTest::Stage;
using Verdict = VoiceReport::Verdict;

constexpr wchar_t kTest = 0xEC71, kGood = 0xE73E, kAttention = 0xE7BA;  // MicOn, CheckMark, Warning

constexpr double kFrame = 1 / 30.0;   // seconds between two looks at the level
constexpr size_t kLook = audio::kRate / 20;  // and how much is looked at, so that no peak falls between two
constexpr float kPercent = 40;        // the width of "100%"
constexpr float kIcons = 24;

// With a real minus.
std::wstring Decibels(double db) { return (db < -0.5 ? L"\x2212" : L"") + Fmt(L"%.0f", std::fabs(db)); }

// What the panel is for: it says what it would do, and its colour how it is. On, the microphone is as any other button; only
// one that is muted has a colour, which no accent can be taken for.
class MuteMicrophone : public Pressable {
public:
    enum class Look { Open, Muted, Waiting, Unknown };
    MuteMicrophone() : text_(L"", TextStyle::Strong), key_(L"", TextStyle::Body) { SetHeight(theme::kMainHeight); }
    void Set(Look look, wchar_t glyph, const std::wstring& text, const std::wstring& key) {
        const bool moved = text_.SetText(text) | key_.SetText(key);
        if (!moved && look == look_ && glyph == glyph_) return;
        look_ = look;
        glyph_ = glyph;
        Invalidate();
    }
    const std::wstring& Text() const { return text_.Text(); }
    const std::wstring& Key() const { return key_.Text(); }
    Look GetLook() const { return look_; }

protected:
    Size OnMeasure(Size available) override { return {available.w, theme::kMainHeight}; }
    void Paint(Canvas& canvas) override {
        const Rect r = LocalBounds();
        const theme::Surfaces& s = theme::Surface();
        const bool muted = look_ == Look::Muted;
        const Color off = theme::kOff;
        canvas.Fill(r, theme::kRadiusControl, muted ? Surface(off.Alpha(0.15f), off.Alpha(0.24f), off.Alpha(0.11f)) : Surface(s.control, s.controlHover, s.controlPress));
        canvas.Border(r, theme::kRadiusControl, muted ? off.Alpha(0.6f) : s.controlEdge);
        // Nobody hears it while it waits for the key: it is not as bright then as while somebody talks.
        Color ink = muted ? Readable(off, off.Alpha(0.15f), 4.5f) : look_ == Look::Waiting ? theme::kTextDim : theme::kText;
        if (Down()) ink.a *= 0.72f;
        constexpr float kGlyph = 20, kGapText = 10;
        const float key = key_.Text().empty() ? 0 : key_.Measure(kUnbounded).w + kGapText;
        const float text = std::min(text_.Measure(kUnbounded).w, std::max(0.0f, r.w - 2 * theme::kPadding - kGlyph - kGapText - key));
        const float x = canvas.Snap((r.w - kGlyph - kGapText - text - key) / 2);
        canvas.Glyph(glyph_, {x, 0, kGlyph, r.h}, kGlyph, ink);
        canvas.Text(text_, {x + kGlyph + kGapText, (r.h - LineHeight(TextStyle::Strong)) / 2}, text, ink);
        if (key > 0)
            canvas.Text(key_, {x + kGlyph + kGapText + text + kGapText, (r.h - LineHeight(TextStyle::Body)) / 2}, key - kGapText, look_ == Look::Waiting ? ink : ink.Alpha(ink.a * 0.62f));
    }

private:
    TextBlock text_, key_;
    wchar_t glyph_ = kMicGlyph;
    Look look_ = Look::Unknown;
};

// A button that is also a state, or shows how far something is: the text stays where it is.
class StateButton : public Pressable {
public:
    StateButton(wchar_t glyph, Str text) : glyph_(glyph), text_(Tr(text), TextStyle::Body) { SetHeight(theme::kControlHeight); }
    void Set(wchar_t glyph, const std::wstring& text, std::optional<Color> tint, float progress = 0) {
        const float pixels = std::round(progress * Bounds().w * Scale());
        if (!text_.SetText(text) && glyph == glyph_ && tint == tint_ && pixels == pixels_) return;
        glyph_ = glyph;
        tint_ = tint;
        pixels_ = pixels;
        Invalidate();
    }
    const std::wstring& Text() const { return text_.Text(); }
    std::optional<Color> Tint() const { return tint_; }
    float Pixels() const { return pixels_; }

protected:
    Size OnMeasure(Size available) override { return {available.w, theme::kControlHeight}; }
    void Paint(Canvas& canvas) override {
        const Rect r = LocalBounds();
        const theme::Surfaces& s = theme::Surface();
        const bool on = tint_ && pixels_ == 0;
        canvas.Fill(r, theme::kRadiusControl, on ? Surface(tint_->Alpha(0.15f), tint_->Alpha(0.24f), tint_->Alpha(0.11f)) : Surface(s.control, s.controlHover, s.controlPress));
        if (on) canvas.Border(r, theme::kRadiusControl, tint_->Alpha(s.chosenEdge.a));
        if (pixels_ > 0 && tint_) {
            canvas.PushClip({0, 0, pixels_ * canvas.Pixel(), r.h});
            canvas.Fill(r, theme::kRadiusControl, tint_->Alpha(0.28f));
            canvas.PopClip();
        }
        Color ink = tint_ ? Readable(*tint_, tint_->Alpha(0.15f), 4.5f) : theme::kText;
        if (Down()) ink.a *= 0.72f;
        // The text is what matters: where there is no room for both, the icon gives way.
        const float whole = std::ceil(text_.Measure(kUnbounded).w), room = r.w - 2 * theme::kGap;
        const float icon = whole + theme::kIcon + theme::kGap <= room ? theme::kIcon + theme::kGap : 0;
        const float text = std::min(whole, std::max(0.0f, room));
        const float x = canvas.Snap((r.w - icon - text) / 2);
        if (icon > 0) canvas.Glyph(glyph_, {x, 0, theme::kIcon, r.h}, theme::kIcon, ink);
        canvas.Text(text_, {x + icon, (r.h - LineHeight(TextStyle::Body)) / 2}, text, pixels_ > 0 ? theme::kText : ink);
    }

private:
    wchar_t glyph_;
    TextBlock text_;
    std::optional<Color> tint_;
    float pixels_ = 0;  // how much of it is filled
};

// The icons of those who record, from the left; names in the tips. As many as there is room for, and then how many more.
class RecorderIcons : public View {
public:
    RecorderIcons() { more_ = &Add<Label>(L"", TextStyle::Caption); }
    void Set(const audio::RecorderList& list) {
        if (list == list_) return;
        list_ = list;
        while (icons_.size() < list.size()) {
            icons_.push_back(&Add<Who>());
            icons_.back()->SetSize(kIcons, kIcons);
        }
        for (size_t i = 0; i < icons_.size(); ++i) {
            icons_[i]->SetVisible(i < list.size());
            if (i < list.size()) icons_[i]->Show(list[i]);
        }
        InvalidateLayout();
    }
    int Shown() const { return shown_; }

protected:
    Size OnMeasure(Size available) override { return {available.w, kIcons}; }
    void OnLayout() override {
        const float w = Bounds().w;
        const auto count = static_cast<int>(list_.size());
        const auto room = [&](float width) { return std::max(0, static_cast<int>((width + theme::kGap) / (kIcons + theme::kGap))); };
        shown_ = std::min(count, room(w));
        if (shown_ < count) shown_ = std::min(count, room(w - 28));
        const int hidden = count - shown_;
        more_->SetText(hidden ? Fmt(L"+%d", hidden) : L"");
        more_->SetVisible(hidden > 0);
        std::wstring rest;
        for (int i = shown_; i < count; ++i) rest += (rest.empty() ? L"" : Tr(Str::ListSeparator)) + list_[static_cast<size_t>(i)].name;
        more_->SetTip(rest);
        // In the middle, as the rest of the panel.
        const float all = shown_ * kIcons + (shown_ ? (shown_ - 1) * theme::kGap : 0) + (hidden ? theme::kGap + 24 : 0);
        float x = std::round((w - all) / 2);
        for (int i = 0; i < static_cast<int>(icons_.size()); ++i) {
            const bool in = i < shown_;
            icons_[static_cast<size_t>(i)]->SetVisible(in);
            if (!in) continue;
            icons_[static_cast<size_t>(i)]->Arrange({x, 0, kIcons, kIcons});
            x += kIcons + theme::kGap;
        }
        more_->Arrange({x, (kIcons - LineHeight(TextStyle::Caption)) / 2, 24, LineHeight(TextStyle::Caption)});
    }

private:
    class Who : public View {
    public:
        Who() { picture_ = &Add<Picture>(); }
        void Show(const audio::Recorder& r) {
            picture_->SetProgram(r.path);
            SetTip(r.name);
        }

    protected:
        bool TakesPointer() const override { return true; }
        void OnLayout() override { picture_->Arrange(LocalBounds()); }

    private:
        Picture* picture_;
    };
    audio::RecorderList list_;
    std::vector<Who*> icons_;
    Label* more_;
    int shown_ = 0;
};

// The mute button as wide as the panel; the volume; the two buttons; who records.
class Body : public View {
public:
    Body() {
        mute = &Add<MuteMicrophone>();
        volume = &Add<LevelSlider>();
        percent = &Add<Label>(L"", TextStyle::Strong);
        percent->SetTextAlign(TextAlign::Far);
        trouble = &Add<Label>();
        trouble->SetColor(theme::kTextDim);
        trouble->SetTextAlign(TextAlign::Center);
        listen = &Add<StateButton>(kListenGlyph, Str::Listen);
        test = &Add<StateButton>(kTest, Str::Test);
        who = &Add<RecorderIcons>();
    }
    MuteMicrophone* mute;
    LevelSlider* volume;
    Label* percent;
    Label* trouble;
    StateButton* listen;
    StateButton* test;
    RecorderIcons* who;

protected:
    Size OnMeasure(Size available) override { return {available.w, kAll + theme::kPadding}; }
    void OnLayout() override {
        const Rect r = LocalBounds().Inset({theme::kPadding, 0, theme::kPadding, theme::kPadding});
        float y = 0;
        const auto line = [&](float height, float after) {
            const Rect place{r.x, r.y + y, r.w, height};
            y += height + after;
            return place;
        };
        mute->Arrange(line(theme::kMainHeight, 12));
        const Rect level = line(theme::kControlHeight, 12);
        volume->Arrange({level.x, level.y, std::max(0.0f, level.w - kPercent - 4), level.h});
        percent->Arrange({level.Right() - kPercent, level.y + (level.h - LineHeight(TextStyle::Strong)) / 2, kPercent, LineHeight(TextStyle::Strong)});
        trouble->Arrange({level.x, level.y + (level.h - LineHeight(TextStyle::Body)) / 2, level.w, LineHeight(TextStyle::Body)});
        const Rect buttons = line(theme::kControlHeight, 14);
        const float each = std::floor((buttons.w - theme::kGap) / 2);
        listen->Arrange({buttons.x, buttons.y, each, buttons.h});
        test->Arrange({buttons.Right() - each, buttons.y, each, buttons.h});
        who->Arrange(line(kIcons, 0));
    }

private:
    static constexpr float kAll = theme::kMainHeight + 12 + theme::kControlHeight + 12 + theme::kControlHeight + 14 + kIcons;
};

class MicPanel : public Panel {
public:
    MicPanel(Services& services, MicrophoneParts parts, std::shared_ptr<MicTest> test, MicPanelOutside outside)
        : Panel(services, {.id = kMicPanel,
                           .title = Str::Microphone,
                           .railName = Str::RailMicrophone,
                           .glyph = kMicGlyph,
                           .intent = Intent::Control,
                           .size = {340, 228},
                           .least = {300, 228},
                           .onRail = true}),
          microphone_(std::move(parts.microphone)),
          inputs_(std::move(parts.inputs)),
          test_(std::move(test)),
          hearing_(std::move(outside.hearing)),
          recorders_(std::move(outside.recorders)),
          volume_(std::move(outside.volume)),
          monitor_(std::move(outside.monitor)) {}

    void Stop() override {
        pausing_ = false;
        monitor_.Set(false);
    }
    // Listen goes on while the overlay is away, but not behind the lock screen.
    void SetSeen(bool seen) override {
        if (!seen) {
            pausing_ = pausing_ || monitor_.On();
            monitor_.Set(false);
        } else if (std::exchange(pausing_, false)) {
            monitor_.Set(true);
        }
    }

    std::unique_ptr<View> CreateView() override {
        auto root = std::make_unique<Column>();
        ticker_ = &root->Add<Ticker>([this] { return Look(); });
        body_ = &root->Add<Body>();
        body_->SetGrow(1);
        body_->mute->onClick = [this] { Toggle(); };
        body_->volume->onChange = [this](float value) {
            if (volume_.Known() && volume_.Ok()) volume_.Set(static_cast<int>(std::lround(value * 100)));
            ShowPercent();
        };
        body_->listen->onClick = [this] {
            if (!monitor_.On()) test_->Stop();  // which would play into it
            monitor_.Set(!monitor_.On());
            Refresh();
        };
        body_->test->onClick = [this] {
            if (test_->Running()) return test_->Stop();
            monitor_.Set(false);
            test_->Start();
        };
        watches_.push_back(microphone_->Watch([this] { Refresh(); }));
        watches_.push_back(recorders_->Watch([this](const audio::RecorderList& list) {
            who_ = list;
            Refresh();
        }));
        watches_.push_back(inputs_->Watch([this](const audio::OutputList& list) {
            devices_ = list;
            ShowDevices();
        }));
        volume_.Watch([this] { Refresh(); });
        test_->onChanged = [this] {
            if (test_->Running()) monitor_.Set(false);
            Refresh();
        };
        return root;
    }
    std::unique_ptr<View> CreateBar() override {
        auto bar = std::make_unique<Row>(4.0f);
        device_ = &bar->Add<DropDown>();
        device_->SetCompact(true);
        device_->SetMaxWidth(190);
        device_->SetGrow(1);
        device_->onSelect = [this](int i) {
            if (i < 0 || i >= static_cast<int>(devices_.size())) return;
            OutputChoice choice = inputs_->Choice();
            choice.Pick(devices_[static_cast<size_t>(i)]);
            inputs_->Switch(std::move(choice), services_.shell.Foreground(), [this, alive = std::weak_ptr<int>(alive_)](unsigned) {
                if (!alive.expired()) ShowDevices();
            });
        };
        ShowDevices();
        return bar;
    }
    void DestroyView() override {
        watches_.clear();
        volume_.Release();
        ear_.reset();
        test_->onChanged = nullptr;
        test_->Stop();
        body_ = nullptr;
        ticker_ = nullptr;
        device_ = nullptr;
        who_.clear();
        devices_.clear();
    }

    void Refresh() override {
        if (!body_) return;
        Listen();
        ShowMute();
        ShowLevel();
        ShowButtons();
        body_->who->Set(who_);
        ticker_->Soon();
    }

private:
    bool Usable() const { return microphone_->Now() != State::None && microphone_->Now() != State::Unknown; }

    void Toggle() {
        const bool mute = microphone_->Now() != State::Muted;
        microphone_->SetMuted(mute, [this, mute, alive = std::weak_ptr<int>(alive_)](audio::MicOutcome outcome) {
            if (!alive.expired()) microphone_->SayIfNot(mute, outcome, services_.shell.Foreground());
        });
    }

    // The microphone is open for the level only while there is something to see in it: not while it is muted.
    void Listen() {
        const State now = microphone_->Now();
        const bool wanted = now == State::Open || now == State::Waiting || now == State::Talking;
        if (wanted == (ear_ != nullptr)) return;
        ear_.reset();
        if (wanted) ear_ = hearing_.listen({.kind = audio::CaptureSource::Kind::DefaultInput}, [this] { Refresh(); });
    }

    // A phrase in the place of the level, when there is none.
    std::optional<std::wstring> Trouble() const {
        if (microphone_->Now() == State::None) return Tr(Str::NoMicrophone);
        if (!ear_) return {};
        const audio::CaptureState::Kind kind = ear_->State().kind;
        if (kind == audio::CaptureState::Kind::Recording || kind == audio::CaptureState::Kind::Starting) return {};
        if (kind == audio::CaptureState::Kind::InUse && !who_.empty()) return Tr(Str::MicrophoneUsedBy, who_[0].name);
        return Tr(WhyNoSound(kind));
    }

    void ShowMute() {
        const State now = microphone_->Now();
        MuteMicrophone& b = *body_->mute;
        const uint32_t key = microphone_->TalkKey();
        b.SetEnabled(Usable());
        switch (now) {
        case State::Muted: b.Set(MuteMicrophone::Look::Muted, kMicOffGlyph, Tr(Str::Unmute), L""); break;
        case State::Waiting: b.Set(MuteMicrophone::Look::Waiting, kMicOffGlyph, Tr(Str::PushToTalk), KeyText(key)); break;
        case State::Talking: b.Set(MuteMicrophone::Look::Open, kMicGlyph, Tr(Str::PushToTalk), KeyText(key)); break;
        case State::Open: b.Set(MuteMicrophone::Look::Open, kMicGlyph, Tr(Str::MuteMicrophone), L""); break;
        default: b.Set(MuteMicrophone::Look::Unknown, kMicGlyph, Tr(Str::MuteMicrophone), L"");
        }
        // With push to talk the text is what it waits for, and not what a click does.
        b.SetTip(now == State::Waiting || now == State::Talking ? Tr(Str::MuteMicrophone) : L"");
    }

    void ShowLevel() {
        const std::optional<std::wstring> trouble = Trouble();
        body_->trouble->SetText(trouble.value_or(L""));
        body_->trouble->SetVisible(trouble.has_value());
        const bool known = volume_.Known() && volume_.Ok();
        body_->volume->SetVisible(!trouble);
        body_->percent->SetVisible(!trouble && known);
        body_->volume->SetEnabled(known && volume_.Adjustable());
        const State now = microphone_->Now();
        body_->volume->SetMuted(now == State::Muted || now == State::Waiting);  // in the colour of sound only while somebody hears it
        body_->volume->SetTip(Tr(Str::InputVolume));
        if (known) body_->volume->SetValue(std::max(0, volume_.Percent()) / 100.0f);
        ShowPercent();
    }
    void ShowPercent() {
        body_->percent->SetText(Fmt(L"%d%%", static_cast<int>(std::lround(body_->volume->Value() * 100))));
        body_->percent->SetColor(body_->volume->Muted() ? theme::kTextDim : theme::kText);
    }

    void ShowButtons() {
        const bool hears = Usable() && microphone_->Now() != State::Muted;
        const Color accent = theme::Accent().bright;
        body_->listen->SetEnabled(monitor_.On() || hears);
        body_->listen->Set(kListenGlyph, Tr(Str::Listen), monitor_.On() ? std::optional(accent) : std::nullopt);
        StateButton& test = *body_->test;
        test.SetEnabled(test_->Running() || hears);
        std::wstring tip;
        switch (test_->Now()) {
        case Stage::Idle: test.Set(kTest, Tr(Str::Test), {}); break;
        case Stage::Recording:
            test.Set(kMicGlyph, Tr(Str::Recording), theme::kOff, std::max(0.001f, static_cast<float>(test_->Progress())));
            break;
        case Stage::Playing:
            test.Set(0xE768, Tr(Str::PlayingBack), accent, std::max(0.001f, static_cast<float>(test_->Progress())));  // Play
            break;
        case Stage::Done: {
            const bool good = !test_->Trouble() && test_->Report().verdict == Verdict::Good;
            test.Set(good ? kGood : kAttention, Tr(test_->Trouble().value_or(WordsFor(test_->Report().verdict))), {});
            if (!test_->Trouble() && test_->Report().verdict != Verdict::Silent)
                tip = Tr(Str::VoiceAndRoom, Decibels(test_->Report().voice), Decibels(test_->Report().room));
            break;
        }
        }
        test.SetTip(tip);
    }

    void ShowDevices() {
        if (!device_) return;
        std::vector<Choice> choices;
        int selected = -1;
        for (size_t i = 0; i < devices_.size(); ++i) {
            choices.push_back({audio::InputName(devices_[i], devices_)});
            if (devices_[i].IsDefault()) selected = static_cast<int>(i);
        }
        device_->SetVisible(!devices_.empty());
        device_->SetChoices(std::move(choices));
        device_->SetSelected(selected);
    }

    // Up to date, 30 times a second while there is something that moves.
    double Look() {
        if (!body_) return 1;
        const bool hears = ear_ && ear_->State().kind == audio::CaptureState::Kind::Recording;
        float peak = 0;
        if (test_->Now() == Stage::Playing) {
            peak = test_->Level();
        } else if (hears && !body_->volume->Muted()) {
            samples_.resize(kLook);
            ear_->Sound()->Latest(hearing_.now(), samples_.data(), samples_.size());
            for (const float v : samples_) peak = std::max(peak, std::fabs(v));
        }
        body_->volume->SetLevel(peak);
        if (test_->Running()) ShowButtons();
        return hears || test_->Running() ? kFrame : 1.0;
    }

    const std::shared_ptr<Microphone> microphone_;
    const std::shared_ptr<Inputs> inputs_;
    const std::shared_ptr<MicTest> test_;
    const Hearing hearing_;
    const std::shared_ptr<audio::Recorders> recorders_;
    audio::InputVolume volume_;
    MicMonitor monitor_;
    bool pausing_ = false;  // Listen is on, and waits for the screen to be unlocked
    const std::shared_ptr<int> alive_ = std::make_shared<int>();

    // While it can be seen.
    Body* body_ = nullptr;
    Ticker* ticker_ = nullptr;
    DropDown* device_ = nullptr;
    std::vector<std::shared_ptr<void>> watches_;
    std::unique_ptr<Ear> ear_;
    std::vector<float> samples_;
    audio::RecorderList who_;
    audio::OutputList devices_;
};

}  // namespace

MicPanelOutside MicPanelOutside::Real() {
    return {Hearing::Real(1), [] { return audio::InputVolumeEndpoint({}); }, RealMicMonitor(), std::make_shared<audio::Recorders>()};
}

std::unique_ptr<Panel> MakeMicPanel(Services& services, MicrophoneParts microphone, std::shared_ptr<MicTest> test, MicPanelOutside outside) {
    return std::make_unique<MicPanel>(services, std::move(microphone), std::move(test), std::move(outside));
}

}  // namespace soundhud
