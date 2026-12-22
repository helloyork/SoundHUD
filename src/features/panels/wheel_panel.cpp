#include "features/panels/wheel_panel.h"

#include <dwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "core/log.h"
#include "core/tr.h"
#include "ui/canvas.h"
#include "ui/controls.h"
#include "ui/layout.h"
#include "ui/scene.h"
#include "ui/scroll.h"
#include "wheel/geometry.h"
#include "wheel/paint.h"

namespace soundhud {

namespace {

using namespace ui;
using wheel::Painter;

constexpr wchar_t kPie = 0xEB05;                      // PieSingle: a round with one sector out
constexpr wchar_t kPlus = 0xE710, kMinus = 0xE738;    // Add, Remove
constexpr float kRing = 2 * Painter::kOuter;          // across, as on the screen
constexpr float kRingLeast = 224;                     // and where its words can still be read
constexpr float kDisc = Painter::kInner - 6;          // the disc in the middle, as the wheel draws it
constexpr float kDragFrom = 4;                        // a hand that clicks moves this much without meaning it

// ---------------------------------------------------------------- the card

// Every function there is for a sector, in two columns.
class FunctionCard : public Card {
public:
    enum class Mark {
        None,
        Here,       // what the sector does now
        Elsewhere,  // another sector does it
    };
    struct Function {
        std::wstring id;
        wheel::Item item;
        Mark mark = Mark::None;
    };
    // Groups with nothing in them are left out.
    FunctionCard(const std::vector<std::vector<Function>>& groups, bool remove)
        : Card(&theme::Surfaces::raised, theme::kRadiusControl + 3, theme::kPopupShadow) {
        SetPadding(kAround);
        SetWidth(2 * kCell + kGapBetween + 2 * kAround);
        list_ = &Add<ScrollView>();
        list_->SetGrow(1);
        for (const std::vector<Function>& group : groups) {
            if (group.empty()) continue;
            Grid& grid = NextGroup(kCell);
            for (const Function& f : group) {
                auto& cell = AddCell(grid, f.id, f.item.glyph, f.item.iconText, f.item.label, f.mark);
                cell.onClick = [this, id = f.id] { Call(onChoose, id); };
            }
        }
        if (!remove) return;
        auto& cell = AddCell(NextGroup(2 * kCell), L"remove", kMinus, L"", Tr(Str::RemoveSector), Mark::None);
        cell.onClick = [this] { Call(onRemove); };
    }

    std::function<void(const std::wstring& id)> onChoose;
    std::function<void()> onRemove;

    // The middle of each cell that can be seen, in the window.
    std::vector<std::pair<std::wstring, Point>> Places() const {
        std::vector<std::pair<std::wstring, Point>> places;
        for (const auto& [id, cell] : cells_)
            if (const Point at = cell->WindowBounds().Center(); list_->WindowBounds().Contains(at)) places.emplace_back(id, at);
        return places;
    }

private:
    static constexpr float kAround = 5, kCell = 148, kCellHeight = 34, kGapBetween = 2;

    class Cell : public ListRow {
    public:
        Cell(wchar_t glyph, const std::wstring& iconText, const std::wstring& name, Mark mark) : ListRow(8) {
            SetPadding({6, 0, 8, 0});
            SetCurrent(mark == Mark::Here);
            const Color ink = mark == Mark::Elsewhere ? theme::kTextFaint : theme::kText;
            auto& icon = Add<Icon>(glyph, theme::kIcon, mark == Mark::Here ? LiveColor(BrightAccent) : ink);
            icon.SetIconText(iconText);
            icon.SetWidth(28);  // A/B is that wide
            name_ = &Add<Label>(name);
            name_->SetColor(ink);
            name_->SetGrow(1);
        }

    protected:
        void OnLayout() override {
            ListRow::OnLayout();
            SetTip(name_->Trimmed() ? name_->Text() : L"");  // a scene can have a name of any length
        }

    private:
        Label* name_;
    };

