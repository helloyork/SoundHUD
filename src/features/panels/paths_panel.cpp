#include "features/panels/paths_panel.h"

#include <d2d1.h>
#include <wrl/client.h>

#include <algorithm>
#include <map>
#include <utility>

#include "core/tr.h"
#include "features/panels/panel_parts.h"
#include "features/panels/path_lines.h"
#include "ui/canvas.h"
#include "ui/controls.h"
#include "ui/layout.h"
#include "ui/scene.h"
#include "ui/scroll.h"

namespace soundhud {

namespace {

using namespace ui;

constexpr wchar_t kPaths = 0xF003;  // Relationship
constexpr wchar_t kSpeakers = 0xE7F5, kPhone = 0xE717;

// When to look once more at what a headset is mixed in after an app has begun or ceased to use it: Bluetooth takes seconds
// to change over, and Windows is not known to tell about it with every driver.
constexpr double kChangedOver = 5;

constexpr float kBetween = 14;  // from the last row to the line between playing and recording, and from there on
constexpr float kArrow = 7;     // how long the head of an arrow is, and how wide

// ---- an app

// Pressing it opens the list of its output devices, if it can have one of its own.
class AppCell : public MenuButton {
public:
    AppCell() {
        icon_ = &Add<SourceIcon>();
        name_ = &Add<Label>();
        own_ = &Add<Icon>();
    }

    void Bind(const PathApp& app, const DeviceFace& face) {
        const bool on = app.On();
        icon_->Set({app.key, app.name, app.path, app.system}, !on);
        name_->SetText(app.name);
        name_->SetColor(on ? theme::kText : theme::kTextDim);
        // As in App volume: nothing to look at while it follows the default.
        own_->SetVisible(face.state != DeviceFace::State::Default);
        own_->SetGlyph(face.glyph);
        own_->SetColor(face.state == DeviceFace::State::Own ? theme::Accent().bright : theme::kTextDim);
        ownTip_ = face.state == DeviceFace::State::Default ? std::wstring() : face.tip;
        InvalidateLayout();
        Say();
    }

protected:
    void OnLayout() override {
        constexpr float kLeft = 8, kIcon = 20, kRight = 8;
        const Size size = GetSize();
        const float line = LineHeight(TextStyle::Body), right = size.w - kRight - (own_->Visible() ? theme::kIcon + 6 : 0);
        icon_->Arrange({kLeft, (size.h - kIcon) / 2, kIcon, kIcon});
        const float x = kLeft + kIcon + theme::kGap;
        name_->Arrange({x, (size.h - line) / 2, std::max(0.0f, right - x), line});
        own_->Arrange({size.w - kRight - theme::kIcon, (size.h - theme::kIcon) / 2, theme::kIcon, theme::kIcon});
    }
    void Paint(Canvas& canvas) override {
        const Color rest = White(0.045f);
        canvas.Fill(LocalBounds(), theme::kRadiusControl, !menu ? rest : IsOpen() ? theme::kControlHover : Surface(rest, theme::kControlHover, theme::kControlPress));
    }
    void OnHoverChanged() override {
        MenuButton::OnHoverChanged();
        Say();
    }

private:
    void Say() {
        if (!Hovered()) return;
        std::wstring tip = name_->Trimmed() ? name_->Text() : std::wstring();
        if (!ownTip_.empty()) tip += (tip.empty() ? L"" : L"\n") + ownTip_;
        SetTip(std::move(tip));
    }

    SourceIcon* icon_;
    Label* name_;
    Icon* own_;
    std::wstring ownTip_;
};

// ---- a device

// As a tile of the panel Output devices looks, but there is nothing to press.
class DeviceCell : public View {
public:
    DeviceCell() {
        icon_ = &Add<Icon>(wchar_t(0), 20.0f);
        calls_ = &Add<Icon>(kPhone);
        name_ = &Add<Label>(L"", TextStyle::Strong);
        more_ = &Add<Label>(L"", TextStyle::Caption);
        more_->SetWrap(true, 2);
    }

