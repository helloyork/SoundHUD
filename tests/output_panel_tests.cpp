#include "features/panels/output_panel.h"

#include "check.h"
#include "fake_formats.h"
#include "fake_outputs.h"
#include "features/panels/device_line.h"
#include "painted.h"
#include "panel_stage.h"
#include "posted.h"

using namespace soundhud;
using audio::DeviceForm;
using audio::OutputDevice;

namespace {

const OutputDevice kSpeakers{L"s", L"扬声器", L"Realtek(R) Audio", DeviceForm::Speakers};
const OutputDevice kHeadphones{L"h", L"头戴式耳机", L"WH-1000XM5", DeviceForm::Headphones};
const OutputDevice kMonitor{L"m", L"UHD Monitor", L"NVIDIA High Definition Audio", DeviceForm::Display};

struct Bench {
    Bench() {
        RegisterOutput(around.services, actions, outputs);
        around.shell.front = reinterpret_cast<HWND>(0x30);
    }
    ~Bench() { stage = nullptr; }
    void Open() {
        stage = nullptr;
        if (!panel) panel = MakeOutputPanel(around.services, outputs, formats);
        stage = std::make_unique<PanelStage>(*panel);
        system->Tell();
        formats->Tell();
        stage->scene.Layout();
    }
    // The line of the current device, if it is there.
    ui::DropDown* Format() { return FindView<ui::DropDown>(*stage->content); }
    ui::Toggle* Exclusive() { return FindView<ui::Toggle>(*stage->content); }
    // What its list offers.
    std::vector<ui::View*> Entries() {
        std::vector<ui::View*> entries;
        if (ui::Layer* popup = stage->scene.Popup())
            for (const auto& e : FindView<ui::ScrollView>(popup->Root())->Content().Children()) entries.push_back(e.get());
        return entries;
    }
    ui::Tile& Tile(const std::wstring& id) {
        return *static_cast<ui::Tile*>(FindView<ui::TileList>(*stage->content)->RowFor(id));
    }
    // A place on it that is not one of its buttons.
    ui::Point On(const std::wstring& id) {
        const ui::Rect r = Tile(id).WindowBounds();
        return {r.x + 60, r.Bottom() - 20};
    }
    void Press(const std::wstring& id) { stage->Click(On(id)); }
    void Point(const std::wstring& id) {
        stage->scene.PointerMove(On(id));
        stage->scene.Layout();
    }
    // The button in the corner, if it is there.
    ui::IconButton* Corner(const std::wstring& id) { return FindView<ui::IconButton>(Tile(id)); }
    // The one tile that is marked as in use.
    std::wstring Marked() {
        std::wstring marked;
        for (const OutputDevice& d : system->devices)
            if (Tile(d.id).GetMark() == ui::Tile::Mark::Chosen) marked += d.id;
        return marked;
    }
    // Releases on the sector, and returns the device it has switched to.
    std::wstring Release() {
        system->switchedTo.clear();
        actions.Find(L"output")->Run(nullptr);
        HandlePosted();
        return system->switchedTo.empty() ? L"" : system->switchedTo.back();
    }

    const UiThread ui;
    Surroundings around;
    std::shared_ptr<FakeOutputs> system = std::make_shared<FakeOutputs>();
    std::shared_ptr<Outputs> outputs = std::make_shared<Outputs>(around.services, system);
    std::shared_ptr<FakeFormats> formats = std::make_shared<FakeFormats>();
    Actions actions;
    std::unique_ptr<Panel> panel;
    std::unique_ptr<PanelStage> stage;
};

// The tip of the innermost thing at this place that has one.
std::wstring TipAt(ui::View& in, ui::Point at) {
    std::wstring tip;
    for (ui::View* v : FindViews<ui::View>(in))
        if (!v->Tip().empty() && v->WindowBounds().Contains(at)) tip = v->Tip();
    return tip;
}

}  // namespace