    Grid& NextGroup(float least) {
        if (!cells_.empty()) list_->Content().Add<Divider>().SetMargin(4);
        return list_->Content().Add<Grid>(least, kCellHeight, kGapBetween);
    }
    Cell& AddCell(Grid& grid, const std::wstring& id, wchar_t glyph, const std::wstring& iconText, const std::wstring& name, Mark mark) {
        Cell& cell = grid.Add<Cell>(glyph, iconText, name, mark);
        cells_.emplace_back(id, &cell);
        return cell;
    }

    ScrollView* list_;
    std::vector<std::pair<std::wstring, Cell*>> cells_;
};

// ---------------------------------------------------------------- the ring

class Ring : public View {
public:
    Ring() { middle_ = &Add<Middle>(*this); }

    // `more`: there is room for another one.
    void Show(std::vector<wheel::Item> items, bool more) {
        BreakOff();
        while (sectors_.size() > items.size()) {
            Remove(*sectors_.back());
            sectors_.pop_back();
        }
        while (sectors_.size() < items.size()) sectors_.push_back(&Add<Sector>(*this, static_cast<int>(sectors_.size())));
        items_ = std::move(items);
        middle_->SetVisible(more);
        InvalidateLayout();
        Invalidate();
    }
    // The sector whose card is open stays lit; -1 for none.
    void SetChanging(int sector) {
        if (std::exchange(changing_, sector) != sector) Invalidate();
    }

    std::function<void(int sector, const Rect& at)> onSector;  // clicked; `at` is where its symbol and name are in the window
    std::function<void(int from, int to)> onSwap;
    std::function<void(const Rect& at)> onAdd;

protected:
    void OnLayout() override {
        const Rect room = LocalBounds().Inset(Insets{theme::kPadding, 0, theme::kPadding, theme::kPadding});
        // As large as on the screen where there is room for it, and whole where there is not.
        k_ = std::clamp(std::min(room.w, room.h) / kRing, 0.0f, 1.0f);
        centre_ = {SnapToPixel(room.Center().x, Scale()), SnapToPixel(room.Center().y, Scale())};
        for (size_t i = 0; i < sectors_.size(); ++i) {
            const Point at = PlaceOf(static_cast<int>(i));
            const float w = Painter::kItemWidth * k_, h = Painter::kItemHeight * k_;
            sectors_[i]->Arrange({at.x - w / 2, at.y - h / 2, w, h});
        }
        const float r = kDisc * k_;
        middle_->Arrange({centre_.x - r, centre_.y - r, 2 * r, 2 * r});
    }

    // Not where their symbols and names are, but all of each sector, as on the wheel.
    View* HitTest(Point p) override {
        if (!Visible()) return nullptr;
        if (const int i = SectorAt(p); i >= 0) return sectors_[static_cast<size_t>(i)];
        const bool inside = std::hypot(p.x - centre_.x, p.y - centre_.y) <= kDisc * k_;
        return inside && middle_->Visible() ? middle_ : nullptr;
    }

    void Paint(Canvas& canvas) override {
        if (!GetPainter(canvas)) return;
        const Color accent = theme::Accent().fill;
        wheel::PaintState s;
        s.items = &items_;
        s.selected = Lit();
        s.accent = {accent.r, accent.g, accent.b, 1};
        s.empty = held_;
        s.shadow = false;
        InItsSize(canvas, centre_, [&](ID2D1DeviceContext* dc) { painter_.Paint(dc, {0, 0}, s); });
    }

    // What is in the hand, over everything else.
    void PaintOver(Canvas& canvas) override {
        if (held_ < 0 || !GetPainter(canvas)) return;
        const float w = kHeldWidth * k_, h = kHeldHeight * k_;
        const Point at{canvas.Snap(inHand_.x), canvas.Snap(inHand_.y)};
        canvas.Body(canvas.Snap(Rect{at.x - w / 2, at.y - h / 2, w, h}), theme::kRadiusControl, theme::Surface().raised, theme::kPopupShadow);
        InItsSize(canvas, at, [&](ID2D1DeviceContext* dc) { painter_.PaintItem(dc, {0, 0}, items_[static_cast<size_t>(held_)], true); });
    }
    float PaintOutset() const override { return theme::kPopupShadow.Extent(); }

