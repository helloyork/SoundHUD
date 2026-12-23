#include "features/panels/paths_panel.h"

#include <algorithm>

#include "check.h"
#include "core/tr.h"
#include "features/panels/path_lines.h"
#include "painted.h"
#include "paths_at.h"
#include "posted.h"

using namespace soundhud;
using audio::Device;
using audio::DeviceForm;

namespace {

const Device kSpeakers{L"s", L"Speakers", L"Realtek(R) Audio", DeviceForm::Speakers}, kMonitor{L"m", L"UHD Monitor", L"NVIDIA High Definition Audio", DeviceForm::Display},
    kHeadset{L"h", L"Headphones", L"WH-1000XM5", DeviceForm::Headphones};
const Device kMic{L"mic", L"Microphone", L"Realtek(R) Audio", DeviceForm::Microphone, 0, L"HDAUDIO"}, kWorn{L"worn", L"Headset", L"WH-1000XM5", DeviceForm::Headset, 0, L"BTHENUM"};

struct Bench : PathsAt {
    Bench() {
        outputs->Set({kSpeakers, kMonitor, kHeadset}, L"s");
        inputs->Set({kMic, kWorn}, L"mic");
    }
    ~Bench() { stage = nullptr; }
    void Open() {
        if (!panel) panel = Make(around.services);
        stage = std::make_unique<PanelStage>(*panel);
        Show();
    }
    void Show() {
        Tell();
        HandlePosted();
        stage->scene.Layout();
    }
    // The button below the picture, if it is there.
    ui::Button* Use() { return FindView<ui::Button>(*stage->content); }
    ui::MenuButton* App(const std::wstring& name) {
        for (ui::MenuButton* b : FindViews<ui::MenuButton>(*stage->content))
            if (Says(*b, name)) return b;
        return nullptr;
    }
    // Presses the app, and then this entry of its list.
    void Choose(const std::wstring& name, size_t entry) {
        stage->Click(*App(name));
        if (ui::Layer* list = stage->scene.Popup()) stage->Click(*FindView<ui::ScrollView>(list->Root())->Content().Children()[entry]);
        HandlePosted();
        stage->scene.Layout();
    }
    size_t Watching() const { return playing->Subscribers() + recording->Subscribers() + outputs->Watchers() + inputs->Watchers() + headsets->Watchers(); }

    const UiThread ui;
    Surroundings around;
    std::unique_ptr<Panel> panel;
    std::unique_ptr<PanelStage> stage;
};

// What is known of a made-up world, as the panel would put it together.
PathFacts Facts(const PathsAt& at) {
    return {at.playing->List(), {}, at.outputs->devices, audio::RecordersIn(at.recording->List()), at.inputs->devices, at.headsets->list};
}
std::vector<std::wstring> Names(const PathSide& side) {
    std::vector<std::wstring> names;
    for (const PathApp& a : side.apps) names.push_back(a.name);
    return names;
}
std::vector<std::wstring> Ids(const PathSide& side) {
    std::vector<std::wstring> ids;
    for (const PathDevice& d : side.devices) ids.push_back(d.device.id);
    return ids;
}
using List = std::vector<std::wstring>;

// `count` apps on the devices with these numbers, in turn.
PathSide Side(size_t devices, const std::vector<std::vector<size_t>>& lines) {
    PathSide side;
    side.devices.resize(devices);
    for (const auto& to : lines) {
        PathApp app;
        for (const size_t d : to) app.lines.push_back({d, true, false});
        side.apps.push_back(app);
    }
    return side;
}
bool Apart(const std::vector<ui::Rect>& column, float gap, float height) {
    for (size_t i = 0; i < column.size(); ++i)
        if (column[i].y < 0 || column[i].Bottom() > height + 0.5f || (i && column[i].y < column[i - 1].Bottom() + gap - 0.5f)) return false;
    return true;
}

}  // namespace

// ---- what there is to show