TEST(OutputPanelHasATileForEachDeviceAndMarksTheCurrentOne) {
    Bench b;
    b.system->Set({kSpeakers, kHeadphones, kMonitor, {L"x", L"", L"USB Audio"}}, L"s");
    b.Open();
    using Lines = std::vector<std::wstring>;
    CHECK(Texts(b.Tile(L"s")) == (Lines{L"Realtek(R) Audio", L"扬声器"}));
    CHECK(Texts(b.Tile(L"m")) == (Lines{L"UHD Monitor", L"显示器"}));
    CHECK(Texts(b.Tile(L"x")) == (Lines{L"USB Audio"}));
    CHECK(b.Marked() == L"s");
    // Two side by side at the usual size, all in view.
    CHECK(b.Tile(L"m").Bounds().w >= 150 && FindView<ui::TileList>(*b.stage->content)->MaxOffset() == 0);
}

// The one in use has a trace of the accent, an edge of it and its icon in it; and so it has when the wheel leaves it out. No other
// tile has any of that.
TEST(OutputPanelShowsWhichOneIsInUse) {
    ui::InEveryLook({0x0078D4, 0xE81123, 0xFFB900}, [] {
        Bench b;
        b.system->Set({kSpeakers, kHeadphones, kMonitor}, L"h");
        for (const bool skipped : {false, true}) {
            b.outputs->SetSkipped(L"h", skipped);
            b.Open();
            const ui::Painted p(b.stage->scene);
            const ui::theme::Surfaces& s = ui::theme::Surface();
            const ui::Color accent = ui::Readable(ui::theme::Accent().bright, s.chosen);
            for (const wchar_t* id : {L"s", L"h", L"m"}) {
                const ui::Rect r = b.Tile(id).WindowBounds(), icon{r.x + 12, r.y + 12, 24, 24};
                const ui::Color body = p.At({r.x - 4, r.Center().y});
                const bool current = id == std::wstring(L"h");
                CHECK(p.Has(r, body, current ? s.chosen : s.control, current ? s.chosenEdge : s.controlEdge));
                CHECK(current ? p.Count(icon, accent) > 15 : p.Count(icon, accent) == 0);
                CHECK(p.Count(r, OnGround(p.At({r.x + 5, r.Center().y}), ui::theme::kText)) > 40);  // its name
            }
        }
    });
}

TEST(OutputPanelMarksTheDeviceForCallsWhenItIsAnother) {
    Bench b;
    b.system->Set({kSpeakers, kHeadphones}, L"s", L"h");
    b.Open();
    const auto calls = [&](const wchar_t* id) -> ui::View* {
        for (ui::View* v : FindViews<ui::View>(b.Tile(id)))
            if (v->Tip() == L"通话设备") return v;
        return nullptr;
    };
    CHECK(b.Marked() == L"s" && calls(L"h") && !calls(L"s"));
    // It is a part of the tile: pressing it is pressing that, which brings the calls along.
    b.stage->Click(*calls(L"h"));
    HandlePosted();
    b.stage->scene.Layout();
    CHECK(b.system->switchedTo == std::vector<std::wstring>{L"h"} && b.Marked() == L"h");
    CHECK(!calls(L"h") && !calls(L"s"));
}

TEST(OutputPanelSwitchesToTheTileThatIsPressed) {
    Bench b;
    b.system->Set({kSpeakers, kHeadphones, kMonitor}, L"s");
    b.outputs->SetSkipped(L"h", true);  // that is for the sector only
    b.Open();
    b.Press(L"h");
    HandlePosted();
    CHECK(b.system->switchedTo == std::vector<std::wstring>{L"h"});
    CHECK(b.around.notices.shown.size() == 1 && b.around.notices.shown[0].title == L"WH-1000XM5");
    CHECK(b.around.notices.shown[0].text.empty() && b.around.notices.shown[0].window == reinterpret_cast<HWND>(0x30));
    b.system->Tell();
    CHECK(b.Marked() == L"h");

    // The one it is already, and one the system refuses.
    b.Press(L"h");
    HandlePosted();
    CHECK(b.system->switchedTo.size() == 1 && b.around.notices.shown.back().text == L"当前设备" && b.Marked() == L"h");
    b.system->refuse = true;
    b.Press(L"m");
    HandlePosted();
    CHECK(b.around.notices.shown.back().text == L"切换失败" && b.Marked() == L"h");
}

