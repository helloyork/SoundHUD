#include "widgets/preset_line.h"

#include <algorithm>
#include <utility>

#include "core/tr.h"
#include "ui/canvas.h"
#include "widgets/presets.h"

namespace soundhud::widgets {

namespace {

using namespace ui;

constexpr wchar_t kRemove = 0xE74D;
constexpr float kBetween = 6;   // two presets
constexpr float kBarRoom = 6;   // under them, for the bar that scrolls them
constexpr double kSaid = 2.5;   // seconds

// A few words that can be pressed: for what is seldom wanted, so there is nothing behind them until the pointer comes.
class WordButton : public Pressable {
public:
    explicit WordButton(std::wstring words) : text_(std::move(words), TextStyle::Caption) {}

protected:
    Size OnMeasure(Size) override { return {text_.Measure(kUnbounded).w + 2 * kSide, 28}; }
    void Paint(Canvas& canvas) override {
        const Rect r = LocalBounds();
        canvas.Fill(r, theme::kRadiusControl - 2, Surface(White(0), theme::kHover, theme::kPress));
        canvas.Text(text_, {kSide, (r.h - LineHeight(TextStyle::Caption)) / 2}, r.w - 2 * kSide, Mix(theme::kTextDim, theme::kText, Light()));
    }

private:
    static constexpr float kSide = 8;
    TextBlock text_;
};

// The place where the next one will be.
class PlusPlace : public Pressable {
protected:
    Size OnMeasure(Size) override { return {PresetTile::kWidth, PresetTile::kHeight}; }
    void Paint(Canvas& canvas) override {
        PaintPlace(canvas, LocalBounds(), Light(), Down(), Surface(White(0), theme::kRowHover, theme::kPress), theme::kIcon);
    }
};

// Takes the pointer for the sake of its tip.
class Tipped : public View {
protected:
    bool TakesPointer() const override { return true; }
};

// Those beside a type in the list, which scrolls itself where the window is low: at its end the line leaves the mouse wheel
// to the list.
class LineInList : public SideScrollView {
protected:
    bool OnWheel(const PointerEvent& e, float notches) override {
        const bool atEnd = notches < 0 ? Offset() >= MaxOffset() : Offset() <= 0;
        return !atEnd && SideScrollView::OnWheel(e, notches);
    }
};

}  // namespace

// ---------------------------------------------------------------- one preset

PresetTile::PresetTile(const WidgetType& type, WidgetStyle style) : style_(std::move(style)), body_(&Add<WidgetBody>()) {
    SetSize(kWidth, kHeight);
    // As round as the background of a widget of the usual height is, in proportion.
    body_->SetBackground(style_.look.background, style_.look.corners * (kHeight / (2 * WidgetLook::kMostCorners)));
    body_->SetOpacity(style_.look.opacity);
    auto miniature = type.CreateMiniature();
    // The settings are complete but for what it shows, and no miniature says that.
    miniature->Show(type.Complete(style_.settings));
    body_->SetContent(std::move(miniature));
}

void PresetTile::OnLayout() {
    body_->Arrange(LocalBounds().Inset(style_.look.background ? 4.0f : 6.0f));
}

std::unique_ptr<View> PresetsBeside(const WidgetType& type, const std::vector<WidgetStyle>& presets,
                                    std::function<void(const WidgetStyle&)> choose) {
    constexpr size_t kInSight = 4;
    if (presets.empty()) return nullptr;
    const bool scrolls = presets.size() > kInSight;
    auto line = std::make_unique<LineInList>();
    line->SetSize(kInSight * PresetTile::kWidth + (kInSight - 1) * kBetween, PresetTile::kHeight + (scrolls ? kBarRoom : 0));
    // As high as the choice beside it, but for the bar under the presets; and at the right room for the bar of the list.
    line->SetMargin({0, 1, 12, scrolls ? 0.0f : 1.0f});
    line->SetAlign(Align::Start);
    line->Content().SetGap(kBetween);
    for (const WidgetStyle& preset : presets) {
        auto& tile = line->Content().Add<PresetTile>(type, preset);
        tile.SetAlign(Align::Start);
        tile.onClick = [&tile, choose] {
            const WidgetStyle style = tile.Style();
            if (Scene* scene = tile.GetScene()) scene->ClosePopup();
            choose(style);
        };
    }
    return line;
}

// ---------------------------------------------------------------- on the settings card

// The presets, scrolling where there are many, and right after them the plus, which is always in sight.
class PresetLine::Strip : public View {
public:
    Strip() : list(&Add<SideScrollView>()), plus(&Add<Tipped>()), button(&plus->Add<PlusPlace>()) { list->Content().SetGap(kBetween); }

