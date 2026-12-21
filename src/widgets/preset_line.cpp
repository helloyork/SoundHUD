#include "widgets/preset_line.h"

#include <algorithm>
#include <utility>

#include "core/tr.h"
#include "ui/canvas.h"
#include "ui/scene.h"
#include "widgets/presets.h"

namespace soundhud::widgets {

namespace {

using namespace ui;

constexpr wchar_t kPlus = 0xE710, kMinus = 0xE738;  // Add, Remove
constexpr Size kInList{44, 32}, kOnCard{52, 40};    // on the card four of them and the plus fill the line
constexpr float kBetweenInList = 6, kBetweenOnCard = 7;
constexpr float kBarRoom = 6;  // under them, for the bar that scrolls them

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

PresetTile::PresetTile(const WidgetType& type, WidgetStyle style, Size size) : style_(std::move(style)), body_(&Add<WidgetBody>()) {
    SetSize(size.w, size.h);
    // As round as the background of a widget of the usual height is, in proportion.
    body_->SetBackground(style_.look.background, style_.look.corners * (size.h / (2 * WidgetLook::kMostCorners)));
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
    line->SetSize(kInSight * kInList.w + (kInSight - 1) * kBetweenInList, kInList.h + (scrolls ? kBarRoom : 0));
    // As high as the choice beside it, but for the bar under the presets; and at the right room for the bar of the list.
    line->SetMargin({0, 1, 12, scrolls ? 0.0f : 1.0f});
    line->SetAlign(Align::Start);
    line->Content().SetGap(kBetweenInList);
    for (const WidgetStyle& preset : presets) {
        auto& tile = line->Content().Add<PresetTile>(type, preset, kInList);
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

// The place where the next one will be, or while the present style is one of the user's, what takes that away.
class PresetLine::Place : public Pressable {
public:
    void SetRemoves(bool removes) {
        if (removes == removes_) return;
        removes_ = removes;
        Invalidate();
    }

protected:
    // Not the second click of a double one: the first has kept something, and this one would remove it again.
    void OnPress(const PointerEvent& e) override {
        if (e.clicks == 1) Pressable::OnPress(e);
    }
    void OnRelease(const PointerEvent& e) override {
        if (e.clicks == 1) Pressable::OnRelease(e);
    }
    void Paint(Canvas& canvas) override {
        PaintPlace(canvas, LocalBounds(), Light(), Down(), Surface(White(0), theme::kRowHover, theme::kPress), theme::kIcon, removes_ ? kMinus : kPlus);
    }

private:
    bool removes_ = false;
};

PresetLine::PresetLine(const WidgetType& type)
    : type_(type), list_(&Add<SideScrollView>()), round_(&Add<Tipped>()), place_(&round_->Add<Place>()) {
    list_->Content().SetGap(kBetweenOnCard);
    for (WidgetStyle& style : ReadyMade(type)) AddTile(std::move(style));
    ready_ = tiles_.size();
    Show();
}

Size PresetLine::OnMeasure(Size available) { return {available.w, kOnCard.h + kBarRoom}; }

// The plus comes right after the last one, and where they scroll it stays in sight.
void PresetLine::OnLayout() {
    const Size size = GetSize();
    const float all = tiles_.empty() ? 0 : list_->Measure({kUnbounded, size.h}).w + kBetweenOnCard;
    const float before = std::min(all, size.w - kOnCard.w);
    list_->Arrange({0, 0, std::max(0.0f, before - kBetweenOnCard), size.h});
    round_->Arrange({before, 0, kOnCard.w, kOnCard.h});
    if (const View* preset = std::exchange(wanted_, nullptr)) list_->ScrollIntoView(*preset);
}

void PresetLine::AddTile(WidgetStyle style) {
    auto& tile = list_->Content().Add<PresetTile>(type_, std::move(style), kOnCard);
    tile.SetAlign(Align::Start);
    tile.onClick = [this, &tile] { Call(onUse, WidgetStyle(tile.Style())); };
    tiles_.push_back(&tile);
}

void PresetLine::SetPresets(std::vector<WidgetStyle> presets) {
    wanted_ = nullptr;
    for (; tiles_.size() > ready_; tiles_.pop_back()) list_->Content().Remove(*tiles_.back());
    for (WidgetStyle& preset : presets) AddTile(std::move(preset));
    Show();
}

void PresetLine::SetNow(WidgetStyle now) {
    now_ = std::move(now);
    Show();
}

void PresetLine::Reveal(const View* preset) {
    wanted_ = preset;
    InvalidateLayout();
}

void PresetLine::Show() {
    bool there = false, users = false;
    for (size_t i = 0; i < tiles_.size(); ++i) {
        PresetTile& tile = *tiles_[i];
        const bool its = tile.Style() == now_;
        if (its && tile.GetMark() == Tile::Mark::None) Reveal(&tile);
        tile.SetMark(its ? Tile::Mark::Selected : Tile::Mark::None);
        there |= its;
        users |= its && i >= ready_;
    }
    const bool full = tiles_.size() - ready_ >= Presets::kMost;
    place_->SetRemoves(users);
    place_->SetEnabled(users || (!there && !full));
    place_->onClick = [this, users] {
        if (users) Call(onRemove, WidgetStyle(now_));
        else Call(onKeep);
    };
    round_->SetTip(users   ? Tr(Str::RemovePreset)
                   : there ? Tr(Str::AlreadyAPreset)
                   : full  ? Tr(Str::PresetsAtMost, static_cast<int>(Presets::kMost))
                           : Tr(Str::KeepAsPreset));
}

}  // namespace soundhud::widgets