TEST(OutputPanelMarksTheTileAtOnceAndTakesItBackWhenItFails) {
    Bench b;
    b.system->Set({kSpeakers, kHeadphones, kMonitor}, L"s");
    b.system->wait = true;
    b.Open();
    b.Press(L"h");
    CHECK(b.Marked() == L"h" && b.system->switchedTo.empty());
    b.system->Tell();  // about something else, before it is done
    CHECK(b.Marked() == L"h");
    b.Press(L"m");  // changed their mind
    CHECK(b.Marked() == L"m");
    b.system->Finish();
    HandlePosted();
    // Right without waiting for the system to tell.
    CHECK(b.Marked() == L"m" && b.system->switchedTo == (std::vector<std::wstring>{L"h", L"m"}));
    b.system->Tell();
    CHECK(b.Marked() == L"m");

    b.system->refuse = true;
    b.Press(L"s");
    CHECK(b.Marked() == L"s");
    b.system->Finish();
    HandlePosted();
    CHECK(b.Marked() == L"m" && b.around.notices.shown.back().text == L"切换失败");

    // Unplugged before its turn comes.
    b.system->refuse = false;
    b.Press(L"s");
    b.system->Set({kHeadphones, kMonitor}, L"m");
    CHECK(b.Marked() == L"m");
    b.system->Finish();
    HandlePosted();
    CHECK(b.Marked() == L"m" && b.around.notices.shown.back().text == L"已断开");

    // Put away before it is done.
    b.Press(L"h");
    b.stage->Hide();
    b.system->Finish();
    HandlePosted();
    b.stage->Run(0.5);
    CHECK(b.system->switchedTo.back() == L"h");
    b.Open();
    CHECK(b.Marked() == L"h");
}

TEST(OutputPanelRotationIsObeyedByTheSectorAtOnce) {
    Bench b;
    b.system->Set({kSpeakers, kHeadphones, kMonitor}, L"s");
    b.Open();
    CHECK(b.Release() == L"m" && b.Release() == L"h" && b.Release() == L"s");
    b.system->Tell();
    // The button is there for the pointer.
    CHECK(!b.Corner(L"m"));
    b.Point(L"m");
    CHECK(b.Corner(L"m") && b.Corner(L"m")->Tip() == L"从轮盘切换中排除" && !b.Corner(L"h"));
    b.system->switchedTo.clear();
    b.stage->Click(*b.Corner(L"m"));
    HandlePosted();
    CHECK(b.system->switchedTo.empty());  // it is not a press on the tile
    CHECK(b.outputs->Skipped() == std::vector<std::wstring>{L"m"});
    CHECK(b.Release() == L"h" && b.Release() == L"s");
    // Left out, it stays, wherever the pointer goes.
    b.system->Tell();
    b.Point(L"h");
    CHECK(b.Corner(L"m") && b.Corner(L"m")->Tip() == L"加入轮盘切换");
    b.stage->Click(*b.Corner(L"m"));
    CHECK(b.outputs->Skipped().empty() && b.Corner(L"m")->Tip() == L"从轮盘切换中排除" && b.Release() == L"m");
    b.Point(L"h");
    CHECK(!b.Corner(L"m"));

    // What the file says is what the tiles show.
    b.outputs->SetSkipped(L"h", true);
    b.Open();
    CHECK(b.Corner(L"h") && !b.Corner(L"s"));
}