TEST(PathsLeadFromEachAppToTheDevicesItHasASessionOn) {
    PathsAt at;
    at.outputs->Set({kSpeakers, kMonitor, kHeadset}, L"s");
    at.Play(L"c:\\music.exe", L"Music", 1, L"h");
    at.Play(L"c:\\browser.exe", L"Browser", 2, L"s", false);
    at.Play(L"c:\\browser.exe", L"Browser", 3, L"m");
    at.Play(L"c:\\chat.exe", L"Chat", 4, L"s").muted = true;
    const Paths paths = PathsOf(Facts(at));
    CHECK(Ids(paths.playing) == (List{L"h", L"s", L"m"}));  // as they are listed everywhere
    CHECK(Names(paths.playing) == (List{L"Music", L"Chat", L"Browser"}));
    CHECK(paths.playing.apps[0].lines == (std::vector<PathApp::Line>{{0, true, false}}));
    // Muted is silent, whatever the app plays; and what is only open is silent too.
    CHECK(paths.playing.apps[1].lines == (std::vector<PathApp::Line>{{1, false, false}}) && !paths.playing.apps[1].On());
    CHECK(paths.playing.apps[2].lines == (std::vector<PathApp::Line>{{1, false, false}, {2, true, false}}));
    CHECK(paths.playing.apps[2].pids == (std::vector<DWORD>{3, 2}));  // the one that plays first
    CHECK(paths.recording.apps.empty());
}

TEST(PathsShowTheDefaultDeviceAndNoOtherThatNobodyUses) {
    PathsAt at;
    at.outputs->Set({kSpeakers, kMonitor, kHeadset}, L"s");
    at.inputs->Set({kMic, kWorn}, L"mic");
    at.Play(L"c:\\music.exe", L"Music", 1, L"h");
    const Paths paths = PathsOf(Facts(at));
    CHECK(Ids(paths.playing) == (List{L"h", L"s"}) && Ids(paths.recording) == (List{L"mic"}));
    // A device that has gone before its sessions did: no line into nowhere.
    at.outputs->Set({kSpeakers}, L"s");
    CHECK(PathsOf(Facts(at)).playing.apps.empty());
}

TEST(PathsOfTheSystemSoundsGoWhereTheyAreHeard) {
    PathsAt at;
    at.outputs->Set({kSpeakers, kMonitor, kHeadset}, L"s");
    for (const wchar_t* device : {L"s", L"m", L"h"}) at.playing->PlaySystemSounds(device).active = false;
    at.Play(L"c:\\a.exe", L"Z", 1, L"s");
    Paths paths = PathsOf(Facts(at));
    CHECK(Names(paths.playing) == (List{L"Z", Tr(Str::SystemSounds)}) && paths.playing.apps[1].lines.size() == 1);
    for (FakeSessions::Session& s : at.playing->world)
        if (s.system && s.device == L"m") s.active = true, s.volume = 1;
    paths = PathsOf(Facts(at));
    CHECK(paths.playing.apps[1].lines == (std::vector<PathApp::Line>{{0, false, false}, {1, true, false}}));
}

TEST(PathsMarkTheLineThatHoldsTheHeadsetInACall) {
    PathsAt at;
    at.outputs->Set({kSpeakers, kHeadset}, L"h");
    at.inputs->Set({kMic, kWorn}, L"worn");
    at.Play(L"c:\\music.exe", L"Music", 1, L"h");
    at.Record(L"c:\\chat.exe", L"Chat", 2, L"worn");
    at.Record(L"c:\\tool.exe", L"Tool", 3, L"mic");
    at.headsets->list = {{{{L"h", {16000, 1}}}, {L"worn"}}};
    Paths paths = PathsOf(Facts(at));
    CHECK(paths.instead == L"mic" && paths.playing.devices[0].note == Tr(Str::CallQuality));
    for (const PathApp& a : paths.recording.apps) CHECK(a.lines.size() == 1 && a.lines[0].call == (a.name == L"Chat"));
    for (const PathDevice& d : paths.recording.devices) CHECK(d.note == (d.device.id == L"worn" ? Tr(Str::MicrophoneInUseBy, L"Chat") : L""));
    // It keeps its format: the same lines, and nothing the matter.
    at.headsets->list = {{{{L"h", {48000, 2}}}, {L"worn"}}};
    paths = PathsOf(Facts(at));
    CHECK(paths.instead.empty() && paths.playing.devices[0].note.empty() && paths.recording.devices[0].note.empty());
}

