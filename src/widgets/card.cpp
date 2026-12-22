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
    canvas.Fill(r, theme::kRadiusControl - 2, Surface(White(0), theme::Surface().hover, theme::Surface().press));
    Color ink = warns_ ? theme::kOff : saying_ ? theme::kText : Mix(theme::kTextDim, theme::kText, Light());
    if (Down()) ink.a *= 0.72f;
    canvas.Text(text_, {kPadding, (r.h - LineHeight(TextStyle::Body)) / 2}, r.w - 2 * kPadding, ink);
}

void WordButton::OnReset() {
    Pressable::OnReset();
    if (Scene* scene = GetScene()) scene->Cancel(std::exchange(saying_, 0));
}

// A background, shown by putting the widget on it, on a piece of a screen that is made up: the evening at the left, and a page
// with writing at the right. So one that lets that through can be told from one that does not, and from none.
class SettingsCard::BackingTile : public Tile {
public:
    explicit BackingTile(Backing backing) : backing_(backing), body_(&Add<WidgetBody>()) {
        SetHeight(kHeight);
        SetGrow(1);
        SetTip(Tr(NameOf(backing)));
    }
    Backing Its() const { return backing_; }
    void Show(const WidgetType& type, WidgetLook look, const json::Value& settings) {
        SetMark(look.background == backing_ ? Mark::Selected : Mark::None);
        look.background = backing_;
        look.corners *= kHeight / (2 * WidgetLook::kMostCorners);
        ShowSmall(type, look, settings, body_);
        // Here it does have a screen behind it.
        static_cast<Miniature&>(*body_->Children().front()).Show(settings, backing_);
    }

protected:
    void OnLayout() override { body_->Arrange(LocalBounds().Inset(backing_ == Backing::None ? 10.0f : 7.0f)); }
    void Paint(Canvas& canvas) override {
        Tile::Paint(canvas);
        constexpr float kIn = 3, kRound = theme::kRadiusControl - kIn;  // what marks the chosen one is round it
        const Rect r = canvas.Snap(LocalBounds().Inset(kIn));
        canvas.FillVertical(r, kRound, Rgb(0x4F6187), Rgb(0xA8705F));
        const Rect page = canvas.Snap(Rect{r.x + r.w * 0.52f, r.y + 4, r.w * 0.48f, r.h - 4});
        // Up to the corner of the screen, which is round.
        canvas.Fill(page, kRound, Rgb(0xF1F0EC));
        canvas.Fill(Rect{page.x, page.y, page.w, page.h - kRound}, 0, Rgb(0xF1F0EC));
        canvas.Fill(Rect{page.x, page.y, page.w - kRound, page.h}, 0, Rgb(0xF1F0EC));
        const float line = 2, each = 5;
        for (int i = 0; page.y + 4 + i * each + line < page.Bottom(); ++i)
            canvas.Fill(Rect{page.x + 4, page.y + 4 + i * each, (page.w - 8) * (i % 3 == 2 ? 0.55f : i % 3 ? 0.9f : 1.0f), line}, 0, Rgb(0x7E818C));
        if (const float light = Light(); light > 0) canvas.Fill(r, kRound, White(0.10f * light));
    }

private:
    static constexpr float kHeight = 48;
    const Backing backing_;
    WidgetBody* const body_;
};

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
    AddBackgrounds(background);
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

// Four in a row, as the styles are, and under them how round they are: grey where there is none.
void SettingsCard::AddBackgrounds(Column& to) {
    constexpr size_t kInARow = 4;
    backings_.clear();
    auto& rows = to.Add<Column>(theme::kGap);
    rows.SetMargin({0, 0, 0, 4});
    Row* row = nullptr;
    for (const Backing backing : kBackings) {
        if (backing == Backing::Cover && !type_.Info().covers) continue;
        if (backings_.size() % kInARow == 0) row = &rows.Add<Row>(theme::kGap);
        auto& tile = row->Add<BackingTile>(backing);
        backings_.push_back(&tile);
        tile.Show(type_, look_, settings_);
    }
    for (size_t i = backings_.size(); i % kInARow; ++i) row->Add<Spacer>();
    auto& corners = AddCorners(to, look_.corners, WidgetLook::kMostCorners, [this](float v, bool done) {
        look_.corners = v;
        Changed(done);
    });
    corners.SetEnabled(look_.background != Backing::None);
    for (BackingTile* tile : backings_)
        tile->onClick = [this, tile, &corners] {
            look_.background = tile->Its();
            corners.SetEnabled(look_.background != Backing::None);
            Changed(true);
        };
}

void SettingsCard::Changed(bool done) {
    for (BackingTile* tile : backings_) tile->Show(type_, look_, settings_);
    presets_->SetNow(Style());
    Call(onChange, look_, settings_, done);
}

void SettingsCard::Show(const WidgetLook& look, json::Value settings) {
    look_ = look;
    settings_ = std::move(settings);
    bar_->More().RemoveAll();
    backings_.clear();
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