TEST(OutputPanelHasTheFullNameForATipWhenItIsCut) {
    Bench b;
    const OutputDevice interface_{L"i", L"Line 1/2", L"Focusrite Scarlett 18i20 USB Audio Interface"};
    b.system->Set({kSpeakers, interface_}, L"s");
    b.Open();
    b.Point(L"i");
    CHECK(TipAt(*b.stage->content, b.On(L"i")) == L"Line 1/2 (Focusrite Scarlett 18i20 USB Audio Interface)");
    b.Point(L"s");
    CHECK(TipAt(*b.stage->content, b.On(L"s")).empty());
}

TEST(OutputPanelWithoutDevicesSaysSoAndFollowsThem) {
    Bench b;
    b.Open();
    b.system->Set({}, L"");
    b.stage->scene.Layout();
    CHECK(Texts(*b.stage->content) == std::vector<std::wstring>{L"无输出设备"});
    b.system->Set({kSpeakers}, L"s");
    b.stage->scene.Layout();
    CHECK(!Says(*b.stage->content, L"无输出设备") && b.Marked() == L"s");
    b.system->Set({kSpeakers, kHeadphones}, L"h");
    CHECK(b.Marked() == L"h");
}

TEST(OutputPanelWatchesTheDevicesOnlyWhileItIsSeen) {
    Bench b;
    b.system->Set({kSpeakers}, L"s");
    b.panel = MakeOutputPanel(b.around.services, b.outputs, b.formats);
    b.panel->Start();
    CHECK(b.system->Watchers() == 0);
    b.panel->Stop();
    b.Open();
    CHECK(b.system->Watchers() == 1);
    b.stage->Run(1);
    CHECK(!b.stage->scene.WantsFrame() && b.stage->scene.NextTimer() < 0);
    b.stage->Hide();
    CHECK(b.system->Watchers() == 0);
}

// ---- the line of the current device

namespace {

const audio::DeviceSettings kCd{{44100, 16, 16}, 2, 3, true}, kStudio{{48000, 24, 24}, 2, 3, false};
const std::vector<audio::SampleFormat> kOffer{{44100, 16, 16}, {44100, 24, 24}, {48000, 16, 16}, {48000, 24, 24}, {192000, 24, 24}};

}  // namespace

TEST(FormatsAreWrittenAsPeopleSayThem) {
    CHECK(FormatWords({44100, 16}) == L"44.1 kHz，16 位" && FormatWords({48000, 24}) == L"48 kHz，24 位");
    CHECK(FormatWords({176400, 32}) == L"176.4 kHz，32 位" && FormatWords({22050, 16}) == L"22.05 kHz，16 位");
    CHECK(FormatWords({11025, 8}) == L"11.025 kHz，8 位" && FormatWords({8000, 16}) == L"8 kHz，16 位");
    CHECK(TrIn(Language::English, Str::SampleFormatWords, L"44.1", 16) == L"44.1 kHz, 16-bit");
}

TEST(FormatMenuIsInOrderAndHasTheCurrentOne) {
    FormatMenu menu = MenuOf({{48000, 16}, {44100, 24}, {44100, 16}}, {44100, 24});
    CHECK(menu.formats == (std::vector<audio::SampleFormat>{{44100, 16}, {44100, 24}, {48000, 16}}) && menu.selected == 1);
    // Set to something that the driver does not say it takes.
    menu = MenuOf({{44100, 16}, {96000, 16}}, {48000, 32});
    CHECK(menu.formats.size() == 3 && menu.selected == 1 && menu.formats[1].bits == 32);
    menu = MenuOf({}, {48000, 16});
    CHECK(menu.formats.size() == 1 && menu.selected == 0);
    menu = MenuOf(kOffer, {});
    CHECK(menu.formats.size() == 5 && menu.selected == -1);
}

