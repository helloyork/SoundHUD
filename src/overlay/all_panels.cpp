#include "overlay/all_panels.h"

#include "ui/canvas.h"
#include "ui/controls.h"
#include "ui/scroll.h"

namespace soundhud::overlay {

namespace {

using namespace ui;

constexpr float kWidth = 236, kAround = 5;
constexpr float kRowHeight = 34, kStar = 28;
constexpr wchar_t kStarGlyph = 0xE734, kStarFilled = 0xE735;

}  // namespace

// Not disabled when the rail is full, or nothing would say why it does nothing.
class AllPanels::StarButton : public Pressable {
public:
    StarButton() { SetSize(kStar, kStar); }
    void Set(Star state) {
        state_ = state;
        SetTip(Tr(state == Star::Off      ? Str::ShowOnRail
                  : state == Star::On     ? Str::RemoveFromRail
                  : state == Star::NoRoom ? Str::NoRoomOnScreen
                                          : Str::RailFull));
        Invalidate();
    }
    Star State() const { return state_; }

protected:
    void Paint(Canvas& canvas) override {
        const Rect r = LocalBounds();
        const Color accent = theme::Accent().bright;
        if (state_ == Star::Full) return canvas.Glyph(kStarGlyph, r, theme::kIcon, White(0.16f));
        canvas.Fill(r, theme::kRadiusControl, Surface(White(0), theme::Surface().hover, theme::Surface().press));
        Color ink = state_ == Star::On       ? accent
                    : state_ == Star::NoRoom ? Mix(accent.Alpha(0.40f), accent.Alpha(0.7f), Light())
                                             : Mix(theme::kTextFaint, theme::kText, Light());
        if (Down()) ink.a *= 0.7f;
        canvas.Glyph(state_ == Star::Off ? kStarGlyph : kStarFilled, r, theme::kIcon, ink);
    }

private:
    Star state_ = Star::Off;
};

class AllPanels::Row : public ListRow {
public:
    explicit Row(Panel& panel) : ListRow(12), panel(panel) {
        SetPadding({10, 0, 3, 0});
        SetHeight(kRowHeight);
        icon_ = &Add<Icon>(panel.Info().glyph, theme::kIcon);
        name_ = &Add<Label>(Tr(panel.Info().title));
        name_->SetGrow(1);
        star = &Add<StarButton>();
    }
    // As on the rail: an open panel is bright and has a fill, the others are dim. The fill alone is what the pointer makes too.
    void SetOpen(bool open) {
        SetCurrent(open);
        icon_->SetColor(open ? theme::kText : theme::kTextDim);
        name_->SetColor(open ? theme::kText : theme::kTextDim);
    }
    Panel& panel;
    StarButton* star;

protected:
    // Pressed on All, dragged here and let go of.
    void OnDrop(const PointerEvent&) override { Call(onClick); }

private:
    Icon* icon_;
    Label* name_;
};

AllPanels::AllPanels(const std::vector<Line>& lines) : Card(&theme::Surfaces::raised, theme::kRadiusControl + 3, theme::kPopupShadow) {
    SetPadding(kAround);
    SetMinWidth(kWidth);
    list_ = &Add<ScrollView>();
    list_->SetGrow(1);
    for (const Line& line : lines) {
        if (!rows_.empty() && rows_.back()->panel.Info().intent != line.panel->Info().intent) list_->Content().Add<Divider>().SetMargin(4);
        Row& row = list_->Content().Add<Row>(*line.panel);
        row.onClick = [this, &panel = *line.panel] { Call(onClick, panel); };
        row.star->onClick = [this, &panel = *line.panel, star = row.star] {
            if (star->State() != Star::Full) Call(onStar, panel, star->State() == Star::Off);
        };
        rows_.push_back(&row);
    }
    Set(lines);
}

void AllPanels::Set(const std::vector<Line>& lines) {
    for (size_t i = 0; i < rows_.size() && i < lines.size(); ++i) {
        rows_[i]->SetOpen(lines[i].open);
        rows_[i]->star->Set(lines[i].star);
    }
}

std::vector<AllPanels::Place> AllPanels::Places() const {
    std::vector<Place> places;
    const Rect seen = list_->WindowBounds();
    for (const Row* row : rows_) {
        const Rect line = row->WindowBounds(), star = row->star->WindowBounds();
        if (seen.Contains(line.Center())) places.push_back({row->panel.Info().id, {(line.x + star.x) / 2, line.Center().y}, star.Center()});
    }
    return places;
}

}  // namespace soundhud::overlay