    SideScrollView* const list;
    View* const plus;
    PlusPlace* const button;
    // One of those in the list, to be brought into sight.
    void Reveal(const View* preset) {
        wanted_ = preset;
        InvalidateLayout();
    }

protected:
    Size OnMeasure(Size available) override { return {available.w, PresetTile::kHeight + kBarRoom}; }
    void OnLayout() override {
        const Size size = GetSize();
        const float all = list->Content().Children().empty() ? 0 : list->Measure({kUnbounded, size.h}).w + kBetween;
        const float before = std::min(all, size.w - PresetTile::kWidth);
        list->Arrange({0, 0, std::max(0.0f, before - kBetween), size.h});
        plus->Arrange({before, 0, PresetTile::kWidth, PresetTile::kHeight});
        if (const View* preset = std::exchange(wanted_, nullptr)) list->ScrollIntoView(*preset);
    }

private:
    const View* wanted_ = nullptr;
};

PresetLine::PresetLine(const WidgetType& type) : type_(type) {
    auto& first = Add<Row>();
    first.SetHeight(theme::kControlHeight);
    name_ = &first.Add<Label>();
    name_->SetGrow(1);
    remove_ = &first.Add<IconButton>(kRemove, 14.0f);
    remove_->SetSize(28, 28);
    remove_->SetQuiet(true);
    remove_->SetTip(Tr(Str::RemovePreset));
    remove_->onClick = [this] { Call(onRemove, WidgetStyle(now_)); };
    auto& copy = first.Add<WordButton>(Tr(Str::CopyStyle));
    copy.onClick = [this] { Call(onCopy); };
    auto& paste = first.Add<WordButton>(Tr(Str::PasteStyle));
    paste.SetMargin({0, 0, -8, 0});  // its words end where the controls above end
    paste.onClick = [this] { Call(onPaste); };

    strip_ = &Add<Strip>();
    plus_ = strip_->plus;
    strip_->button->onClick = [this] { Call(onKeep); };
    ShowName();
    Show();
}

void PresetLine::SetPresets(std::vector<WidgetStyle> presets) {
    Row& row = strip_->list->Content();
    strip_->Reveal(nullptr);
    row.RemoveAll();
    tiles_.clear();
    for (WidgetStyle& preset : presets) {
        auto& tile = row.Add<PresetTile>(type_, std::move(preset));
        tile.SetAlign(Align::Start);
        tile.onClick = [this, &tile] { Call(onUse, WidgetStyle(tile.Style())); };
        tiles_.push_back(&tile);
    }
    Show();
}

void PresetLine::SetNow(WidgetStyle now) {
    now_ = std::move(now);
    Show();
}

void PresetLine::Show() {
    bool kept = false;
    for (PresetTile* tile : tiles_) {
        const bool its = tile->Style() == now_;
        if (its && tile->GetMark() == Tile::Mark::None) strip_->Reveal(tile);
        tile->SetMark(its ? Tile::Mark::Selected : Tile::Mark::None);
        kept |= its;
    }
    remove_->SetVisible(kept && !saying_);
    const bool full = tiles_.size() >= Presets::kMost;
    strip_->button->SetEnabled(!kept && !full);
    plus_->SetTip(kept ? Tr(Str::AlreadyAPreset) : full ? Tr(Str::PresetsAtMost, static_cast<int>(Presets::kMost)) : Tr(Str::KeepAsPreset));
}

void PresetLine::ShowName() {
    name_->SetStyle(TextStyle::Body);
    name_->SetColor(theme::kTextDim);
    name_->SetText(Tr(Str::Presets));
}

void PresetLine::Say(std::wstring words) {
    Scene* const scene = GetScene();
    if (!scene) return;
    scene->Cancel(saying_);
    name_->SetStyle(TextStyle::Caption);
    name_->SetColor(theme::kText);
    name_->SetText(std::move(words));
    saying_ = scene->After(kSaid, [this] {
        saying_ = 0;
        ShowName();
        Show();
    });
    Show();
}

void PresetLine::OnReset() {
    if (Scene* scene = GetScene()) scene->Cancel(std::exchange(saying_, 0));
}

}  // namespace soundhud::widgets