TEST(OutputPanelSaysWhatTheCurrentDeviceIsSetTo) {
    Bench b;
    b.formats->devices = {{L"s", kCd}, {L"h", kStudio}};
    b.system->Set({kSpeakers, kHeadphones, kMonitor, {L"x", L"", L"USB Audio"}}, L"s");
    b.Open();
    CHECK(b.Format()->Text() == L"44.1 kHz，16 位" && b.Format()->Tip() == audio::FullName(kSpeakers));
    CHECK(b.Exclusive()->On() && Says(*b.stage->content, L"独占模式"));
    // All four devices are still in view.
    CHECK(FindView<ui::TileList>(*b.stage->content)->MaxOffset() == 0);
    // It goes with the default device.
    b.Press(L"h");
    HandlePosted();
    b.formats->Tell();
    CHECK(b.Format()->Text() == L"48 kHz，24 位" && !b.Exclusive()->On() && b.formats->Watchers() == 1);
    // Somebody changes it in the Sound control panel.
    b.formats->devices[L"h"] = {{96000, 24, 32}, 2, 3, true};
    b.formats->Tell();
    CHECK(b.Format()->Text() == L"96 kHz，24 位" && b.Exclusive()->On());
    CHECK(b.formats->asked == 0);  // nobody has opened the list
    // No device, no line.
    b.system->Set({}, L"");
    CHECK(!b.Format() && !b.Exclusive() && b.formats->Watchers() == 0);
    b.stage->Hide();
}

TEST(OutputPanelLineFitsTheNarrowestPanel) {
    Bench b;
    b.formats->devices = {{L"s", {{176400, 24, 24}, 2, 3, true}}};
    b.system->Set({kSpeakers}, L"s");
    b.panel = MakeOutputPanel(b.around.services, b.outputs, b.formats);
    for (const ui::Size size : {b.panel->Info().size, b.panel->Info().least}) {
        b.stage = std::make_unique<PanelStage>(*b.panel, size, 1.0f);
        b.system->Tell();
        b.formats->Tell();
        b.stage->scene.Layout();
        const ui::Rect all = b.stage->content->WindowBounds(), format = b.Format()->WindowBounds(), toggle = b.Exclusive()->WindowBounds();
        CHECK(FindView<ui::TileList>(*b.stage->content)->MaxOffset() == 0);
        CHECK(format.x >= all.x && toggle.Right() <= all.Right() - 10 && toggle.Bottom() <= all.Bottom());
        CHECK(format.Right() < toggle.x || format.Bottom() <= toggle.y);
        CHECK(Says(*b.stage->content, L"独占模式"));
        b.stage = nullptr;
    }
}

TEST(OutputPanelAsksTheDeviceWhenItsListIsOpenedForTheFirstTime) {
    Bench b;
    b.formats->devices = {{L"s", kCd}, {L"h", kStudio}};
    b.formats->offers = {{L"s", kOffer}, {L"h", {{48000, 24, 24}}}};
    b.system->Set({kSpeakers, kHeadphones}, L"s");
    b.Open();
    b.formats->wait = true;
    b.stage->Click(*b.Format());
    CHECK(!b.stage->scene.Popup());
    b.formats->Finish();
    HandlePosted();
    CHECK(b.formats->asked == 1 && b.Entries().size() == 5);
    b.stage->Click(*b.Entries()[3]);
    b.formats->Finish();
    HandlePosted();
    CHECK((b.formats->set == std::vector<audio::SampleFormat>{{48000, 24}}) && b.Format()->Text() == L"48 kHz，24 位");
    // From now on it knows.
    b.stage->Click(*b.Format());
    CHECK(b.formats->asked == 1 && b.Entries().size() == 5);
    b.stage->scene.ClosePopup();

    // Another device is another question, and an answer about the one before is not for it.
    b.Open();
    b.stage->Click(*b.Format());
    b.Press(L"h");
    HandlePosted();
    b.formats->Tell();
    b.formats->Finish();
    HandlePosted();
    CHECK(!b.stage->scene.Popup() && b.formats->asked == 2);
    // The pointer has left before the answer came: no list comes up by itself.
    b.stage->Click(*b.Format());
    b.stage->scene.PointerMove({1, 1});
    b.formats->Finish();
    HandlePosted();
    CHECK(!b.stage->scene.Popup() && b.formats->asked == 3);
    b.stage->Click(*b.Format());
    CHECK(b.Entries().size() == 1);
}