TEST(PathsOfManyAppsCrossOnlyWhereAnAppHasTwoDevices) {
    PathsAt at;
    audio::OutputList six;
    for (int i = 0; i < 6; ++i) six.push_back({L"d" + std::to_wstring(i), L"Line " + std::to_wstring(i), L"USB Audio", DeviceForm::Other});
    at.outputs->Set(six, L"d2");
    for (DWORD i = 0; i < 20; ++i) at.Play(L"c:\\" + std::to_wstring(i) + L".exe", L"App " + std::to_wstring(i), 10 + i, L"d" + std::to_wstring(i * 7 % 6));
    CHECK(Crossings(PathsOf(Facts(at)).playing) == 0);
    at.Play(L"c:\\0.exe", L"App 0", 10, L"d5");
    CHECK(PathsOf(Facts(at)).playing.apps.size() == 20);
    const int with = Crossings(PathsOf(Facts(at)).playing);
    CHECK(with > 0 && with <= 20);  // of the 190 pairs
}

// ---- where it goes

TEST(PathsHaveAllCellsApartAndTheLinesBetweenThem) {
    const PathSide side = Side(3, {{0}, {0}, {0}, {1}, {1, 2}, {2}, {2}, {2}});
    for (const float width : {230.0f, 432.0f, 900.0f}) {
        const PathPlaces p = PlacePaths(side, width, {48, 64, 48});
        CHECK(p.apps.size() == 8 && p.devices.size() == 3);
        CHECK(Apart(p.apps, kAppGap, p.height) && Apart(p.devices, kDeviceGap, p.height));
        CHECK(p.devices[0].Right() == width && p.devices[0].x - p.apps[0].Right() >= 46);
        CHECK(p.devices[1].h == 64);
    }
    // A device is level with the middle of its apps, and an app with its device when there is one of each.
    const PathPlaces p = PlacePaths(side, 432, {48, 48, 48});
    CHECK(std::abs(p.devices[0].Center().y - p.apps[1].Center().y) <= 1);
    const PathPlaces one = PlacePaths(Side(2, {{1}}), 432, {48, 48});
    CHECK(std::abs(one.devices[1].Center().y - one.apps[0].Center().y) <= 1 && one.height == 2 * 48 + kDeviceGap);
    CHECK(PlacePaths({}, 432, {}).height == 0);
}

TEST(ADeviceOfManyAppsStaysInTheWindowWhileOneOfThemIsThere) {
    std::vector<std::vector<size_t>> lines(20, {0});
    lines.push_back({1});
    const PathSide side = Side(2, lines);
    const std::vector<float> heights = {48, 48};
    for (float top = 0; top < 500; top += 30) {
        const ui::Rect device = PlacePaths(side, 432, heights, {top, top + 200}).devices[0];
        CHECK(device.y >= top && device.Bottom() <= top + 200);
    }
    // Out of sight they all stay behind it, and the next device keeps its place.
    const PathPlaces end = PlacePaths(side, 432, heights, {2000, 2200});
    CHECK(Apart(end.devices, kDeviceGap, end.height) && end.height == PlacePaths(side, 432, heights).height);
}

// ---- the panel

TEST(PathsPanelSaysWhenThereIsNothing) {
    Bench b;
    b.Open();
    CHECK(Says(*b.stage->content, Tr(Str::NoAppsUsingAudio)) && !b.Use());
    b.outputs->Set({}, L"");
    b.Show();
    CHECK(Says(*b.stage->content, Tr(Str::NoOutputDevices)));
    // Somebody records, and that is something.
    b.Record(L"c:\\chat.exe", L"Chat", 1, L"mic");
    b.Show();
    CHECK(!Says(*b.stage->content, Tr(Str::NoOutputDevices)) && b.App(L"Chat"));
}