    void OnReset() override {
        held_ = over_ = -1;
    }

private:
    static constexpr float kHeldWidth = Painter::kItemWidth + 8, kHeldHeight = Painter::kItemHeight + 2;

    class Sector : public View {
    public:
        Sector(Ring& ring, int index) : ring_(ring), index_(index) { SetTip(Tr(Str::ChangeSector)); }

    protected:
        bool TakesPointer() const override { return true; }
        // It can be moved: that is what the four arrows say, and the tip says what a click does.
        Cursor CursorAt(Point) const override { return ring_.sectors_.size() > 1 ? Cursor::Move : Cursor::Arrow; }
        void OnHoverChanged() override { ring_.Invalidate(); }
        void OnPress(const PointerEvent& e) override {
            pressedAt_ = e.window;
            carried_ = false;
        }
        void OnDrag(const PointerEvent& e) override {
            const Point by = e.window - pressedAt_;
            if (!carried_ && std::hypot(by.x, by.y) > kDragFrom && ring_.sectors_.size() > 1) {
                carried_ = true;  // it is no click any more
                ring_.Take(index_);
            }
            if (carried_) ring_.Carry(by, e.window);
        }
        void OnRelease(const PointerEvent& e) override {
            if (std::exchange(carried_, false)) return ring_.Drop();
            if (ring_.SectorAt(e.window - ring_.ToWindow({})) == index_) Call(ring_.onSector, index_, WindowBounds());
        }
        void OnCancel() override {
            carried_ = false;
            ring_.BreakOff();
        }
        bool OnEscape() override { return ring_.BreakOff(); }
        void OnReset() override { carried_ = false; }

    private:
        Ring& ring_;
        const int index_;
        Point pressedAt_;       // in the window
        bool carried_ = false;  // it was dragged since it was pressed
    };

    class Middle : public Pressable {
    public:
        explicit Middle(Ring& ring) : ring_(ring) {
            SetTip(Tr(Str::AddSector));
            onClick = [this] { Call(ring_.onAdd, WindowBounds()); };
        }

    protected:
        void Paint(Canvas& canvas) override {
            const Rect r = LocalBounds();
            canvas.Circle(r.Center(), r.w / 2, Surface(White(0), theme::Surface().hover, theme::Surface().press));
            Color ink = Mix(theme::kTextDim, theme::kText, Light());
            if (Down()) ink.a *= 0.7f;
            canvas.Glyph(kPlus, r, 24, ink);
        }

    private:
        Ring& ring_;
    };

    Point PlaceOf(int sector) const {
        const D2D1_POINT_2F at = Painter::Place({0, 0}, sector, static_cast<int>(sectors_.size()));
        return {centre_.x + at.x * k_, centre_.y + at.y * k_};
    }

    // The sector at this point of the view: none in the middle or beside the ring.
    int SectorAt(Point p) const {
        const float x = p.x - centre_.x, y = p.y - centre_.y, away = std::hypot(x, y);
        if (away < Painter::kInner * k_ || away > Painter::kOuter * k_) return -1;
        return wheel::SectorFromAngle(wheel::AngleOf(x, y), static_cast<int>(sectors_.size()));
    }

    int Lit() const {
        if (held_ >= 0) return over_;
        if (changing_ >= 0) return changing_;
        for (size_t i = 0; i < sectors_.size(); ++i)
            if (sectors_[i]->Hovered()) return static_cast<int>(i);
        return -1;
    }

    // ---- a sector in the hand

    void Take(int sector) {
        held_ = sector;
        over_ = -1;
        Invalidate();
    }
    // `by`: how far the pointer is from where it was pressed. What it holds goes with it as far as the panel goes.
    void Carry(Point by, Point window) {
        if (held_ < 0) return;
        const Point from = PlaceOf(held_);
        const float w = kHeldWidth * k_ / 2, h = kHeldHeight * k_ / 2;
        const Rect all = LocalBounds();
        inHand_ = {std::clamp(from.x + by.x, w, std::max(w, all.w - w)), std::clamp(from.y + by.y, h, std::max(h, all.h - h))};
        over_ = SectorAt(window - ToWindow({}));
        if (over_ == held_) over_ = -1;
        Invalidate();
    }
    void Drop() {
        const int from = std::exchange(held_, -1), to = std::exchange(over_, -1);
        Invalidate();
        if (from >= 0 && to >= 0) Call(onSwap, from, to);
    }
    // Back to where it was. False when nothing is in the hand.
    bool BreakOff() {
        if (held_ < 0) return false;
        held_ = over_ = -1;
        Invalidate();
        return true;
    }