TEST(OutputPanelShowsAFormatAtOnceAndTakesItBackWhenItIsRefused) {
    Bench b;
    b.formats->devices = {{L"s", kCd}};
    b.formats->offers = {{L"s", kOffer}};
    b.system->Set({kSpeakers}, L"s");
    b.Open();
    const auto choose = [&](int i) {
        b.stage->Click(*b.Format());
        HandlePosted();
        b.stage->Click(*b.Entries()[i]);
    };
    b.stage->Click(*b.Format());
    HandlePosted();
    b.stage->scene.ClosePopup();
    b.formats->wait = true;
    choose(3);
    CHECK(b.Format()->Text() == L"48 kHz，24 位" && b.formats->set.empty());
    b.formats->Tell();  // the old one once more, before it is done
    CHECK(b.Format()->Text() == L"48 kHz，24 位" && b.around.notices.shown.empty());
    choose(0);  // changed their mind twice: what was passed over never gets to the device
    choose(4);
    b.formats->Finish();
    HandlePosted();
    CHECK(b.Format()->Text() == L"192 kHz，24 位");
    b.formats->Finish();
    HandlePosted();
    CHECK((b.formats->set == std::vector<audio::SampleFormat>{{48000, 24}, {192000, 24}}));
    CHECK(b.Format()->Text() == L"192 kHz，24 位" && b.around.notices.shown.empty());

    b.formats->refuse = true;
    choose(0);
    CHECK(b.Format()->Text() == L"44.1 kHz，16 位");
    b.formats->Finish();
    HandlePosted();
    CHECK(b.Format()->Text() == L"192 kHz，24 位" && b.around.notices.shown.size() == 1);
    const ui::Notice& n = b.around.notices.shown[0];
    CHECK(n.title == audio::OutputName(kSpeakers, b.system->devices) && n.text == L"格式更改失败" && n.window == reinterpret_cast<HWND>(0x30));

    // Put away meanwhile: what was chosen last is what it comes to, and a failure is still said.
    b.formats->refuse = false;
    choose(0);
    choose(1);
    b.stage->Hide();
    b.formats->Finish();
    HandlePosted();
    b.formats->Finish();
    HandlePosted();
    CHECK((b.formats->devices[L"s"].format == audio::SampleFormat{44100, 24}) && b.around.notices.shown.size() == 1);
}

TEST(OutputPanelSwitchesExclusiveMode) {
    Bench b;
    b.formats->devices = {{L"s", kCd}};
    b.system->Set({kSpeakers}, L"s");
    b.Open();
    b.formats->wait = true;
    b.stage->Click(*b.Exclusive());
    b.formats->Tell();
    CHECK(!b.Exclusive()->On());
    b.formats->Finish();
    HandlePosted();
    CHECK(!b.Exclusive()->On() && b.formats->allowed == std::vector<bool>{false} && b.around.notices.shown.empty());
    b.formats->refuse = true;
    b.stage->Click(*b.Exclusive());
    CHECK(b.Exclusive()->On());
    b.formats->Finish();
    HandlePosted();
    CHECK(!b.Exclusive()->On() && b.around.notices.shown.size() == 1);
    CHECK(b.around.notices.shown[0].title == L"独占模式" && b.around.notices.shown[0].text == L"更改失败");
}

TEST(OutputPanelGoesWithTheLook) {
    ui::GoesWithTheLook([](const auto& scene) {
        Bench b;
        b.system->Set({kSpeakers, kHeadphones, kMonitor}, L"h");
        b.outputs->SetSkipped(L"m", true);
        b.Open();
        scene(b.stage->scene);
    });
}
