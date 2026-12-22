#include "features/panels/scenes_panel.h"

#include <algorithm>
#include <array>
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

namespace soundhud {

namespace {

using namespace ui;

constexpr wchar_t kEdit = 0xE70F, kBack = 0xE72B, kRemove = 0xE74D;
constexpr float kTileWidth = 98, kTileHeight = 68;  // at least this wide
constexpr double kUpdated = 1.5;                     // seconds for which a button says that it has done it

// A picture and a name: a scene, or what one may be called.
class SceneTile : public Tile {
public:
    SceneTile() {
        auto& all = Add<Column>();
        all.SetPadding({12, 10, 10, 7});
        icon_ = &all.Add<Row>().Add<Icon>(wchar_t(0), 24.0f);
        all.Add<View>().SetGrow(1);
        name_ = &all.Add<Label>(L"", TextStyle::Strong);
    }
    void Bind(wchar_t glyph, const std::wstring& name, Mark mark, std::wstring more = {}) {
        icon_->SetGlyph(glyph);
        name_->SetText(name);
        more_ = std::move(more);
        SetMark(mark);
        OnLook();
        Say();
    }

protected:
    void OnLayout() override {
        Tile::OnLayout();
        Say();
    }
    void OnLook() override {
        icon_->SetColor(InkIcon());
        name_->SetColor(Ink());
    }

private:
    void Say() { SetTip(!name_->Trimmed() ? more_ : more_.empty() ? name_->Text() : name_->Text() + L"\n" + more_); }

    Icon* icon_;
    Label* name_;
    std::wstring more_;
};

class AddTile : public Pressable {
protected:
    void Paint(Canvas& canvas) override {
        PaintPlace(canvas, LocalBounds(), Light(), Down(), Surface(White(0), theme::Surface().rowHover, theme::Surface().press));
    }
};

// One of the parts of a scene: what it is, what the scene has for it, and whether it has that.
class PartLine : public Row {
public:
    explicit PartLine(Str name) : Row(12.0f) {
        SetHeight(theme::kControlHeight);
        auto& label = Add<Label>(Tr(name));
        label.SetColor(theme::kTextDim);
        value_ = &Add<Label>();
        value_->SetTextAlign(TextAlign::Far);
        value_->SetGrow(1);
        toggle_ = &Add<Toggle>();
        toggle_->onChange = [this](bool on) { Call(onSwitch, on); };
    }
    std::function<void(bool on)> onSwitch;

    void Bind(bool has, const std::wstring& value, const std::wstring& more) {
        value_->SetText(value);
        value_->SetTipWhenTrimmed(more.empty());
        if (!more.empty()) value_->SetTip(more);
        toggle_->SetOn(has);
    }

private:
    Label* value_;
    Toggle* toggle_;
};

// A button that is nothing but a picture, with the body of one that has words.
class PictureButton : public Pressable {
public:
    explicit PictureButton(wchar_t glyph, Color ink = theme::kText) : glyph_(glyph), ink_(ink) { SetSize(44, theme::kControlHeight); }
    void SetGlyph(wchar_t glyph) {
        if (std::exchange(glyph_, glyph) != glyph) Invalidate();
    }

protected:
    void Paint(Canvas& canvas) override {
        const Rect r = LocalBounds();
        const theme::Surfaces& s = theme::Surface();
        canvas.Fill(r, theme::kRadiusControl, Surface(s.control, s.controlHover, s.controlPress));
        canvas.Glyph(glyph_, r, theme::kIcon, ink_.Alpha(ink_.a * (Down() ? 0.72f : 1)));
    }

private:
    wchar_t glyph_;
    const Color ink_;
};

// Does something once, in a while, unless it is out of sight by then. Takes no room.
class Later : public View {
public:
    void Do(double seconds, std::function<void()> then) {
        Scene* scene = GetScene();
        if (!scene) return;
        scene->Cancel(timer_);
        timer_ = scene->After(seconds, [this, then = std::move(then)] {
            timer_ = 0;
            then();
        });
    }

protected:
    Size OnMeasure(Size) override { return {}; }
    void OnReset() override {
        if (Scene* scene = GetScene()) scene->Cancel(timer_);
        timer_ = 0;
    }

private:
    Scene::Timer timer_ = 0;
};

// What is in the panel: one of these at a time, in all the room there is.
class Pages : public View {
public:
    void Show(const View& page) {
        for (const auto& child : Children())
            if (dynamic_cast<ScrollView*>(child.get())) child->SetVisible(child.get() == &page);
    }

protected:
    void OnLayout() override {
        for (const auto& child : Children()) child->Arrange(LocalBounds());
    }
};

// The names of the apps and how loud they are, as far as a tip has room for them.
std::wstring Names(const SoundScene& scene) {
    constexpr size_t kMost = 12;
    std::wstring text;
    const std::vector<SoundScene::App>& apps = *scene.apps;
    for (size_t i = 0; i < apps.size() && i < kMost; ++i) {
        const SoundScene::App& app = apps[i];
        text += (i ? L"\n" : L"") + (app.system ? Tr(Str::SystemSounds) : !app.name.empty() ? app.name : app.path);
        if (app.muted.value_or(false)) text += L"  " + Tr(Str::MutedValue);
        else if (app.volume) text += Fmt(L"  %.0f%%", *app.volume * 100);
    }
    return apps.size() > kMost ? text + L"\n\x2026" : text;
}

class ScenesPanel : public Panel {
public:
    ScenesPanel(Services& services, std::shared_ptr<Scenes> scenes)
        : Panel(services, {.id = L"scenes",
                           .title = Str::Scenes,
                           .glyph = kScenesGlyph,
                           .intent = Intent::Control,
                           .size = {344, 274},    // all that a scene has, or three lines of tiles
                           .least = {280, 160}}),  // the name of a scene on the title bar; two tiles side by side, and the beginning of the next line
          scenes_(std::move(scenes)) {}