    // `filled`: the accent colour, which one device in the panel can have.
    void Bind(const PathDevice& d, bool filled) {
        const Color ink = filled ? theme::Accent().onFill : theme::kText, dim = filled ? ink.Alpha(0.8f) : theme::kTextDim;
        look_ = filled ? Look::Filled : d.device.IsDefault() ? Look::Outlined : Look::Plain;
        full_ = audio::FullName(d.device);
        icon_->SetGlyph(audio::Glyph(d.device.form));
        icon_->SetColor(ink);
        name_->SetText(d.label.name);
        name_->SetColor(ink);
        more_->SetText(d.note.empty() ? d.label.kind : d.note);
        more_->SetColor(d.note.empty() ? dim : ink);
        noted_ = !d.note.empty();
        callsToo_ = !d.device.IsDefault() && (d.device.roles & audio::kCommunications) != 0;
        calls_->SetVisible(callsToo_);
        calls_->SetColor(dim);
        Invalidate();
        InvalidateLayout();
        Say();
    }
    // What is the matter with it may take a second line; everything else is cut short.
    static float HeightOf(const PathDevice& d, float width) {
        if (d.note.empty()) return kDeviceHeight;
        TextBlock note(d.note, TextStyle::Caption);
        note.SetWrap(true);
        note.SetMaxLines(2);
        return kDeviceHeight + std::max(0.0f, note.Measure(std::max(1.0f, width - kTextLeft - kRight)).h - LineHeight(TextStyle::Caption));
    }

protected:
    bool TakesPointer() const override { return true; }  // for the tip
    void OnHoverChanged() override { Say(); }
    void OnLayout() override {
        const Size size = GetSize();
        const float name = LineHeight(TextStyle::Strong), line = LineHeight(TextStyle::Caption);
        const float more = more_->Text().empty() ? 0 : noted_ ? size.h - kDeviceHeight + line : line;
        const float top = (size.h - name - more) / 2, width = std::max(0.0f, size.w - kTextLeft - kRight);
        icon_->Arrange({12, (size.h - 20) / 2, 20, 20});
        name_->Arrange({kTextLeft, top, std::max(0.0f, width - (callsToo_ ? theme::kIcon + 4 : 0)), name});
        calls_->Arrange({size.w - kRight - theme::kIcon, top + (name - theme::kIcon) / 2, theme::kIcon, theme::kIcon});
        more_->Arrange({kTextLeft, top + name, width, more});
    }
    void Paint(Canvas& canvas) override {
        const Rect r = LocalBounds();
        canvas.Fill(r, theme::kRadiusControl, look_ == Look::Filled ? theme::Accent().fill : theme::kControl);
        if (look_ != Look::Outlined) return;
        constexpr float kLine = 2;
        const Rect path = r.Inset(kLine / 2);
        if (ID2D1SolidColorBrush* brush = canvas.Brush(theme::Accent().bright))
            canvas.D2D()->DrawRoundedRectangle({{path.x, path.y, path.Right(), path.Bottom()}, theme::kRadiusControl - 1, theme::kRadiusControl - 1}, brush, kLine);
    }

private:
    static constexpr float kTextLeft = 42, kRight = 10;
    enum class Look { Plain, Filled, Outlined };

    void Say() {
        if (!Hovered()) return;
        std::wstring tip = name_->Trimmed() || more_->Trimmed() || noted_ ? full_ : std::wstring();
        if (more_->Trimmed() && noted_) tip += L"\n" + more_->Text();
        if (callsToo_) tip += (tip.empty() ? L"" : L"\n") + Tr(Str::DefaultForCommunications);
        SetTip(std::move(tip));
    }

