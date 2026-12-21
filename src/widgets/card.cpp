#include "widgets/card.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/log.h"
#include "core/tr.h"
#include "ui/canvas.h"
#include "ui/panel_frame.h"
#include "widgets/setting_lines.h"

namespace soundhud::widgets {

namespace {

using namespace ui;

constexpr wchar_t kClose = 0xE8BB;
constexpr float kSide = Pages::kSide;  // where the title begins, and everything below it
constexpr double kSaid = 2.5;          // seconds

// It takes the pointer, because it can have a tip.
class StatusLabel : public Label {
public:
    StatusLabel() : Label(L"", TextStyle::Caption) {}

protected:
    bool TakesPointer() const override { return true; }
};

}  // namespace

// As on a panel: the name, and the button that closes it. Between them is what the widget shows, at the right (More). While it
// cannot be shown, the reason is under the name. That matters more than the end of a long name of an app, so what is at the
// right gives way to it as far as it can; what is cut short of either is in its tip.
class SettingsCard::Bar : public View {
public:
    explicit Bar(std::wstring name)
        : name_(&Add<Label>(std::move(name), TextStyle::Strong)), status_(&Add<StatusLabel>()), more_(&Add<Row>()), close_(&Add<IconButton>(kClose, 10.0f)) {
        SetHeight(PanelFrame::kTitleHeight);
        status_->SetVisible(false);
        close_->SetQuiet(true);
        close_->SetTip(Tr(Str::Close));
    }
    Row& More() const { return *more_; }
    IconButton& Close() const { return *close_; }
    void SetStatus(const Widget::Status& status) {
        detail_ = status.detail;
        status_->SetText(status.text);
        status_->SetVisible(!status.text.empty());
        InvalidateLayout();
    }

protected:
    void OnLayout() override {
        constexpr float kButton = 28, kEnd = 6, kLeastMore = 80;
        const Size size = GetSize(), unlimited{kUnbounded, size.h};
        const float close = size.w - kEnd - kButton;
        close_->Arrange({close, (size.h - kButton) / 2, kButton, kButton});

        const float words = std::ceil(std::max(name_->Measure(unlimited).w, status_->Measure(unlimited).w));
        const Size wanted = more_->Measure(unlimited);
        const float room = close - theme::kGap - kSide, gap = wanted.w > 0 ? theme::kGap : 0;
        const float more = std::min(wanted.w, std::max(room - gap - words, kLeastMore));
        more_->Arrange({close - theme::kGap - more, (size.h - wanted.h) / 2, more, wanted.h});

        const float left = std::min(words, room - gap - more), name = LineHeight(TextStyle::Strong), status = LineHeight(TextStyle::Caption);
        const bool both = status_->Visible();
        const float top = (size.h - name - (both ? status : 0)) / 2;
        name_->Arrange({kSide, top, left, name});
        if (!both) return;
        status_->Arrange({kSide, top + name, left, status});
        const std::wstring cut = status_->Trimmed() ? status_->Text() : L"";
        status_->SetTip(cut.empty() ? detail_ : detail_.empty() ? cut : Tr(Str::ProblemBecause, cut, detail_));
    }

private:
    Label* name_;
    Label* status_;
    Row* more_;
    IconButton* close_;
    std::wstring detail_;
};

WordButton::WordButton(std::wstring words, bool warns)
    : words_(std::move(words)), text_(words_, TextStyle::Body), own_(text_.Measure(kUnbounded).w), warns_(warns) {}

void WordButton::Say(std::wstring words) {
    Scene* const scene = GetScene();
    if (!scene) return;
    scene->Cancel(saying_);
    saying_ = scene->After(kSaid, [this] {
        saying_ = 0;
        SetText(words_);
    });
    SetText(std::move(words));
}

void WordButton::SetText(std::wstring words) {
    Invalidate();
    text_.SetText(std::move(words));
    InvalidateLayout();
}

// Never less than its own words need, so that what comes after it does not move when it says something short.
Size WordButton::OnMeasure(Size) { return {std::max(own_, text_.Measure(kUnbounded).w) + 2 * kPadding, 28}; }

void WordButton::Paint(Canvas& canvas) {
    const Rect r = LocalBounds();
    canvas.Fill(r, theme::kRadiusControl - 2, Surface(White(0), theme::kHover, theme::kPress));
    Color ink = warns_ ? theme::kOff : saying_ ? theme::kText : Mix(theme::kTextDim, theme::kText, Light());
    if (Down()) ink.a *= 0.72f;
    canvas.Text(text_, {kPadding, (r.h - LineHeight(TextStyle::Body)) / 2}, r.w - 2 * kPadding, ink);
}

void WordButton::OnReset() {
    Pressable::OnReset();
    if (Scene* scene = GetScene()) scene->Cancel(std::exchange(saying_, 0));
}

SettingsCard::SettingsCard(WidgetType& type, const WidgetLook& look, json::Value settings)
    : type_(type), look_(look), settings_(std::move(settings)) {
    bar_ = &Add<Bar>(Tr(type.Info().name));
    bar_->Close().onClick = [this] { Call(onClose); };

    presets_ = &Add<PresetLine>(type);
    presets_->SetMargin({kSide, 2, kSide, 6});
    presets_->onKeep = [this] { Call(onKeep); };
    presets_->onUse = [this](const WidgetStyle& preset) { Call(onUse, preset); };
    presets_->onRemove = [this](const WidgetStyle& preset) { Call(onRemovePreset, preset); };

    pages_ = &Add<Pages>();
    pages_->SetGrow(1);
    pages_->onShow = [this](Page page) { Call(onPage, page); };

    // Their words begin and end where the controls above do.
    auto& foot = Add<Row>();
    foot.SetMargin({kSide - WordButton::kPadding, 10, kSide - WordButton::kPadding, 10});
    copy_ = &foot.Add<WordButton>(Tr(Str::CopyStyle));
    copy_->onClick = [this] { Call(onCopy); };
    paste_ = &foot.Add<WordButton>(Tr(Str::PasteStyle));
    paste_->onClick = [this] { Call(onPaste); };
    foot.Add<Spacer>();
    foot.Add<WordButton>(Tr(Str::Remove), true).onClick = [this] { Call(onRemove); };

    AddControls();
    presets_->SetNow(Style());
}

void SettingsCard::AddControls() {
    Column &color = pages_->On(Page::Color), &background = pages_->On(Page::Background), &behavior = pages_->On(Page::Behavior);
    type_.AddControls({bar_->More(), pages_->On(Page::Style), color, background, behavior}, settings_, [this](const json::Value& now, bool done) {
        settings_ = now;
        Changed(done);
    });

    const auto flip = [this](bool WidgetLook::* what) {
        return [this, what](bool on) {
            look_.*what = on;
            Changed(true);
        };
    };
    // How round the background is, on the same line while there is one.
    auto& behind = AddSwitch(background, Tr(Str::Background), look_.background, nullptr);
    auto& corners = AddCorners(behind, look_.corners, WidgetLook::kMostCorners, [this](float v, bool done) {
        look_.corners = v;
        Changed(done);
    });
    corners.SetVisible(look_.background);
    behind.onChange = [&corners, flipped = flip(&WidgetLook::background)](bool on) {
        corners.SetVisible(on);
        flipped(on);
    };
    // With the colours; for a type that has none, not on a page of its own.
    AddSlider(pages_->Has(Page::Color) ? color : background, Tr(Str::Opacity),
              {0.1f, 1, 0.01f, [](float v) { return Fmt(L"%d%%", static_cast<int>(std::lround(v * 100))); }}, look_.opacity, [this](float v, bool done) {
                  look_.opacity = v;
                  Changed(done);
              });
    AddSwitch(behavior, Tr(Str::HideInFullScreen), look_.hideOverFullScreen, flip(&WidgetLook::hideOverFullScreen));
    AddSwitch(behavior, Tr(Str::HideFromScreenCapture), look_.hideFromCapture, flip(&WidgetLook::hideFromCapture),
              Tr(Str::NoEffectWhileOverlayIsOpen));
    pages_->Fill();
}

void SettingsCard::Changed(bool done) {
    presets_->SetNow(Style());
    Call(onChange, look_, settings_, done);
}

void SettingsCard::Show(const WidgetLook& look, json::Value settings) {
    look_ = look;
    settings_ = std::move(settings);
    bar_->More().RemoveAll();
    pages_->Clear();
    AddControls();
    presets_->SetNow(Style());
}

void SettingsCard::Retire() {
    onChange = nullptr;
    onPage = nullptr;
    onKeep = onCopy = onPaste = onRemove = onClose = nullptr;
    onUse = onRemovePreset = nullptr;
}

void SettingsCard::SetStatus(const Widget::Status& status) { bar_->SetStatus(status); }

}  // namespace soundhud::widgets