    std::unique_ptr<View> CreateView() override {
        auto pages = std::make_unique<Pages>();
        pages_ = pages.get();

        tiles_ = &pages_->Add<TileList>(kTileWidth, kTileHeight);
        tiles_->Content().SetPadding({theme::kPadding, 0, theme::kPadding, theme::kPadding});
        auto& add = tiles_->Tiles().Add<AddTile>();
        add.SetTip(Tr(Str::AddScene));
        add.onClick = [this] { Show(Page::Choose); };

        choose_ = &pages_->Add<TileList>(kTileWidth, kTileHeight);
        choose_->Content().SetPadding({theme::kPadding, 0, theme::kPadding, theme::kPadding});

        edit_ = &pages_->Add<ScrollView>();
        Column& lines = edit_->Content();
        lines.SetPadding({theme::kPadding, 0, theme::kPadding, theme::kPadding});
        lines.SetGap(4);
        constexpr Str kNames[] = {Str::OutputDevice, Str::MasterVolume, Str::InputDevice, Str::Microphone, Str::AppVolume};
        for (size_t i = 0; i < parts_.size(); ++i) {
            parts_[i] = &lines.Add<PartLine>(kNames[i]);
            parts_[i]->onSwitch = [this, part = kSceneParts[i]](bool on) { Switch(part, on); };
        }
        auto& buttons = lines.Add<Row>(theme::kGap);
        buttons.SetMargin({0, 8, 0, 0});
        icon_ = &buttons.Add<PictureButton>(kScenesGlyph);
        icon_->SetTip(Tr(Str::SceneIcon));
        icon_->onClick = [this] { Show(Page::Icon); };
        update_ = &buttons.Add<Button>(Tr(Str::UpdateToCurrent));
        update_->SetGrow(1);
        update_->onClick = [this] { Update(); };
        auto& remove = buttons.Add<PictureButton>(kRemove, theme::kOff);
        remove.SetTip(Tr(Str::Remove));
        remove.onClick = [this] {
            const std::wstring id = std::exchange(id_, {});
            Show(Page::Tiles);
            scenes_->Remove(id, services_.shell.Foreground());
        };
        later_ = &pages_->Add<Later>();

        alive_ = std::make_shared<int>(0);
        watch_ = scenes_->Watch([this] { Refresh(); });
        return pages;
    }

    std::unique_ptr<View> CreateBar() override {
        auto bar = std::make_unique<Row>(4.0f);
        which_ = &bar->Add<DropDown>();
        which_->SetCompact(true);
        which_->SetMaxWidth(150);
        which_->SetGrow(1);
        which_->onSelect = [this](int i) {
            if (i < 0 || i >= static_cast<int>(shown_.size()) || shown_[i].id == id_) return;
            id_ = shown_[i].id;
            taken_ = {};
            updated_ = false;
            Refresh();
        };
        way_ = &bar->Add<IconButton>(kEdit, 14.0f);
        way_->SetSize(28, 28);
        way_->SetQuiet(true);
        way_->onClick = [this] { Go(); };
        return bar;
    }

    void DestroyView() override {
        alive_.reset();
        watch_.reset();
        pages_ = nullptr;
        tiles_ = choose_ = nullptr;
        edit_ = nullptr;
        parts_ = {};
        icon_ = nullptr;
        update_ = nullptr;
        later_ = nullptr;
        which_ = nullptr;
        way_ = nullptr;
        page_ = Page::Tiles;
        taken_ = {};
        updated_ = false;
    }

    void Refresh() override {
        if (!pages_ || !way_) return;
        shown_ = scenes_->All();
        const auto edited = std::find_if(shown_.begin(), shown_.end(), [&](const SoundScene& s) { return s.id == id_; });
        if (edited == shown_.end() && (page_ == Page::Edit || page_ == Page::Icon)) page_ = Page::Tiles;
        const bool choosing = page_ == Page::Choose || page_ == Page::Icon;
        pages_->Show(page_ == Page::Tiles ? *tiles_ : choosing ? *choose_ : static_cast<const View&>(*edit_));
        which_->SetVisible(page_ == Page::Edit);
        way_->SetVisible(choosing || !shown_.empty());
        way_->SetGlyph(choosing ? kBack : kEdit);
        way_->SetTint(page_ == Page::Edit ? std::optional<LiveColor>(BrightAccent) : std::nullopt);
        way_->SetTip(Tr(choosing ? Str::Back : Str::EditScenes));
        if (page_ == Page::Tiles) RefreshTiles();
        else if (choosing) RefreshChoices(page_ == Page::Icon ? edited->icon : nullptr);
        else RefreshParts(*edited);
    }

private:
    enum class Page {
        Tiles,
        Choose,  // what the new one is called
        Edit,    // the parts of one
        Icon,    // and another picture for it
    };