    Icon* icon_;
    Icon* calls_;
    Label* name_;
    Label* more_;
    Look look_ = Look::Plain;
    bool noted_ = false, callsToo_ = false;
    std::wstring full_;
};

// ---- the picture

// Children that are where they were told to be, and that last as long as what they show.
class Field : public View, public Keyed {
public:
    Field() : Keyed(static_cast<View&>(*this)) {}
    void Place(std::vector<Rect> places) {
        places_ = std::move(places);
        InvalidateLayout();
    }

protected:
    void OnLayout() override {
        for (size_t i = 0; i < Children().size() && i < places_.size(); ++i) Children()[i]->Arrange(places_[i]);
    }

private:
    std::vector<Rect> places_;
};

class PathsPicture : public View {
public:
    // The list of an app, and its button.
    std::function<DeviceFace(const PathApp&)> face;
    std::function<MenuButton::Menu(const std::wstring& key)> menu;
    std::function<PathWindow()> window;  // which part of it can be seen

    PathsPicture() {
        apps_ = &Add<Field>();
        devices_ = &Add<Field>();
    }

    void Set(const Paths& paths) {
        paths_ = paths;
        struct App {
            const PathApp* app;
            bool records;
        };
        std::vector<App> apps;
        std::vector<const PathDevice*> devices;
        for (const PathSide* side : {&paths_.playing, &paths_.recording}) {
            for (const PathApp& a : side->apps) apps.push_back({&a, side == &paths_.recording});
            for (const PathDevice& d : side->devices) devices.push_back(&d);
        }
        // An app that plays and records is there twice.
        apps_->Sync<AppCell>(apps, [](const App& a) { return (a.records ? L"<" : L">") + a.app->key; }, [&](AppCell& cell, const App& a) {
            cell.Bind(*a.app, a.records ? DeviceFace() : face(*a.app));
            cell.menu = nullptr;
            if (!a.records && a.app->own.known) cell.menu = [this, key = a.app->key] { return menu(key); };
        });
        devices_->Sync<DeviceCell>(devices, [](const PathDevice* d) { return d->device.id; }, [&](DeviceCell& cell, const PathDevice* d) {
            const bool plays = d >= paths_.playing.devices.data() && d < paths_.playing.devices.data() + paths_.playing.devices.size();
            cell.Bind(*d, plays && d->device.IsDefault());
        });
        Invalidate();
        InvalidateLayout();
    }
    const Paths& Shown() const { return paths_; }

protected:
    Size OnMeasure(Size available) override { return {available.w, Arranged(available.w, {}).height}; }
    void OnLayout() override {
        all_ = Arranged(GetSize().w, window());
        std::vector<Rect> apps = all_.playing.apps, devices = all_.playing.devices;
        for (Rect r : all_.recording.apps) apps.push_back(Lower(r));
        for (Rect r : all_.recording.devices) devices.push_back(Lower(r));
        // Told first and laid out then: what is told later is not looked at until something else changes.
        apps_->Place(std::move(apps));
        devices_->Place(std::move(devices));
        for (Field* field : {apps_, devices_}) field->Arrange(LocalBounds());
        Invalidate();
    }

    void Paint(Canvas& canvas) override {
        if (all_.divider > 0) canvas.Fill(canvas.Snap(Rect{0, all_.divider, Bounds().w, canvas.Hairline()}), 0, theme::kDivider);
        // Those that sound lie on those that do not, and the one that matters most on all of them.
        for (const int strength : {0, 1, 2}) {
            PaintLines(canvas, paths_.playing, all_.playing, 0, false, strength);
            PaintLines(canvas, paths_.recording, all_.recording, all_.below, true, strength);
        }
    }

private:
    struct Places {
        PathPlaces playing, recording;
        float divider = 0;  // where the line between them is, if there are both
        float below = 0;    // where recording begins
        float height = 0;
    };
    Places Arranged(float width, const PathWindow& seen) const {
        Places all;
        const auto place = [&](const PathSide& side, float down) {
            // How high a device is goes by how wide it is, which goes by the width alone.
            std::vector<float> heights(side.devices.size(), kDeviceHeight);
            const PathPlaces first = PlacePaths(side, width, heights);
            for (size_t i = 0; i < heights.size(); ++i) heights[i] = DeviceCell::HeightOf(side.devices[i], first.devices[i].w);
            return PlacePaths(side, width, heights, {seen.top - down, seen.bottom - down});
        };
        all.playing = place(paths_.playing, 0);
        if (all.playing.height > 0 && !paths_.recording.devices.empty()) {
            all.divider = all.playing.height + kBetween;
            all.below = all.divider + kBetween;
        }
        all.recording = place(paths_.recording, all.below);
        all.height = std::max(all.playing.height, all.below + all.recording.height);
        return all;
    }
    Rect Lower(Rect r) const {
        r.y += all_.below;
        return r;
    }

