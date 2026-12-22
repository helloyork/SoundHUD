#include "widgets/panel.h"

#include <string>
#include <vector>

#include "ui/canvas.h"
#include "ui/controls.h"
#include "ui/layout.h"
#include "ui/scroll.h"
#include "widgets/frame.h"
#include "widgets/preset_line.h"

namespace soundhud::widgets {

namespace {

using namespace ui;

constexpr wchar_t kPin = 0xE718, kMonitor = 0xE7F4;
constexpr float kTileWidth = 150, kTileHeight = 84, kLook = 46;

// One widget: what it looks like, and whose sound it shows.
class WidgetTile : public Tile {
public:
    WidgetTile() {
        look_ = &Add<WidgetBody>();
        about_ = &Add<Label>(L"", TextStyle::Caption);
        bring_ = &Add<IconButton>(kMonitor);
        bring_->SetQuiet(true);
        bring_->SetTip(Tr(Str::MoveToThisDisplay));
        bring_->onClick = [this] { Call(onBring); };
    }
    std::function<void()> onBring;

    void Bind(const Host::Entry& entry, bool shown) {
        WidgetLook look = entry.look;
        look.corners *= kLook / (2 * WidgetLook::kMostCorners);  // as round as at the usual height, in proportion
        ShowSmall(*entry.type, look, entry.settings, look_);
        about_->SetText(entry.summary);
        SetMark(entry.selected ? Mark::Selected : Mark::None);
        // On another monitor: faint, with a monitor on it that brings it here.
        const bool elsewhere = shown && !entry.here;
        SetFaint(elsewhere);
        look_->SetOpacity(elsewhere ? 0.45f : 1);
        bring_->SetVisible(elsewhere);
        // While they are hidden there is nothing on the screen that could be set up.
        SetEnabled(shown);
    }

protected:
    void OnLayout() override {
        constexpr float kSide = 10, kTop = 10, kButton = 28;
        const Size size = GetSize();
        const float line = LineHeight(TextStyle::Caption), end = bring_->Visible() ? size.w - 4 - kButton : size.w - kSide;
        look_->Arrange({kSide, kTop, size.w - 2 * kSide, kLook});
        about_->Arrange({kSide, size.h - 7 - line, end - kSide, line});
        bring_->Arrange({end, size.h - 1 - kButton, kButton, kButton});
        SetTip(about_->Measure({kUnbounded, line}).w > end - kSide ? about_->Text() : L"");
    }
    void OnLook() override { about_->SetColor(InkDim()); }
    // One that cannot be clicked does not look as if it could.
    void OnHoverChanged() override {
        if (onClick || !Hovered()) Tile::OnHoverChanged();
    }
    void OnPress(const PointerEvent& e) override {
        if (onClick) Tile::OnPress(e);
    }

private:
    WidgetBody* look_;
    Label* about_;
    IconButton* bring_;
};

// The place among the tiles where the next one will be. Asks which, in a list under it: the types, each with its presets.
class AddTile : public MenuButton {
protected:
    void Paint(Canvas& canvas) override {
        PaintPlace(canvas, LocalBounds(), Light(), Down(), Surface(White(0), theme::Surface().rowHover, theme::Surface().press));
    }
};

class WidgetsPanel : public Panel {
public:
    WidgetsPanel(Services& services, Host& host)
        : Panel(services, {.id = kPanelId,
                           .title = Str::Widgets,
                           .glyph = kPin,
                           .intent = Intent::Watch,
                           .size = {340, 231},
                           .least = {180, 139},
                           .onRail = true}),
          host_(host) {}

    std::unique_ptr<View> CreateView() override {
        auto tiles = std::make_unique<TileList>(kTileWidth, kTileHeight);
        tiles_ = tiles.get();
        tiles_->Content().SetPadding({theme::kPadding, 0, theme::kPadding, theme::kPadding});
        auto& add = tiles_->Tiles().Add<AddTile>();
        add.SetTip(Tr(Str::AddWidget));
        add.menu = [this] {
            MenuButton::Menu menu;
            for (const auto& type : host_.Types().All()) menu.choices.push_back({Tr(type->Info().name), type->Info().glyph});
            const auto typeAt = [this](int i) -> const WidgetType& { return *host_.Types().All()[static_cast<size_t>(i)]; };
            menu.onSelect = [this, typeAt](int i) { host_.Add(typeAt(i)); };
            menu.beside = [this, typeAt](int i) {
                const WidgetType& type = typeAt(i);
                return PresetsBeside(type, host_.PresetsOf(type), [this, &type](const WidgetStyle& preset) { host_.Add(type, &preset); });
            };
            return menu;
        };
        host_.onChanged = [this] { Refresh(); };
        return tiles;
    }

    std::unique_ptr<View> CreateBar() override {
        auto shown = std::make_unique<Toggle>(host_.Shown());
        shown_ = shown.get();
        shown_->SetTip(Tr(Str::ShowWidgets));
        shown_->onChange = [this](bool on) { host_.SetShown(on); };
        return shown;
    }

    void DestroyView() override {
        host_.onChanged = nullptr;
        tiles_ = nullptr;
        shown_ = nullptr;
    }

    void Refresh() override {
        // As the overlay goes, the widgets leave it first. What is said about them stays as it is while it fades.
        if (!host_.OnOverlay()) return;
        const bool shown = host_.Shown();
        const std::vector<Host::Entry> entries = host_.Entries();
        shown_->SetVisible(!entries.empty());
        shown_->SetOn(shown);
        tiles_->Sync<WidgetTile>(entries, [](const Host::Entry& e) { return std::to_wstring(e.id); },
                                 [&](WidgetTile& tile, const Host::Entry& e) {
                                     tile.Bind(e, shown);
                                     tile.onClick = nullptr;
                                     if (shown && e.here) tile.onClick = [this, id = e.id, selected = e.selected] { host_.Select(selected ? 0 : id); };
                                     tile.onBring = [this, id = e.id] { host_.BringHere(id); };
                                 });
    }

private:
    Host& host_;
    TileList* tiles_ = nullptr;
    Toggle* shown_ = nullptr;
};

}  // namespace

std::unique_ptr<Panel> MakeWidgetsPanel(Services& services, Host& host) {
    return std::make_unique<WidgetsPanel>(services, host);
}

}  // namespace soundhud::widgets