    // ---- drawing

    // What the painter makes belongs to one Direct2D factory, and there is another when the graphics device has been lost.
    bool GetPainter(Canvas& canvas) {
        Microsoft::WRL::ComPtr<ID2D1Factory> factory;
        canvas.D2D()->GetFactory(&factory);
        if (factory == factory_) return true;
        Microsoft::WRL::ComPtr<ID2D1Factory1> factory1;
        Microsoft::WRL::ComPtr<IDWriteFactory> dwrite;
        if (FAILED(factory.As(&factory1)) ||
            FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dwrite.GetAddressOf()))) ||
            !painter_.Init(factory1.Get(), dwrite.Get()))
            return false;
        factory_ = factory;
        return true;
    }
    // With (0, 0) at this point, and everything as large as the ring is here.
    template <class F>
    void InItsSize(Canvas& canvas, Point at, F paint) {
        ID2D1DeviceContext* dc = canvas.D2D();
        D2D1_MATRIX_3X2_F before;
        dc->GetTransform(&before);
        dc->SetTransform(D2D1::Matrix3x2F::Scale(k_, k_) * D2D1::Matrix3x2F::Translation(at.x, at.y) * before);
        paint(dc);
        dc->SetTransform(before);
    }

    std::vector<wheel::Item> items_;
    std::vector<Sector*> sectors_;  // one for each item
    Middle* middle_;
    float k_ = 1;   // how large it is, in parts of what it is on the screen
    Point centre_;  // in the view
    int changing_ = -1;
    int held_ = -1, over_ = -1;  // the sector in the hand, and the one that it would swap with
    Point inHand_;               // the middle of what is in the hand, in the view
    Painter painter_;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
};

// ---------------------------------------------------------------- the panel

class WheelPanel : public Panel {
public:
    WheelPanel(Services& services, std::shared_ptr<Sectors> sectors, std::shared_ptr<Scenes> scenes)
        : Panel(services, {.id = kWheelPanel,
                           .title = Str::Wheel,
                           .glyph = kPie,
                           .intent = Intent::Settings,
                           // The whole ring as it is on the screen, and where its words can still be read.
                           .size = {kRing + 2 * theme::kPadding, 40 + kRing + theme::kPadding},
                           .least = {kRingLeast + 2 * theme::kPadding, 40 + kRingLeast + theme::kPadding}}),
          sectors_(std::move(sectors)),
          scenes_(std::move(scenes)) {}

    std::unique_ptr<View> CreateView() override {
        auto ring = std::make_unique<Ring>();
        ring_ = ring.get();
        ring_->onSector = [this](int sector, const Rect& at) { OpenCard(sector, at); };
        ring_->onAdd = [this](const Rect& at) { OpenCard(-1, at); };
        ring_->onSwap = [this](int from, int to) { sectors_->Set(Swapped(sectors_->Ids(), static_cast<size_t>(from), static_cast<size_t>(to))); };
        watch_ = sectors_->Watch([this] { Refresh(); });
        // A scene has another name, or there is one more or one less: a card that is open does not have that.
        scenesWatch_ = scenes_->Watch([this] {
            if (!ring_ || Shown() == shown_) return;
            CloseCard();
            Refresh();
        });
        return ring;
    }

    std::unique_ptr<View> CreateBar() override {
        auto bar = std::make_unique<Row>();
        reset_ = &bar->Add<Button>(L"");
        reset_->SetHeight(28);
        reset_->onClick = [this] { sectors_->CanUndo() ? sectors_->Undo() : sectors_->Reset(); };
        return bar;
    }