    // `back`: the sound goes from the device to the app. 0 for the lines that are silent, 1 for those that sound, 2 for the
    // one that has brought a headset down.
    static void PaintLines(Canvas& canvas, const PathSide& side, const PathPlaces& places, float down, bool back, int strength) {
        Microsoft::WRL::ComPtr<ID2D1Factory> factory;
        canvas.D2D()->GetFactory(&factory);
        for (size_t a = 0; a < side.apps.size() && a < places.apps.size(); ++a) {
            for (const PathApp::Line& line : side.apps[a].lines) {
                if ((line.call ? 2 : line.on ? 1 : 0) != strength || line.device >= places.devices.size()) continue;
                const Rect &app = places.apps[a], &device = places.devices[line.device];
                constexpr float kOff = 3;  // from the cells
                Point from{app.Right() + kOff, down + app.Center().y}, to{device.x - kOff, down + device.Center().y};
                if (back) std::swap(from, to);
                Arrow(canvas, factory.Get(), from, to, strength == 2 ? 3.5f : strength == 1 ? 2.0f : 1.5f,
                      strength ? theme::Accent().bright : Mix(theme::kBody, White(1), 0.28f));
            }
        }
    }

    // A curve that leaves and arrives level, and ends in a head.
    static void Arrow(Canvas& canvas, ID2D1Factory* factory, Point from, Point to, float width, Color color) {
        const float way = to.x > from.x ? 1.0f : -1.0f, head = kArrow + width, end = to.x - way * head;
        const float middle = (from.x + end) / 2;
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> line, tip;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        ID2D1SolidColorBrush* brush = canvas.Brush(color);
        if (!brush || FAILED(factory->CreatePathGeometry(&line)) || FAILED(line->Open(&sink))) return;
        sink->BeginFigure({from.x, from.y}, D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddBezier({{middle, from.y}, {middle, to.y}, {end, to.y}});
        sink->AddLine({end + way, to.y});  // under the head, so that nothing shows between them
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        if (FAILED(sink->Close())) return;
        sink.Reset();
        canvas.D2D()->DrawGeometry(line.Get(), brush, width);
        if (FAILED(factory->CreatePathGeometry(&tip)) || FAILED(tip->Open(&sink))) return;
        const float half = head / 2;
        sink->BeginFigure({to.x, to.y}, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine({end, to.y - half});
        sink->AddLine({end, to.y + half});
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        if (SUCCEEDED(sink->Close())) canvas.D2D()->FillGeometry(tip.Get(), brush);
    }

    Paths paths_;
    Places all_;
    Field* apps_;
    Field* devices_;
};

// Says when another part of what is in it can be seen.
class PictureScroll : public ScrollView {
public:
    std::function<void()> onMoved;

protected:
    void OnLayout() override {
        Call(onMoved);  // first: what is in it is laid out in here
        ScrollView::OnLayout();
    }
    void OnFrame(double now) override {
        const Moved moved(*this);
        ScrollView::OnFrame(now);
    }
    void OnDrag(const PointerEvent& e) override {
        const Moved moved(*this);
        ScrollView::OnDrag(e);
    }
    bool OnWheel(const PointerEvent& e, float notches) override {
        const Moved moved(*this);
        return ScrollView::OnWheel(e, notches);
    }

private:
    struct Moved {
        explicit Moved(PictureScroll& s) : scroll(s), was(s.ContentOffset().y) {}
        ~Moved() {
            if (scroll.ContentOffset().y != was) Call(scroll.onMoved);
        }
        PictureScroll& scroll;
        const float was;
    };
};

// The picture, and directly below it the button that makes another microphone the default one. The button stays in view
// when the picture does not fit.
class Body : public View {
public:
    PictureScroll* scroll;
    Button* use;

    Body() {
        scroll = &Add<PictureScroll>();
        scroll->Content().SetPadding({theme::kPadding, 0, theme::kPadding, theme::kPadding});
        use = &Add<Button>(L"");
        Offer(L"");
    }
    // Empty: there is none to offer.
    void Offer(std::wstring microphone) {
        use->SetVisible(!microphone.empty());
        if (microphone == microphone_) return;
        microphone_ = std::move(microphone);
        InvalidateLayout();
    }

protected:
    void OnLayout() override {
        const Size size = GetSize();
        const float all = scroll->Measure({size.w, kUnbounded}).h, below = use->Visible() ? theme::kControlHeight + theme::kPadding : 0;
        const bool cut = all > size.h - below;
        const float height = std::max(0.0f, cut && below > 0 ? size.h - below - theme::kGap : std::min(all, size.h - below));
        scroll->Arrange({0, 0, size.w, height});
        if (!use->Visible()) return;
        const float width = std::max(0.0f, size.w - 2 * theme::kPadding);
        Word(width);
        use->Arrange({theme::kPadding, height + (cut ? theme::kGap : 0), width, theme::kControlHeight});
    }

private:
    // Where there is not room for all of it the name is cut short, and not what the button does.
    void Word(float width) {
        const std::wstring all = Tr(Str::UseAsMicrophone, microphone_);
        const auto fits = [&](const std::wstring& words) { return TextBlock(words, TextStyle::Body).Measure(kUnbounded).w <= width - 2 * theme::kPadding; };
        std::wstring words = all, name = microphone_;
        while (name.size() > 1 && !fits(words)) {
            name.pop_back();
            if (IS_HIGH_SURROGATE(name.back())) name.pop_back();
            words = Tr(Str::UseAsMicrophone, name + L"\x2026");
        }
        use->SetText(words);
        use->SetTip(words == all ? std::wstring() : all);
    }

    std::wstring microphone_;
};

// ---- the panel

class PathsPanel : public Panel {
public:
    PathsPanel(Services& services, PathsParts parts)
        : Panel(services, {.id = L"paths",
                           .title = Str::AudioPaths,
                           .railName = Str::RailAudioPaths,
                           .glyph = kPaths,
                           .intent = Intent::Diagnose,
                           .size = {460, 360},
                           .least = {300, 200}}),
          parts_(std::move(parts)) {}

    std::unique_ptr<View> CreateView() override {
        auto content = std::make_unique<Column>();
        body_ = &content->Add<Body>();
        body_->SetGrow(1);
        picture_ = &body_->scroll->Content().Add<PathsPicture>();
        picture_->window = [scroll = body_->scroll] { return PathWindow{scroll->Offset(), scroll->Offset() + scroll->GetSize().h}; };
        body_->scroll->onMoved = [picture = picture_] { picture->InvalidateLayout(); };
        picture_->face = [this](const PathApp& app) { return FaceOf(outputsKnown_ ? app.own : AppDevice(), facts_.outputs, named_); };
        picture_->menu = [this](const std::wstring& key) { return Devices(key); };
        nothing_ = &content->Add<Placeholder>();
        nothing_->SetGrow(1);
        body_->use->onClick = [this] { UseInstead(); };
        if (seen_) Follow();
        return content;
    }

    void DestroyView() override {
        Unfollow();
        body_ = nullptr;
        picture_ = nullptr;
        nothing_ = nullptr;
    }

    void SetSeen(bool seen) override {
        if (std::exchange(seen_, seen) == seen || !picture_) return;
        if (seen) Follow();
        else Unfollow();
    }

    void Refresh() override {
        if (!picture_) return;
        Paths paths = PathsOf(facts_);
        // A device that was chosen counts at once; it stays unless nothing comes of it.
        for (PathApp& app : paths.playing.apps)
            if (const auto chosen = chosen_.find(app.key); chosen != chosen_.end()) app.own = {true, chosen->second, false};
        const bool none = paths.playing.apps.empty() && paths.recording.apps.empty();
        const bool known = sessionsKnown_ && recordersKnown_ && outputsKnown_;
        body_->SetVisible(!none);
        nothing_->SetVisible(none && known);  // until then, nothing is better than a guess
        nothing_->Set(Tr(facts_.outputs.empty() ? Str::NoOutputDevices : Str::NoAppsUsingAudio));
        const auto instead = std::find_if(facts_.inputs.begin(), facts_.inputs.end(), [&](const audio::InputDevice& d) { return d.id == paths.instead; });
        body_->Offer(instead == facts_.inputs.end() ? std::wstring() : audio::InputName(*instead, facts_.inputs));
        body_->use->SetEnabled(!switching_);
        picture_->Set(paths);
    }

private:
    // ---- what happens

    void Follow() {
        alive_ = std::make_shared<int>(0);
        where_.clear();
        turn_ = 0;
        sessions_ = parts_.sessions->Subscribe([this](const audio::Listing& list) {
            facts_.sessions = list;
            sessionsKnown_ = true;
            FollowSessions();
            Refresh();
        });
        watches_.push_back(parts_.recorders->Watch([this](const audio::RecorderList& list) {
            facts_.recorders = list;
            recordersKnown_ = true;
            LookAtHeadsets();
            Refresh();
        }));
        watches_.push_back(parts_.outputs->Watch([this](const audio::OutputList& list) {
            facts_.outputs = list;
            outputsKnown_ = true;
            Refresh();
        }));
        watches_.push_back(parts_.inputs->Watch([this](const audio::InputList& list) {
            facts_.inputs = list;
            Refresh();
        }));
        watches_.push_back(parts_.headsets->Watch([this](const audio::HeadsetList& list) {
            facts_.headsets = list;
            Refresh();
        }));
    }
    void Unfollow() {
        alive_.reset();
        sessions_.reset();
        watches_.clear();
        chosen_.clear();
        switching_ = false;
        if (Scene* scene = body_->GetScene()) scene->Cancel(later_);
        later_ = 0;
    }

    // Windows is asked for the devices of the apps again when one has come or gone, or plays somewhere else than before. There
    // is nothing that tells when somebody changes one elsewhere; while the app plays, that moves its session.
    void FollowSessions() {
        std::vector<Where> where;
        for (const audio::Session& s : facts_.sessions.sessions)
            if (!s.system) where.push_back({s.pid, s.device, s.active});
        std::sort(where.begin(), where.end());
        if (where == where_) return;
        where_ = std::move(where);
        LookAtHeadsets();
        AskRoutes();
    }

    void AskRoutes() {
        std::vector<DWORD> pids;
        for (const Where& w : where_)
            if (pids.empty() || pids.back() != w.pid) pids.push_back(w.pid);
        // Only the answer to the last question counts.
        parts_.routes->Read(std::move(pids), [this, turn = ++turn_, alive = std::weak_ptr<int>(alive_)](const audio::RoutesNow& now) {
            if (alive.expired() || turn != turn_) return;
            facts_.routes = now.routes;
            named_ = now.named;
            Refresh();
        });
    }

    // Now, and once more when a headset has had the time to change over.
    void LookAtHeadsets() {
        parts_.headsets->LookAgain();
        Scene* scene = body_->GetScene();
        if (!scene || facts_.headsets.empty()) return;
        scene->Cancel(later_);
        later_ = scene->After(kChangedOver, [this] {
            later_ = 0;
            parts_.headsets->LookAgain();
        });
    }

    // ---- what the user does

    const PathApp* Find(const std::wstring& key) const {
        for (const PathApp& app : picture_->Shown().playing.apps)
            if (app.key == key) return &app;
        return nullptr;
    }

    MenuButton::Menu Devices(const std::wstring& key) {
        const PathApp* app = Find(key);
        if (!app) return {};
        DeviceMenu menu = MenuOf(app->own, facts_.outputs, named_);
        return {std::move(menu.choices), menu.selected, [this, key, ids = std::move(menu.ids)](int i) { SetDevice(key, ids[static_cast<size_t>(i)]); }};
    }

    void SetDevice(const std::wstring& key, const std::wstring& id) {
        const PathApp* app = picture_ ? Find(key) : nullptr;
        if (!app || app->pids.empty() || (app->own.id == id && !app->own.mixed)) return;
        chosen_[key] = id;
        ui::Notice failed{app->name, Tr(Str::CouldNotSwitch), app->path, kSpeakers, ui::Notice::Tone::Quiet, services_.shell.Foreground()};
        parts_.routes->Set(app->pids, id, [this, key, id, failed, notices = &services_.notices, alive = std::weak_ptr<int>(alive_)](bool ok, const audio::RoutesNow& now) {
            if (!ok) notices->Show(failed);
            if (alive.expired()) return;
            if (const auto chosen = chosen_.find(key); chosen != chosen_.end() && chosen->second == id) chosen_.erase(chosen);  // else another has been since
            for (const auto& [pid, device] : now.routes) facts_.routes[pid] = device;
            AskRoutes();
            Refresh();
        });
        Refresh();
    }

    void UseInstead() {
        const std::wstring id = picture_->Shown().instead;
        const auto device = std::find_if(facts_.inputs.begin(), facts_.inputs.end(), [&](const audio::InputDevice& d) { return d.id == id; });
        if (device == facts_.inputs.end()) return;
        OutputChoice choice = parts_.inputs->Choice();
        choice.Pick(*device);
        switching_ = true;
        parts_.inputs->Switch(std::move(choice), services_.shell.Foreground(), [this, alive = std::weak_ptr<int>(alive_)](unsigned) {
            if (alive.expired()) return;
            switching_ = false;
            Refresh();
        });
        Refresh();
    }

    const PathsParts parts_;

    // What was last known stays from one view to the next, and is corrected a moment after it is shown.
    PathFacts facts_;
    audio::OutputList named_;  // devices that apps have and that need not be there
    bool sessionsKnown_ = false, recordersKnown_ = false, outputsKnown_ = false;
    bool seen_ = true;

    // Only with a view.
    Body* body_ = nullptr;
    PathsPicture* picture_ = nullptr;
    Placeholder* nothing_ = nullptr;

    // Only while that is seen.
    struct Where {
        DWORD pid;
        std::wstring device;
        bool active;
        auto operator<=>(const Where&) const = default;
    };
    std::shared_ptr<int> alive_;
    std::unique_ptr<audio::Subscription> sessions_;
    std::vector<std::shared_ptr<void>> watches_;
    std::vector<Where> where_;  // which process has which device, as Windows was last asked about them
    int turn_ = 0;
    std::map<std::wstring, std::wstring> chosen_;  // by app: the device that was clicked, until Windows has it
    bool switching_ = false;
    Scene::Timer later_ = 0;
};

}  // namespace

std::unique_ptr<Panel> MakePathsPanel(Services& services, PathsParts parts) {
    return std::make_unique<PathsPanel>(services, std::move(parts));
}

}  // namespace soundhud