TEST(PathsPanelGivesAnAppADeviceOfItsOwn) {
    Bench b;
    b.Play(L"c:\\music.exe", L"Music", 1, L"s");
    b.Play(L"c:\\music.exe", L"Music", 2, L"s", false);
    b.Open();
    b.Choose(L"Music", 1);  // the first is the default; the others are as they are everywhere
    CHECK(b.routes->sets.size() == 1 && b.routes->sets[0].first == (std::vector<DWORD>{1, 2}) && b.routes->sets[0].second == L"h");
    CHECK(b.App(L"Music")->menu().selected == 1 && b.around.notices.shown.empty());
    // The same once more is nothing to do, and a refusal is said and leaves it as it was.
    b.Choose(L"Music", 1);
    CHECK(b.routes->sets.size() == 1);
    b.routes->refuse = true;
    b.Choose(L"Music", 0);
    CHECK(b.routes->sets.size() == 2 && b.around.notices.shown.size() == 1 && b.around.notices.shown[0].text == Tr(Str::CouldNotSwitch));
    CHECK(b.App(L"Music")->menu().selected == 1);
}

TEST(PathsPanelOffersNoListToWhatCannotHaveADevice) {
    Bench b;
    b.playing->PlaySystemSounds(L"s");
    b.Record(L"c:\\chat.exe", L"Chat", 1, L"mic");
    b.Open();
    CHECK(!b.App(Tr(Str::SystemSounds))->menu && !b.App(L"Chat")->menu);
    b.stage->Click(*b.App(L"Chat"));
    CHECK(!b.stage->scene.Popup() && b.routes->sets.empty());
}

TEST(PathsPanelBringsTheHeadsetBackWithAnotherMicrophone) {
    Bench b;
    b.outputs->Set({kSpeakers, kHeadset}, L"h");
    b.inputs->Set({kMic, kWorn}, L"worn");
    b.Play(L"c:\\music.exe", L"Music", 1, L"h");
    b.Record(L"c:\\chat.exe", L"Chat", 2, L"worn");
    b.headsets->list = {{{{L"h", {48000, 2}}}, {L"worn"}}};
    b.Open();
    CHECK(!b.Use() && !Says(*b.stage->content, Tr(Str::CallQuality)));
    // The format has come down.
    b.headsets->list[0].outputs[0].mix = {16000, 1};
    b.Show();
    CHECK(Says(*b.stage->content, Tr(Str::CallQuality)) && Says(*b.stage->content, Tr(Str::MicrophoneInUseBy, L"Chat")));
    CHECK(b.Use() && b.Use()->Text() == Tr(Str::UseAsMicrophone, L"Realtek(R) Audio") && b.inputs->switchedTo.empty());
    // Nothing but the click changes anything, and then it is for all three roles.
    b.stage->Click(*b.Use());
    HandlePosted();
    CHECK(b.inputs->switchedTo == (List{L"mic"}) && b.inputs->devices[1].roles + b.inputs->devices[0].roles == audio::kAllRoles);
    CHECK(b.outputs->switchedTo.empty());
    // The app has gone over, and the headset is back a moment later.
    b.recording->world[0].device = L"mic";
    b.Show();
    CHECK(!b.Use() && Says(*b.stage->content, Tr(Str::CallQuality)) && !Says(*b.stage->content, Tr(Str::MicrophoneInUseBy, L"Chat")));
    b.headsets->list[0].outputs[0].mix = {48000, 2};
    b.Show();
    CHECK(!Says(*b.stage->content, Tr(Str::CallQuality)));
}

TEST(PathsPanelLooksAtTheHeadsetAgainOnlyAfterSomethingHasHappened) {
    Bench b;
    b.Play(L"c:\\music.exe", L"Music", 1, L"h");
    b.headsets->list = {{{{L"h", {48000, 2}}}, {L"worn"}}};
    b.Open();
    b.stage->Run(20);
    const int before = b.headsets->looks;
    b.stage->Run(60);
    CHECK(b.headsets->looks == before && !b.stage->scene.WantsFrame());
    b.Record(L"c:\\chat.exe", L"Chat", 2, L"worn");
    b.Show();
    b.stage->Run(60);
    CHECK(b.headsets->looks == before + 2);  // at once, and when Bluetooth has changed over
}