    void Show(Page page) {
        page_ = page;
        taken_ = {};
        updated_ = false;
        Refresh();
    }

    // The button on the title bar: into what can be changed and out of it, and back from the pictures.
    void Go() {
        switch (page_) {
        case Page::Tiles: {
            const std::wstring on = scenes_->On();
            id_ = on.empty() ? scenes_->Last() : on;
            return Show(Page::Edit);
        }
        case Page::Icon: return Show(Page::Edit);
        default: return Show(Page::Tiles);
        }
    }

    void RefreshTiles() {
        const std::wstring on = scenes_->On();
        tiles_->Sync<SceneTile>(
            shown_, [](const SoundScene& s) { return s.id; },
            [&](SceneTile& tile, const SoundScene& s) {
                tile.Bind(s.Glyph(), s.Label(), s.id == on ? Tile::Mark::Chosen : Tile::Mark::None, WordsFor(s));
                tile.onClick = [this, id = s.id] { scenes_->Toggle(id, services_.shell.Foreground()); };
            });
    }

    void RefreshChoices(const SceneIcon* now) {
        choose_->Sync<SceneTile>(
            SceneIcons(), [](const SceneIcon& i) { return std::wstring(i.id); },
            [&](SceneTile& tile, const SceneIcon& icon) {
                tile.Bind(icon.glyph, Tr(icon.name), &icon == now ? Tile::Mark::Selected : Tile::Mark::None);
                tile.onClick = [this, &icon] {
                    if (page_ == Page::Icon) {
                        scenes_->SetIcon(id_, icon);
                        Show(Page::Edit);
                    } else {
                        scenes_->Add(icon);
                        Show(Page::Tiles);
                    }
                };
            });
    }

    void RefreshParts(const SoundScene& scene) {
        std::vector<Choice> choices;
        int selected = -1;
        for (const SoundScene& s : shown_) {
            if (s.id == id_) selected = static_cast<int>(choices.size());
            choices.push_back({s.Label(), s.Glyph()});
        }
        which_->SetChoices(std::move(choices));
        which_->SetSelected(selected);
        for (size_t i = 0; i < parts_.size(); ++i) {
            const ScenePart part = kSceneParts[i];
            std::wstring more;
            if (part == ScenePart::Volume && scene.volume) more = scene.volume->device.name;
            if (part == ScenePart::Apps && scene.apps) more = Names(scene);
            parts_[i]->Bind(scene.Has(part), WordsFor(scene, part), more);
        }
        icon_->SetGlyph(scene.Glyph());
        update_->SetEnabled(std::any_of(std::begin(kSceneParts), std::end(kSceneParts), [&](ScenePart p) { return scene.Has(p); }));
        update_->SetText(Tr(updated_ ? Str::Updated : Str::UpdateToCurrent));
    }

    void Switch(ScenePart part, bool on) {
        std::optional<SoundScene>& taken = taken_[static_cast<size_t>(part)];
        if (!on) {
            taken = scenes_->Find(id_);
            scenes_->RemovePart(id_, part);
        } else if (taken) {
            scenes_->PutBack(id_, *std::exchange(taken, {}), part);
        } else {
            scenes_->AddPart(id_, part);
        }
    }

    void Update() {
        scenes_->Update(id_, [this, id = id_, alive = std::weak_ptr<int>(alive_)] {
            if (alive.expired() || id != id_) return;
            updated_ = true;
            Refresh();
            later_->Do(kUpdated, [this] {
                updated_ = false;
                Refresh();
            });
        });
    }

    const std::shared_ptr<Scenes> scenes_;
    std::vector<SoundScene> shown_;

    // Only with a view.
    Page page_ = Page::Tiles;
    std::wstring id_;  // the scene that can be changed
    // What was switched off since the page came up: switched on again, it is what it was.
    std::array<std::optional<SoundScene>, std::size(kSceneParts)> taken_;
    bool updated_ = false;
    Pages* pages_ = nullptr;
    TileList *tiles_ = nullptr, *choose_ = nullptr;
    ScrollView* edit_ = nullptr;
    std::array<PartLine*, std::size(kSceneParts)> parts_{};
    PictureButton* icon_ = nullptr;
    Button* update_ = nullptr;
    Later* later_ = nullptr;
    DropDown* which_ = nullptr;
    IconButton* way_ = nullptr;
    std::shared_ptr<int> alive_;
    std::shared_ptr<void> watch_;
};

}  // namespace

std::unique_ptr<Panel> MakeScenesPanel(Services& services, std::shared_ptr<Scenes> scenes) {
    return std::make_unique<ScenesPanel>(services, std::move(scenes));
}

}  // namespace soundhud