    void DestroyView() override {
        watch_.reset();
        scenesWatch_.reset();
        ring_ = nullptr;
        reset_ = nullptr;
        card_ = nullptr;
        sectors_->Forget();
    }

    void Refresh() override {
        if (!ring_ || !reset_) return;
        shown_ = Shown();
        const WheelIds& ids = sectors_->Ids();
        ring_->Show(DescribeSectors(ids, services_.settings.Root(), Actions(), nullptr), ids.size() < kMostSectors);
        reset_->SetText(Tr(sectors_->CanUndo() ? Str::UndoReset : Str::ResetWheel));
        reset_->SetVisible(sectors_->CanUndo() || !sectors_->AreDefault());
    }

private:
    // The names and symbols of all single scenes there are: what can change while the panel is open.
    std::vector<std::wstring> Shown() const {
        std::vector<std::wstring> all;
        for (const SoundScene& s : scenes_->All()) all.push_back(s.id + L"\n" + s.Label() + L"\n" + s.Glyph());
        return all;
    }

    // Beside what was clicked. Without a sector (-1) it is for one more.
    void OpenCard(int sector, const Rect& at) {
        Scene* scene = ring_ ? ring_->GetScene() : nullptr;
        const WheelIds ids = sectors_->Ids();
        if (!scene || sector >= static_cast<int>(ids.size())) return;
        const json::Value& settings = services_.settings.Root();
        std::vector<std::vector<FunctionCard::Function>> groups;
        for (const WheelIds& group : SectorGroups(settings)) {
            std::vector<FunctionCard::Function>& functions = groups.emplace_back();
            for (const std::wstring& id : group) {
                using Mark = FunctionCard::Mark;
                const bool there = std::find(ids.begin(), ids.end(), id) != ids.end();
                if (there && sector < 0) continue;
                const bool here = sector >= 0 && ids[static_cast<size_t>(sector)] == id;
                functions.push_back({id, PlainSector(id, settings), here ? Mark::Here : there ? Mark::Elsewhere : Mark::None});
            }
        }
        auto content = std::make_unique<FunctionCard>(groups, sector >= 0 && ids.size() > kFewestSectors);
        content->onChoose = [this, sector](const std::wstring& id) {
            CloseCard();
            sectors_->Set(sector < 0 ? WithOneMore(sectors_->Ids(), id) : WithFunction(sectors_->Ids(), static_cast<size_t>(sector), id));
        };
        content->onRemove = [this, sector] {
            CloseCard();
            sectors_->Set(Without(sectors_->Ids(), static_cast<size_t>(sector)));
        };
        FunctionCard* card = content.get();
        scene->OpenPopup(std::move(content), at, theme::kPopupShadow,
                         [this] {
                             card_ = nullptr;
                             if (ring_) ring_->SetChanging(-1);
                         },
                         Scene::Opens::Beside);
        card_ = card;
        ring_->SetChanging(sector);
        scene->Layout();
        std::wstring places;
        for (const auto& [id, p] : card->Places())
            places += Fmt(L"%ls%ls %d,%d", places.empty() ? L"" : L"; ", id.c_str(), static_cast<int>(std::lround(p.x * scene->Scale())),
                          static_cast<int>(std::lround(p.y * scene->Scale())));
        Log(L"wheel card: %ls", places.c_str());
    }
    void CloseCard() {
        if (card_ && ring_ && ring_->GetScene()) ring_->GetScene()->ClosePopup();
    }

    const std::shared_ptr<Sectors> sectors_;
    const std::shared_ptr<Scenes> scenes_;

    // Only with a view.
    std::shared_ptr<void> watch_, scenesWatch_;
    Ring* ring_ = nullptr;
    Button* reset_ = nullptr;
    FunctionCard* card_ = nullptr;  // while it is open
    std::vector<std::wstring> shown_;
};

}  // namespace

std::unique_ptr<Panel> MakeWheelPanel(Services& services, std::shared_ptr<Sectors> sectors, std::shared_ptr<Scenes> scenes) {
    return std::make_unique<WheelPanel>(services, std::move(sectors), std::move(scenes));
}

}  // namespace soundhud