TEST(PathsPanelHoldsNothingWhileItIsNotSeen) {
    Bench b;
    b.Play(L"c:\\music.exe", L"Music", 1, L"s");
    b.Open();
    CHECK(b.Watching() == 5);
    // The screen is locked with the overlay up.
    b.panel->SetSeen(false);
    CHECK(b.Watching() == 0);
    b.panel->SetSeen(true);
    CHECK(b.Watching() == 5);
    b.stage->Hide();
    CHECK(b.Watching() == 0);
    b.panel->SetSeen(false);
    b.panel->SetSeen(true);
    CHECK(b.Watching() == 0);  // open, and nobody looks
}

TEST(PathsPanelOutlivesWhatItShows) {
    Bench b;
    for (DWORD i = 0; i < 30; ++i) b.Play(L"c:\\" + std::to_wstring(i) + L".exe", L"App " + std::to_wstring(i), 10 + i, i % 2 ? L"s" : L"h");
    b.Open();
    auto* scroll = FindView<ui::ScrollView>(*b.stage->content);
    CHECK(scroll->MaxOffset() > 0);
    b.stage->scene.PointerWheel(scroll->WindowBounds().Center(), -20);
    b.stage->Run(1);
    // Its list is open when the app ends, and then everything else ends too.
    ui::MenuButton* shown = nullptr;
    for (ui::MenuButton* m : FindViews<ui::MenuButton>(*b.stage->content))
        if (scroll->WindowBounds().Contains(m->WindowBounds().Center())) shown = m;
    CHECK(shown != nullptr);
    if (shown) b.stage->Click(*shown);
    CHECK(b.stage->scene.Popup() != nullptr);
    b.playing->world.clear();
    b.Show();
    CHECK(!b.stage->scene.Popup() && Says(*b.stage->content, Tr(Str::NoAppsUsingAudio)));
    b.routes->wait = true;  // an answer that comes when the view has gone
    b.Play(L"c:\\music.exe", L"Music", 1, L"s");
    b.Show();
    b.stage->Hide();
    b.routes->Finish();
}

// The default devices, the one that plays and the one that records, are in use; one that an app has of its own is not.
TEST(PathsPanelShowsWhichDevicesAreInUse) {
    ui::InEveryLook({0x0078D4, 0xE81123, 0xFFB900}, [] {
        Bench b;
        b.Play(L"c:\\music.exe", L"Music", 1, L"s");
        b.Play(L"c:\\film.exe", L"Film", 2, L"m");
        b.Record(L"c:\\chat.exe", L"Chat", 3, L"worn");
        b.Open();
        const ui::Painted p(b.stage->scene);
        const ui::theme::Surfaces& s = ui::theme::Surface();
        int inUse = 0, others = 0;
        for (ui::Label* name : FindViews<ui::Label>(*b.stage->content)) {
            if (name->Text() != L"Realtek(R) Audio" && name->Text() != L"UHD Monitor" && name->Text() != L"WH-1000XM5") continue;
            const ui::Rect r = name->Parent()->WindowBounds();
            const ui::Color body = p.At({r.Right() + 4, r.Center().y});
            const bool current = name->Text() == L"Realtek(R) Audio";  // the speakers, and the microphone
            CHECK(p.Has(r, body, current ? s.chosen : s.control, current ? s.chosenEdge : s.controlEdge));
            const float icon = p.MostColour({r.x + 12, r.Center().y - 10, 20, 20});
            CHECK(current ? icon > 0.2f : icon < 0.12f);
            ++(current ? inUse : others);
        }
        CHECK(inUse == 2 && others == 2);
    });
}

// The default devices, an app with a device of its own, and lines that sound and that do not.
TEST(PathsPanelGoesWithTheLook) {
    ui::GoesWithTheLook([](const auto& scene) {
        Bench b;
        b.Play(L"c:\\music.exe", L"Music", 1, L"s");
        b.Play(L"c:\\film.exe", L"Film", 2, L"m");
        b.routes->kept[L"c:\\film.exe"] = L"m";
        b.Record(L"c:\\chat.exe", L"Chat", 3, L"worn");
        b.Open();
        b.stage->Run(0.3);
        scene(b.stage->scene);
    }, {L"c:\\music.exe", L"c:\\film.exe", L"c:\\chat.exe"});
}
