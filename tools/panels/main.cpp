// panels: draws the control panels of the overlay, Replay buffer, App recorder, Rules, Settings and Wheel into PNGs, the sectors of the timers,
// the scenes, A/B and the microphone as the wheel shows them, and the notices of the scenes, A/B and the volume keys, with
// made-up data.
//
//   panels <folder> [name] [--lang en|zh-CN] [--look layers|glass|tinted] [--desktop white|black] [--accent RRGGBB]
//          [--cover <image file>]
//
// The usual, the crowded, the failing and the empty case of each, at the size it opens with, the least it can have
// and a large one side by side, at 96, 144 and 192 DPI. With a name ("volume-many"), only the cases that have it in
// theirs. "desk-3", "desk-5" and so on are whole screens, from a small one to a large one, on which so many panels have been
// opened one after another, the first three being those that are there at first. In English unless --lang says otherwise, and the made-up names and titles with it. --look: the look
// of the panels, layers unless it is given; behind glass the made-up desktop is blurred, as DWM would blur the real one.
// --desktop: a white or a black page in its place. --accent: another accent colour than this computer's. --cover: the media
// panels show this picture (JPEG, PNG, whatever WIC reads) as the cover instead of the drawn one. Nothing is shown, heard or
// changed.

#include <windows.h>

#include <objbase.h>
#include <shlobj.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <fstream>
#include <iterator>
#include <functional>
#include <string>
#include <vector>

#include "core/language.h"
#include "core/log.h"
#include "core/tr.h"
#include "core/ui_thread.h"
#include "fake_formats.h"
#include "fake_keyboard.h"
#include "fake_outputs.h"
#include "fake_routes.h"
#include "fake_players.h"
#include "fake_replay.h"
#include "fake_volume.h"
#include "features/ab.h"
#include "features/memo.h"
#include "features/panels/media_panel.h"
#include "features/panels/output_panel.h"
#include "features/panels/record_panel.h"
#include "features/panels/replay_panel.h"
#include "features/panels/rules_panel.h"
#include "features/panels/scenes_panel.h"
#include "features/panels/settings_panel.h"
#include "features/panels/wheel_panel.h"
#include "features/panels/timers_panel.h"
#include "features/panels/volume_panel.h"
#include "features/silencer.h"
#include "mic_panel_at.h"
#include "microphone_at.h"
#include "overlay/desk.h"
#include "panel_stage.h"
#include "paths_at.h"
#include "recording_at.h"
#include "rules_at.h"
#include "scenes_at.h"
#include "timers_at.h"
#include "ui/key_picker.h"
#include "ui/notice_card.h"
#include "ui/offscreen.h"
#include "ui/picture.h"
#include "wheel/wheel.h"

using namespace soundhud;
using namespace std::chrono_literals;

namespace {

// ---- drawing

std::optional<ui::Color> g_desktop;  // --desktop

// As dark as the overlay makes the screen behind panels that are seen through, or behind the others.
float Veil(float others) {
    return ui::theme::Surface().body.a < 1 ? overlay::LookOf(overlay::Background::Blur).veil : others;
}

struct Frame {
    const wchar_t* name;
    ui::Size size;
};

// Makes the panel three times, lets each settle, and draws them next to each other. `run` is called between steps
// and lets the made-up world answer; `pose` is called when the view is there and may move the pointer.
struct Shot {
    std::wstring name;
    ui::Size large;
    std::function<std::unique_ptr<Panel>(Surroundings&)> make;
    std::function<void()> run = [] {};
    std::function<void(PanelStage&)> pose = [](PanelStage&) {};
    int steps = 40;
};

bool Draw(const Shot& shot, const std::wstring& folder, int dpi) {
    const float scale = dpi / 96.0f;
    struct Made {
        Surroundings around;
        std::unique_ptr<Panel> panel;
        std::unique_ptr<PanelStage> stage;
        ui::Size size;
    };
    std::vector<std::unique_ptr<Made>> made;
    ui::Size all;
    for (int i = 0; i < 3; ++i) {
        auto m = std::make_unique<Made>();
        m->panel = shot.make(m->around);
        m->size = i == 0 ? m->panel->Info().size : i == 1 ? m->panel->Info().least : shot.large;
        m->stage = std::make_unique<PanelStage>(*m->panel, m->size, scale);
        for (int s = 0; s < shot.steps; ++s) {
            shot.run();
            m->stage->Step();
            if (s == shot.steps / 2) shot.pose(*m->stage);
            Sleep(3);  // for what is decoded and looked up on other threads
        }
        all.w += m->size.w + PanelStage::kRoom;
        all.h = std::max(all.h, m->size.h + 2 * PanelStage::kRoom);
        made.push_back(std::move(m));
    }
    all.w += PanelStage::kRoom;
    ui::Offscreen out(all, scale);
    if (!out.Ok()) return false;
    out.Backdrop(g_desktop);
    out.GetCanvas().Fill({0, 0, all.w, all.h}, 0, ui::Black(Veil(0.35f)));  // the overlay's dimmed screen
    float x = 0;
    for (const auto& m : made) {
        out.Draw(m->stage->scene, {x, 0});
        x += m->size.w + PanelStage::kRoom;
    }
    return out.Save(folder + L"\\" + shot.name + Fmt(L"-%d.png", dpi));
}

// ---- App volume

audio::OutputList UsualDevices() {
    using audio::DeviceForm;
    return {{L"1", Sample(L"Speakers", L"扬声器"), L"Realtek(R) Audio", DeviceForm::Speakers},
            {L"2", Sample(L"Headphones", L"头戴式耳机"), L"3- WH-1000XM5", DeviceForm::Headphones},
            {L"3", L"UHD Monitor", L"NVIDIA High Definition Audio", DeviceForm::Display},
            {L"4", Sample(L"Digital Output", L"数字输出"), L"Realtek(R) Audio", DeviceForm::Digital}};
}

// Says about Solo what the picture needs.
struct PaintedSolo : SoloStatus::Control {
    void Start(const std::wstring&, HWND) override {}
    void End(HWND) override {}
    bool Heard(const audio::Session& s) const override { return s.name == name || s.name == with; }
    bool Silenced(const audio::Session& s) const override { return s.muted && s.name != byHand; }
    std::wstring name, with, byHand;  // `with`: another one of the same group
};

struct World {
    std::shared_ptr<FakeSessions> sessions = std::make_shared<FakeSessions>();
    std::shared_ptr<PaintedSolo> painted = std::make_shared<PaintedSolo>();
    std::shared_ptr<SoloStatus> solo = std::make_shared<SoloStatus>();
    std::shared_ptr<AbStatus> ab = std::make_shared<AbStatus>();
    Microsoft::WRL::ComPtr<FakeVolume> volume = Microsoft::WRL::Make<FakeVolume>();
    audio::VolumeEndpoint device{volume, Sample(L"Speakers (Realtek(R) Audio)", L"扬声器 (Realtek(R) Audio)"), audio::DeviceForm::Speakers};
    std::shared_ptr<FakeOutputs> system = std::make_shared<FakeOutputs>();
    std::shared_ptr<FakeRoutes> routes = std::make_shared<FakeRoutes>();

    World() {
        system->Set(UsualDevices(), L"1");
        routes->devices = UsualDevices();
        // A device that apps can have and that is not there.
        routes->devices.push_back({L"away", Sample(L"Headphones", L"耳机"), L"AirPods Pro", audio::DeviceForm::Headphones});
    }
    // The device of its own that the app with this number has.
    void Give(int app, const std::wstring& id) { routes->kept[sessions->world[app].path] = id; }
    std::unique_ptr<Panel> MakePanel(Surroundings& around) const {
        for (const FakeSessions::Session& s : sessions->world) routes->programs[s.pid] = s.path;
        return MakeVolumePanel(around.services, sessions, solo, ab, std::make_shared<Outputs>(around.services, system), routes,
                               [device = device] { return device; });
    }
    void Add(const std::wstring& name, const std::wstring& path, float volume_, float peak, bool muted = false) {
        FakeSessions::Session& s = sessions->Play(path, static_cast<DWORD>(sessions->world.size() + 100));
        s.name = name;
        s.volume = volume_;
        s.peak = peak;
        s.active = peak > 0;
        s.muted = muted;
    }
    void AddSystemSounds(float volume_, bool muted = false) {
        FakeSessions::Session& s = sessions->PlaySystemSounds();
        s.name = Tr(Str::SystemSounds);
        s.volume = volume_;
        s.active = false;
        s.muted = muted;
    }
    // Everybody but this one is silent, and one of them because the user wanted it.
    void SoloFor(const std::wstring& name, const std::wstring& byHand, const std::wstring& path) {
        painted->name = name;
        painted->byHand = byHand;
        for (FakeSessions::Session& s : sessions->world) s.muted = s.name != name;
        solo->SetControl(painted.get());
        solo->Set(true, {100, path, name});
    }
    // These are in the groups, by their number, and this one of them is heard. What is muted besides is so by hand.
    void Ab(const std::vector<int>& a, const std::vector<int>& b, std::optional<AbGroup> active) {
        AbGroups groups;
        for (const auto& [group, apps] : {std::pair{AbGroup::A, a}, {AbGroup::B, b}})
            for (const int i : apps) {
                const FakeSessions::Session& s = sessions->world[i];
                groups.Put({s.name, s.path, s.system}, group);
            }
        painted->byHand.clear();
        for (FakeSessions::Session& s : sessions->world)
            if (const std::optional<AbGroup> group = groups.Of(s.program); active && group) s.muted = group != active;
            else if (s.muted) painted->byHand = s.name;
        solo->SetControl(painted.get());
        ab->Set(groups, active, Other(active.value_or(AbGroup::A)));
    }
    Shot Make(const std::wstring& name) {
        Shot shot;
        shot.name = L"volume-" + name;
        shot.large = {900, 560};
        shot.make = [w = *this](Surroundings& around) { return w.MakePanel(around); };
        shot.run = [s = sessions, d = system] {
            s->Pump();
            d->Tell();
        };
        return shot;
    }
};

std::wstring Folder(const wchar_t* variable) {
    wchar_t path[MAX_PATH] = L"";
    ExpandEnvironmentStringsW(variable, path, MAX_PATH);
    return path;
}

const wchar_t* LongName() {
    return Sample(L"A Game with a Very Long Name: Ultimate Deluxe Edition of the Year", L"名字很长的一个游戏：终极豪华年度完整版 (Ultimate Edition)");
}

// The first `count` of them, and the system sounds.
World Programs(int count) {
    const std::wstring w = Folder(L"%SystemRoot%"), p = Folder(L"%ProgramFiles(x86)%");
    World world;
    const auto add = [&](const wchar_t* name, const std::wstring& path, float volume, float peak, bool muted = false) {
        if (count-- > 0) world.Add(name, path, volume, peak, muted);
    };
    add(L"Microsoft Edge", p + L"\\Microsoft\\Edge\\Application\\msedge.exe", 0.72f, 0.42f);
    add(L"Windows Media Player", p + L"\\Windows Media Player\\wmplayer.exe", 1.0f, 0.18f);
    add(Sample(L"Windows Explorer", L"资源管理器"), w + L"\\explorer.exe", 0.46f, 0, true);
    add(LongName(), w + L"\\System32\\mmc.exe", 0.88f, 0.75f);
    add(Sample(L"App without an icon", L"没有图标的应用"), w + L"\\no-such-program.exe", 0.30f, 0.06f);
    world.AddSystemSounds(0.24f);
    world.sessions->front = {100, p + L"\\Microsoft\\Edge\\Application\\msedge.exe", L"Microsoft Edge"};
    return world;
}

World ManyPrograms() {
    const std::wstring s = Folder(L"%SystemRoot%") + L"\\System32\\";
    const wchar_t* const files[] = {L"notepad.exe", L"mspaint.exe", L"calc.exe", L"cmd.exe", L"taskmgr.exe", L"mmc.exe",
                                    L"osk.exe", L"magnify.exe", L"charmap.exe", L"dxdiag.exe", L"msinfo32.exe", L"control.exe",
                                    L"perfmon.exe", L"resmon.exe", L"wscript.exe", L"mstsc.exe", L"cleanmgr.exe", L"dfrgui.exe",
                                    L"eudcedit.exe", L"iexpress.exe"};
    World world;
    world.device.form = audio::DeviceForm::Headphones;
    for (int i = 0; i < 20; ++i) {
        std::wstring name = i % 4 == 1   ? Fmt(Sample(L"App number %d, with a name too long for a panel of any width, and more (Definitive Edition)",
                                                L"第 %d 个应用，名字长得在任何宽度的面板里都放不下，后面还有 (Definitive Edition)"),
                                         i + 1)
                            : i % 4 == 2 ? Fmt(L"Program-without-a-single-space-in-its-name-%d", i + 1)
                            : i % 4 == 3 ? Fmt(L"%d", i + 1)
                                         : Fmt(Sample(L"App %d", L"应用 %d"), i + 1);
        world.Add(name, s + files[i], static_cast<float>((i * 37) % 101) / 100, i < 12 ? 0.05f + 0.08f * i : 0, i % 7 == 3);
    }
    world.AddSystemSounds(1);
    world.sessions->front = {108, s + files[8], L""};
    return world;
}

// The strip that is the second from the left.
ui::View* SecondStrip(PanelStage& stage) {
    const auto* list = FindView<ui::SideList>(*stage.content);
    return list && list->Content().Children().size() > 1 ? list->Content().Children()[1].get() : nullptr;
}

// A press on the button of the output device of this strip.
void OpenDevices(PanelStage& stage, ui::View* strip) {
    if (!strip) return;
    const auto* button = FindView<ui::MenuButton>(*strip);
    if (!button) return;
    stage.Click(*button);
    // And the pointer on an entry that is not the one that holds.
    if (const ui::Layer* popup = stage.scene.Popup()) {
        const ui::Rect r = popup->Bounds();
        stage.scene.PointerMove({r.x + 40, r.y + 26 + 34});
    }
}

std::vector<Shot> VolumeShots() {
    std::vector<Shot> shots;
    World usual = Programs(5);
    usual.Give(1, L"2");
    shots.push_back(usual.Make(L"usual"));
    shots.push_back(Programs(1).Make(L"one"));
    shots.push_back(ManyPrograms().Make(L"many"));
    // In the middle of them, with the pointer there: the bar, and a strip that lights up.
    shots.push_back(ManyPrograms().Make(L"scrolled"));
    shots.back().pose = [](PanelStage& stage) {
        auto* list = FindView<ui::SideList>(*stage.content);
        stage.scene.PointerMove({list->WindowBounds().x + 40, list->WindowBounds().Center().y});
        list->ScrollTo(78 * 4);
    };
    {
        // Devices of their own for most, one of them unplugged, and one that Windows no longer knows.
        World own = Programs(5);
        own.Give(0, L"3");
        own.Give(1, L"2");
        own.Give(3, L"away");
        own.Give(4, L"unknown");
        shots.push_back(own.Make(L"devices"));
        shots.push_back(own.Make(L"devices-hover"));
        shots.back().pose = [](PanelStage& stage) {
            if (ui::View* strip = SecondStrip(stage)) stage.scene.PointerMove(FindView<ui::MenuButton>(*strip)->WindowBounds().Center());
        };
        shots.push_back(own.Make(L"devices-list"));
        shots.back().pose = [](PanelStage& stage) { OpenDevices(stage, SecondStrip(stage)); };
        // The list of one whose device is not there.
        World away = Programs(5);
        for (const int app : {1, 3}) away.Give(app, L"away");  // which of them is the second goes by their names
        shots.push_back(away.Make(L"devices-list-away"));
        shots.back().pose = [](PanelStage& stage) { OpenDevices(stage, SecondStrip(stage)); };
        World many = ManyPrograms();
        audio::OutputList list;
        for (int i = 0; i < 14; ++i)
            list.push_back({std::to_wstring(i + 10), i % 3 == 0 ? Fmt(Sample(L"Output device with a name too long for a whole line %d (S/PDIF)", L"名字很长的输出设备，写满一整行还不够 %d (S/PDIF)"), i + 10)
                                                                : Fmt(L"Line %d", i + 10),
                            L"Focusrite Scarlett 18i20 USB Audio Interface (3rd Generation)", static_cast<audio::DeviceForm>(i % 7)});
        many.system->Set(list, L"12");
        many.routes->devices = list;
        for (int i = 0; i < 20; ++i)
            if (i % 2) many.Give(i, std::to_wstring(10 + i % 14));
        shots.push_back(many.Make(L"devices-many"));
        shots.back().pose = [](PanelStage& stage) { OpenDevices(stage, SecondStrip(stage)); };
        // A Windows that keeps no device for an app.
        World none = Programs(5);
        none.routes->possible = false;
        shots.push_back(none.Make(L"devices-impossible"));
    }
    World muted = ManyPrograms();
    for (auto& s : muted.sessions->world) s.muted = true;
    muted.volume->muted = true;
    shots.push_back(muted.Make(L"muted"));
    {
        World solo = Programs(5);
        solo.SoloFor(L"Microsoft Edge", Sample(L"Windows Explorer", L"资源管理器"), solo.sessions->front.path);
        shots.push_back(solo.Make(L"solo"));
    }
    {
        // Solo from the wheel for a program that has no sound.
        World solo = Programs(5);
        solo.SoloFor(Sample(L"Notepad", L"记事本"), Sample(L"Windows Explorer", L"资源管理器"), Folder(L"%SystemRoot%") + L"\\System32\\notepad.exe");
        solo.sessions->front = {7, solo.solo->Target().path, Sample(L"Notepad", L"记事本")};
        shots.push_back(solo.Make(L"solo-soundless"));
    }
    {
        // A/B: what it looks like with two groups and one of them heard, with both and none heard, with Solo as well, and
        // with one group only. And for whoever points at an app that is in none of them.
        const auto with = [](std::optional<AbGroup> active) {
            World world = Programs(5);
            world.Give(1, L"2");
            world.Ab({0, 1}, {3, 5}, active);
            return world;
        };
        shots.push_back(with(AbGroup::A).Make(L"ab"));
        shots.push_back(with(AbGroup::B).Make(L"ab-other"));
        shots.push_back(with(std::nullopt).Make(L"ab-off"));
        World solo = with(AbGroup::A);
        for (FakeSessions::Session& s : solo.sessions->world) s.muted |= s.name != L"Microsoft Edge" && s.name != L"Windows Media Player";
        solo.painted->name = L"Microsoft Edge";
        solo.painted->with = L"Windows Media Player";
        solo.solo->Set(true, {100, solo.sessions->world[0].path, L"Microsoft Edge"});
        shots.push_back(solo.Make(L"ab-solo"));
        World one = Programs(5);
        one.Ab({0}, {}, std::nullopt);
        shots.push_back(one.Make(L"ab-one"));
        const auto point = [](PanelStage& stage) {
            if (ui::View* strip = SecondStrip(stage)) stage.scene.PointerMove(strip->WindowBounds().Center());
        };
        shots.push_back(Programs(5).Make(L"ab-hover"));
        shots.back().pose = point;
        World many = ManyPrograms();
        many.Ab({0, 3, 6, 8, 9, 12, 15, 18}, {1, 2, 5, 10, 11, 14, 19}, AbGroup::B);
        shots.push_back(many.Make(L"ab-many"));
        shots.back().pose = point;
    }
    {
        // One fader is in the hand. Meanwhile one program has exited and another has come.
        World world = Programs(5);
        Shot shot = world.Make(L"held");
        shot.make = [world](Surroundings& around) {
            *world.sessions = *Programs(5).sessions;
            return world.MakePanel(around);
        };
        shot.pose = [world](PanelStage& stage) {
            const ui::Fader& fader = *FindView<ui::Fader>(*SecondStrip(stage));
            const auto at = [&](float value) { return fader.WindowBounds().Origin() + fader.CapAt(value); };
            stage.scene.PointerDown(at(fader.Value()));
            stage.scene.PointerMove(at(0.6f));
            world.sessions->Quit(101);
            World more = world;
            more.Add(Sample(L"App just opened", L"刚打开的应用"), Folder(L"%SystemRoot%") + L"\\System32\\notepad.exe", 0.6f, 0.5f);
            world.sessions->Tell();
        };
        shots.push_back(shot);
    }
    shots.push_back(World().Make(L"none"));
    World lost;
    lost.device = {};
    shots.push_back(lost.Make(L"no-device"));
    return shots;
}

// ---- Output devices

struct Devices {
    std::shared_ptr<FakeOutputs> system = std::make_shared<FakeOutputs>();
    std::shared_ptr<FakeFormats> formats = std::make_shared<FakeFormats>();
    std::vector<std::wstring> skipped;

    Devices() {
        std::vector<audio::SampleFormat> all;
        for (const unsigned rate : {44100, 48000, 88200, 96000, 192000})
            for (const unsigned bits : {16, 24}) all.push_back({rate, bits, bits});
        for (int i = 0; i < 14; ++i) {
            formats->devices[std::to_wstring(i)] = {{48000, 24, 24}, 2, 3, true};
            formats->offers[std::to_wstring(i)] = all;
        }
    }
    Shot Make(const std::wstring& name) {
        Shot shot;
        shot.name = L"output-" + name;
        shot.large = {620, 420};
        shot.make = [d = *this](Surroundings& around) {
            auto outputs = std::make_shared<Outputs>(around.services, d.system);
            for (const std::wstring& id : d.skipped) outputs->SetSkipped(id, true);
            return MakeOutputPanel(around.services, outputs, d.formats);
        };
        shot.run = [s = system, f = formats] {
            s->Tell();
            f->Tell();
        };
        return shot;
    }
};

std::vector<Shot> OutputShots() {
    using audio::DeviceForm;
    const audio::OutputList usual = UsualDevices();
    const auto tile = [](PanelStage& stage, const wchar_t* id) -> ui::View* {
        const auto* tiles = FindView<ui::TileList>(*stage.content);
        return tiles ? tiles->RowFor(id) : nullptr;
    };
    std::vector<Shot> shots;
    Devices d;
    d.system->Set(usual, L"2");
    d.skipped = {L"4"};
    shots.push_back(d.Make(L"usual"));
    // The pointer on one that could be left out, and on the button of the one that is in use.
    shots.push_back(d.Make(L"hover"));
    shots.back().pose = [tile](PanelStage& stage) {
        stage.scene.PointerMove(tile(stage, L"1")->WindowBounds().Center());
    };
    shots.push_back(d.Make(L"hover-current"));
    shots.back().pose = [tile](PanelStage& stage) {
        const ui::Rect r = tile(stage, L"2")->WindowBounds();
        stage.scene.PointerMove({r.Right() - 22, r.y + 22});
    };

    // The list of formats.
    shots.push_back(d.Make(L"formats"));
    shots.back().pose = [](PanelStage& stage) {
        if (const auto* format = FindView<ui::DropDown>(*stage.content)) stage.Click(*format);
    };
    {
        // The widest words there are, and not for exclusive use.
        Devices studio;
        studio.system->Set(usual, L"1");
        studio.formats->devices[L"1"] = {{176400, 24, 32}, 2, 3, false};
        shots.push_back(studio.Make(L"not-exclusive"));
    }

    Devices calls;
    calls.system->Set(usual, L"1", L"2");
    calls.skipped = {L"1"};  // in use and left out
    shots.push_back(calls.Make(L"calls"));

    Devices slow;
    slow.system->Set(usual, L"1");
    slow.system->wait = true;
    shots.push_back(slow.Make(L"switching"));
    shots.back().pose = [tile](PanelStage& stage) { stage.Click(tile(stage, L"3")->WindowBounds().Center()); };

    Devices many;
    audio::OutputList list;
    for (int i = 0; i < 14; ++i) {
        const std::wstring id = std::to_wstring(i);
        list.push_back({id, i % 3 == 0 ? Fmt(Sample(L"Output device with a name too long for a whole line %d (S/PDIF)", L"名字很长的输出设备，写满一整行还不够 %d (S/PDIF)"), i + 10)
                                       : Fmt(L"Line %d", i + 10),
                        i % 3 == 1 ? L"" : L"Focusrite Scarlett 18i20 USB Audio Interface (3rd Generation)",
                        static_cast<DeviceForm>(i % 6)});
        if (i % 4 == 2) many.skipped.push_back(id);
    }
    many.system->Set(list, L"3", L"0");
    shots.push_back(many.Make(L"many"));
    shots.back().pose = [](PanelStage& stage) {
        stage.scene.PointerMove(FindView<ui::TileList>(*stage.content)->WindowBounds().Center());
    };

    // Two displays of a kind, and one device that Windows has met at two sockets.
    Devices twins;
    twins.system->Set({{L"1", L"UHD Monitor", L"NVIDIA High Definition Audio", DeviceForm::Display},
                       {L"2", L"UHD Monitor", L"NVIDIA High Definition Audio", DeviceForm::Display},
                       {L"3", Sample(L"Speakers", L"扬声器"), L"2- Gaming Headset", DeviceForm::Speakers},
                       {L"4", Sample(L"Speakers", L"扬声器"), L"3- Gaming Headset", DeviceForm::Headset}},
                      L"1");
    shots.push_back(twins.Make(L"twins"));

    Devices one;
    one.system->Set({usual[0]}, L"1");
    shots.push_back(one.Make(L"one"));
    Devices none;
    none.system->Set({}, L"");
    shots.push_back(none.Make(L"none"));
    return shots;
}

// ---- Media

// --cover: the picture the media panels show, as a file of an image. Never checked in.
std::wstring g_cover;

// A picture that looks like a cover: a bitmap file, wider than it is high. Or the one --cover names.
std::shared_ptr<const media::Cover> MakeCover() {
    if (!g_cover.empty()) {
        std::ifstream in(g_cover, std::ios::binary);
        auto bytes = std::make_shared<media::Cover>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        if (!bytes->empty()) return bytes;
        std::printf("could not read %ls; the drawn cover instead\n", g_cover.c_str());
    }
    constexpr int w = 480, h = 360;
    auto f = std::make_shared<media::Cover>(54 + w * h * 4);
    const auto put = [&](size_t at, uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) (*f)[at + i] = static_cast<uint8_t>(v >> (8 * i));
    };
    (*f)[0] = 'B', (*f)[1] = 'M';
    put(2, static_cast<uint32_t>(f->size()), 4), put(10, 54, 4), put(14, 40, 4);
    put(18, w, 4), put(22, h, 4), put(26, 1, 2), put(28, 32, 2), put(34, w * h * 4, 4);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const float dx = (x - w * 0.5f) / h, dy = (y - h * 0.42f) / h, r = std::sqrt(dx * dx + dy * dy);
            const float sun = std::clamp((0.24f - r) * 60, 0.0f, 1.0f), sky = static_cast<float>(y) / h;
            const float sea = y < h * 0.36f ? 1.0f : 0.0f;
            const auto mix = [&](float a, float b, float c, float s) {
                const float base = (a + (b - a) * sky) * (1 - 0.55f * sea * (0.6f + 0.4f * std::sin(y * 0.35f)));
                return static_cast<uint32_t>(std::clamp(base + (c - base) * sun * (1 - sea * 0.6f) + s * r, 0.0f, 255.0f));
            };
            put(54 + (static_cast<size_t>(y) * w + x) * 4,
                mix(236, 38, 255, 0) << 16 | mix(112, 34, 226, 10) << 8 | mix(96, 92, 168, 30), 4);
        }
    }
    return f;
}

struct Players {
    std::shared_ptr<FakePlayers> system = std::make_shared<FakePlayers>();
    media::State state;
    std::wstring chosen;
    ui::Size large{420, 560};

    static media::Player Music() {
        media::Player p;
        p.ref = {L"Spotify.exe", 0};
        p.name = L"Spotify";
        p.title = Sample(L"Sunset by the Sea", L"海边的日落");
        p.artist = Sample(L"Morning Radio", L"晨间电台");
        p.cover = MakeCover();
        p.playback = media::Playback::Playing;
        p.can = {false, true, true, true, true, true};
        p.duration = 247s;
        p.position = 83s;
        p.asOf = Time();
        return p;
    }
    static media::Clock::time_point Time() { return media::Clock::time_point(std::chrono::hours(500000)); }

    Shot Make(const std::wstring& name) {
        Shot shot;
        shot.name = L"media-" + name;
        shot.large = large;
        shot.make = [p = *this](Surroundings& around) {
            p.system->names = {{Sample(L"wmplayer.exe", L"cloudmusic.exe"), Sample(L"Windows Media Player", L"网易云音乐")}};
            if (!p.chosen.empty()) around.settings.Section(L"media").Set(L"player", p.chosen);
            return MakeMediaPanel(around.services, std::make_shared<PlayerControl>(around.services, p.system), Time);
        };
        shot.run = [p = *this] {
            p.system->Set(p.state);
            p.system->AnswerNames();
        };
        return shot;
    }
};

std::vector<Shot> MediaShots() {
    std::vector<Shot> shots;
    const auto with = [](media::Player p) {
        Players players;
        media::Player video;
        video.ref = {L"MSEdge", 0};
        video.name = L"Microsoft Edge";
        players.state.players = {std::move(p), video};
        players.state.system = 0;
        return players;
    };
    shots.push_back(with(Players::Music()).Make(L"usual"));
    // One player: nothing to choose between. The third one is wide and low.
    Players single = with(Players::Music());
    single.state.players.pop_back();
    single.large = {620, 300};
    shots.push_back(single.Make(L"single"));

    media::Player longer = Players::Music();
    longer.title = Sample(L"Symphony No. 9 in D minor, Op. 125 \"Choral\": IV. Presto – Allegro assai – Finale for four soloists, choir and orchestra (2024 remaster)",
                          L"Symphony No. 9 in D minor, Op. 125 \"Choral\": IV. Presto – Allegro assai – 为四位独唱、合唱与乐队而作的终曲（2024 年重制版）");
    longer.artist = Sample(L"Berliner Philharmoniker, Herbert von Karajan, Wiener Singverein, and many others nobody wrote down",
                           L"Berliner Philharmoniker, Herbert von Karajan, Wiener Singverein, 以及其他许多没有写下来的人");
    longer.name = Sample(L"A Player with a Very, Very Long Name (Preview Edition)", L"一个名字也很长很长的播放器 (Preview Edition)");
    longer.duration = 2h + 4min + 9s;
    longer.position = 1h + 2min + 45s;
    longer.playback = media::Playback::Paused;
    longer.can = {true, false, true, true, true, true};
    shots.push_back(with(longer).Make(L"long"));
    shots.back().pose = [](PanelStage& stage) {
        const ui::Rect r = FindView<ui::Slider>(*stage.content)->WindowBounds();
        stage.scene.PointerMove(r.Center());
    };

    // A stream in a browser: no cover, no end, nothing before or after it, no seeking.
    media::Player live = Players::Music();
    live.cover = nullptr;
    live.title = Sample(L"Late Night Radio, Live", L"深夜电台直播");
    live.artist = L"";
    live.duration = 0s;
    live.can = {false, true, true, false, false, false};
    shots.push_back(with(live).Make(L"live"));

    // It plays, and that is all it says.
    media::Player mute = Players::Music();
    mute.title = mute.artist = L"";
    mute.cover = nullptr;
    mute.can = {};
    mute.duration = mute.position = 0s;
    mute.asOf = {};
    shots.push_back(with(mute).Make(L"untold"));

    // It has an end, and cannot be told to go anywhere in it.
    media::Player fixed = Players::Music();
    fixed.can.seek = false;
    fixed.can.next = fixed.can.previous = false;
    fixed.cover = nullptr;
    shots.push_back(with(fixed).Make(L"no-cover"));

    shots.push_back(Players().Make(L"none"));
    Players closed = with(Players::Music());
    closed.chosen = Sample(L"wmplayer.exe", L"cloudmusic.exe");
    shots.push_back(closed.Make(L"closed"));

    shots.push_back(with(Players::Music()).Make(L"choosing"));
    shots.back().pose = [](PanelStage& stage) {
        const ui::Rect r = stage.bar->WindowBounds();
        stage.scene.PointerDown(r.Center());
        stage.scene.PointerUp(r.Center());
    };
    return shots;
}

// ---- Replay buffer

constexpr double kClock = 1796106401;  // a day in December 2026

// Somebody speaking over music, so that it looks like sound: loud and quiet in phrases, with pauses.
float Speech(double ago) {
    const double phrase = std::fmod(ago, 4.3), word = std::fmod(ago, 0.41) / 0.41;
    const double loud = phrase < 3.2 ? 0.32 * std::pow(std::sin(3.14159 * word), 2) * (0.6 + 0.4 * std::sin(ago * 2.1)) : 0.0;
    return static_cast<float>((0.04 + loud) * std::sin(ago * 2000));
}

void AddFile(json::Value& files, const wchar_t* what, double seconds, double ago, bool silent = false) {
    json::Value f = json::Value::Object();
    f.Set(L"path", Fmt(L"D:\\%ls %.0f.wav", Tr(Str::ReplayFile).c_str(), ago));
    f.Set(L"what", what);
    f.Set(L"seconds", seconds);
    f.Set(L"at", kClock - ago);
    f.Set(L"silent", silent);
    files.Append(std::move(f));
}

struct Recorded {
    std::wstring name;
    double held = 30;  // seconds of sound, put in once the panel is there
    float gain = 1;
    int files = 3;          // saved before
    std::wstring program;   // recorded instead of everything
    // After the sound is there. May move the clock on.
    std::function<void(FakeReplay&, double& clock)> then = {};
};

// The made-up world of the panel being drawn. Draw makes the panels one after the other, so one at a time.
struct ReplayWorld {
    std::shared_ptr<FakeSessions> sessions;
    std::shared_ptr<FakeReplay> replay;
    double clock = kClock;
};

Shot ReplayShot(const Recorded& r) {
    const auto world = std::make_shared<std::shared_ptr<ReplayWorld>>();
    Shot shot;
    shot.name = L"replay-" + r.name;
    shot.large = {760, 560};
    shot.make = [r, world](Surroundings& around) {
        auto w = std::make_shared<ReplayWorld>();
        w->sessions = std::make_shared<FakeSessions>();
        DWORD pid = 100;
        for (const wchar_t* n : {L"Microsoft Edge", L"Windows Media Player", LongName()}) w->sessions->Play(n, ++pid).muted = n[0] == L'W';
        around.settings.Section(L"replay").Set(L"seconds", 30);
        json::Value& mine = around.state.Section(L"panels").At(L"replay");
        mine = json::Value::Object();
        if (r.files) {
            json::Value files = json::Value::Array();
            AddFile(files, L"整台电脑", 30, 340);
            if (r.files > 1) AddFile(files, L"Microsoft Edge", 30, 2700);
            if (r.files > 2) AddFile(files, L"整台电脑", 12.4, 3000, true);
            mine.Set(L"files", std::move(files));
        }
        if (!r.program.empty()) {
            json::Value program = json::Value::Object();
            program.Set(L"key", r.program);
            program.Set(L"name", r.program);
            mine.Set(L"program", std::move(program));
        }
        w->replay = std::make_shared<FakeReplay>(around.settings);
        ReplayOutside outside;
        outside.find = [](const std::wstring&, std::function<void(bool)> done) { done(true); };
        outside.reveal = [](const std::wstring&) {};  // nothing is clicked here, and Explorer is never to open
        outside.after = [](double, std::function<void()>) { return std::make_unique<audio::Subscription>(); };
        outside.clock = [w] { return w->clock; };
        *world = w;
        return MakeReplayPanel(around.services, w->replay, w->sessions, outside);
    };
    shot.run = [world] {
        if (*world) (*world)->sessions->Pump();
    };
    shot.pose = [r, world](PanelStage&) {
        ReplayWorld& w = **world;
        FakeReplay& replay = *w.replay;
        if (r.held > 0) {
            if (replay.state.waiting) replay.Start({audio::CaptureSource::Kind::Program, {}, 7}, r.program, false);
            replay.Hold(r.held, [&](double ago) { return r.gain * Speech(ago); });
        }
        if (r.then) r.then(replay, w.clock);
        replay.Tell();
    };
    return shot;
}

// While it records, as it opens, after saving, when saving failed, when the program is not running, and after another
// source was chosen.
std::vector<Shot> ReplayShots() {
    const auto save = [](const SavedReplay& s, double later) {
        return [=](FakeReplay& r, double& clock) {
            r.Save({});
            r.EndSave(s);
            clock += later;  // so many seconds have passed since
        };
    };
    const SavedReplay saved{SavedReplay::Outcome::Done, Sample(L"D:\\Replay.wav", L"D:\\回放.wav"), L"D:\\", 30};
    const SavedReplay full{SavedReplay::Outcome::Failed, {}, L"C:\\Users\\someone\\Music\\SoundHUD", 0, false, ERROR_DISK_FULL};
    std::vector<Shot> shots;
    for (const Recorded& r : std::vector<Recorded>{
             {L"recording"},
             {L"quiet", 8, 0},
             {L"saved", 30, 1, 3, {}, save(saved, 2)},
             {L"diskfull", 30, 1, 3, {}, save(full, 0)},
             {L"waiting", 0, 1, 3, Sample(L"Racing Game", L"没在运行的游戏")},
             {L"changed", 7, 1, 2, L"Microsoft Edge", [](FakeReplay& r, double&) { r.state.leftover = Replay::Leftover{L"", 30}; }},
             {L"first", 0.3, 1, 0},
         })
        shots.push_back(ReplayShot(r));
    return shots;
}

// ---- App recorder

struct RecorderCase {
    std::wstring name;
    std::function<void(FakeSessions&)> playing;
    // Once the panel is there. The recording has been begun by its button if `records`.
    bool records = false;
    std::function<void(RecordingAt&, FakeSessions&)> then = [](RecordingAt&, FakeSessions&) {};
    bool before = true;  // a file was saved before
    bool open = false;   // the list on the title bar
};

std::vector<Shot> RecorderShots() {
    using Kind = audio::CaptureState::Kind;
    const auto playing = [](int apps) {
        return [apps](FakeSessions& s) {
            DWORD pid = 100;
            for (int i = 0; i < apps; ++i) {
                const std::wstring name = i == 0 ? L"Microsoft Edge" : i == 1 ? std::wstring(LongName()) : Sample(L"App ", L"应用 ") + std::to_wstring(i);
                FakeSessions::Session& one = s.Play(name, ++pid);
                one.active = i != 2;
                one.peak = i ? 0 : 0.2f;
            }
        };
    };
    const auto longOne = [](FakeSessions& s) { s.Play(LongName(), 101).peak = 0.2f; };
    const auto goesOn = [](double seconds, std::function<void(RecordingAt&, FakeSessions&)> more = [](RecordingAt&, FakeSessions&) {}) {
        return [seconds, more](RecordingAt& at, FakeSessions& s) {
            at.Last().wave = [seconds](double ago) { return ago < seconds ? std::abs(Speech(ago)) : 0; };
            at.Last().Is(Kind::Recording);
            at.clock->Pass(seconds);
            more(at, s);
        };
    };
    const auto ends = [goesOn](double seconds, bool sounded, DWORD error) {
        return goesOn(seconds, [=](RecordingAt& at, FakeSessions&) {
            if (!error) at.recording->End(nullptr);
            at.Last().sounded = sounded;
            if (!sounded) at.Last().path.clear();
            at.Last().End(seconds, error);
        });
    };
    std::vector<Shot> shots;
    for (const RecorderCase& c : std::vector<RecorderCase>{
             {L"ready", playing(3)},
             {L"first", playing(0), false, [](RecordingAt&, FakeSessions&) {}, false},
             {L"list", playing(14), false, [](RecordingAt&, FakeSessions&) {}, true, true},
             {L"records", playing(3), true, goesOn(65)},
             {L"begins", longOne, true, goesOn(4), false},
             {L"muted", longOne, true, goesOn(3753, [](RecordingAt& at, FakeSessions& s) {
                  at.Last().wave = nullptr;
                  s.MuteByHand(101, true);
              })},
             {L"closed", playing(3), true, goesOn(33, [](RecordingAt& at, FakeSessions& s) {
                  s.Quit(101);
                  at.Last().Exit(101);
              })},
             {L"saved", playing(3), true, ends(65, true, ERROR_SUCCESS)},
             {L"nothing", playing(3), true, ends(0, false, ERROR_SUCCESS)},
             {L"diskfull", playing(3), true, ends(754, true, ERROR_DISK_FULL)},
             {L"unsupported", longOne, true, [](RecordingAt& at, FakeSessions&) {
                  at.Last().Is(Kind::Unsupported);
                  at.Last().path.clear();
                  at.Last().End(0);
              }, false},
         }) {
        struct World {
            std::shared_ptr<FakeSessions> sessions = std::make_shared<FakeSessions>();
            std::unique_ptr<RecordingAt> at;
        };
        // The panel keeps it, so that it goes before the surroundings it needs.
        const auto world = std::make_shared<std::weak_ptr<World>>();
        Shot shot;
        shot.name = L"record-" + c.name;
        shot.large = {760, 560};
        shot.make = [c, world](Surroundings& around) {
            auto w = std::make_shared<World>();
            c.playing(*w->sessions);
            if (c.before) {
                json::Value last = json::Value::Object();
                last.Set(L"path", Sample(L"D:\\Recording.wav", L"D:\\录音.wav"));
                last.Set(L"what", LongName());
                last.Set(L"seconds", 754);
                last.Set(L"at", RecordingAt::kClock + 4000);
                around.state.Section(L"recorder").Set(L"last", std::move(last));
            }
            w->at = std::make_unique<RecordingAt>(around.services, w->sessions);
            ReplayOutside outside;
            outside.find = [](const std::wstring&, std::function<void(bool)> done) { done(true); };
            outside.reveal = [](const std::wstring&) {};
            outside.clock = [w] { return RecordingAt::kClock + w->at->clock->awake; };
            *world = w;
            return MakeRecordPanel(around.services, w->at->recording, w->sessions, outside);
        };
        shot.run = [world] {
            if (const auto w = world->lock()) w->sessions->Pump();
        };
        shot.pose = [c, world](PanelStage& stage) {
            World& w = *world->lock();
            if (c.records) {
                stage.Click(*FindView<ui::Button>(*stage.content));
                w.sessions->Pump();
                c.then(*w.at, *w.sessions);
                w.sessions->Pump();
            }
            if (c.open) stage.Click(*FindView<ui::DropDown>(*stage.bar));
        };
        shots.push_back(std::move(shot));
    }
    return shots;
}

// wheel-record-<dpi>.png: the sector as it is at first and while it records, at the top and at the side.
bool DrawRecordSectors(const std::wstring& folder, int dpi) {
    const wheel::Item idle{.label = Tr(Str::AppRecorder), .glyph = kAppRecorderGlyph};
    const wheel::Item on{.label = Tr(Str::Stop), .glyph = kAppRecorderGlyph, .on = true, .detail = L"1:02:33"};
    wheel::Wheel w;
    if (!w.Create(GetModuleHandleW(nullptr))) return false;
    w.SetItems({idle, on, {Tr(Str::SaveReplay), kReplayGlyph}, idle, on, {Tr(Str::VoiceMemo), 0xE70B}, idle, {Tr(Str::SoundHistory), 0xE81C}});
    std::wstring error;
    return w.RenderPng(folder + Fmt(L"\\wheel-record-%d.png", dpi), static_cast<UINT>(dpi), 1, 90, true, &error);
}

// ---- Settings

// The blur chosen or not, the question that comes first where there is no discrete GPU, a length of the replay buffer
// from settings.json that is none of those offered, with the list of them open, and the list of the languages.
std::vector<Shot> SettingsShots() {
    // With `opaque`, on a Windows that shows no transparency, for this reason, and in this look.
    const auto make = [](const wchar_t* name, const wchar_t* background, bool discrete, int seconds = 0, std::optional<ui::theme::Look> opaque = {},
                         overlay::Transparency why = overlay::Transparency::EffectsOff) {
        Shot shot;
        shot.name = std::wstring(L"settings-") + name;
        shot.large = {520, 420};
        shot.make = [background, discrete, seconds, opaque, why](Surroundings& around) {
            static std::deque<overlay::BackgroundChoice> chosen;  // for as long as the panels that tell them
            if (background) around.settings.Section(L"overlay").Set(L"background", background);
            overlay::WriteLook(around.settings.Section(L"overlay"), opaque.value_or(ui::theme::CurrentLook()));  // it shows the look it has
            if (seconds) around.settings.Section(L"replay").Set(L"seconds", seconds);
            return MakeSettingsPanel(around.services, chosen.emplace_back(), std::make_shared<FakeReplay>(around.settings),
                                     IdleMicrophone(around.services),
                                     {.hasDiscreteGpu = [discrete] { return discrete; },
                                      .displayLanguage = [] { return std::wstring(L"en-US"); },
                                      .transparency = [opaque, why] { return opaque ? why : overlay::Transparency::Shown; }});
        };
        return shot;
    };
    std::vector<Shot> shots{make(L"dim", nullptr, false), make(L"blur", L"blur", false), make(L"ask", nullptr, false)};
    shots.back().pose = [](PanelStage& stage) {
        const ui::Rect r = FindViews<ui::Segmented>(*stage.content).back()->WindowBounds();
        stage.Click({r.x + r.w * 0.75f, r.Center().y});
    };
    shots.push_back(make(L"look-ask", nullptr, false));  // about Glass, which has to be another look than the one there is
    shots.back().pose = [](PanelStage& stage) { stage.Click(*FindView<ui::Segmented>(*stage.content)); };
    shots.push_back(make(L"glass-solid", nullptr, false, 0, ui::theme::Look::Glass));
    shots.push_back(make(L"blur-dimmed", L"blur", false, 0, ui::theme::Look::Layers));
    shots.push_back(make(L"glass-solid-saver", nullptr, false, 0, ui::theme::Look::Glass, overlay::Transparency::EnergySaver));
    shots.push_back(make(L"blur-dimmed-saver", L"blur", false, 0, ui::theme::Look::Layers, overlay::Transparency::EnergySaver));
    shots.push_back(make(L"length", nullptr, false, 45));
    shots.back().pose = [](PanelStage& stage) { stage.Click(*FindView<ui::DropDown>(*stage.content)); };
    shots.push_back(make(L"language", nullptr, false));
    shots.back().pose = [](PanelStage& stage) { stage.Click(*FindViews<ui::DropDown>(*stage.content).back()); };
    // Push to talk: a key, the question for one, and a key that cannot be it.
    for (const auto& [name, key] : {std::pair{L"key", VK_RCONTROL}, {L"key-asked", 0}, {L"key-refused", VK_VOLUME_UP}}) {
        const auto keyboards = std::make_shared<std::vector<std::unique_ptr<FakeKeyboard>>>();
        Shot shot = make(name, nullptr, false);
        shot.make = [keyboards, key](Surroundings& around) {
            struct Keyed : Panel {
                Keyed(std::unique_ptr<Services> s, std::unique_ptr<Panel> p, overlay::BackgroundChoice* b)
                    : Panel(*s, p->Info()), services(std::move(s)), background(b), panel(std::move(p)) {}
                std::unique_ptr<ui::View> CreateView() override { return panel->CreateView(); }
                void DestroyView() override { panel->DestroyView(); }
                void Refresh() override { panel->Refresh(); }
                std::unique_ptr<Services> services;
                std::unique_ptr<overlay::BackgroundChoice> background;
                std::unique_ptr<Panel> panel;
            };
            keyboards->push_back(std::make_unique<FakeKeyboard>());
            auto services = std::make_unique<Services>(
                Services{.settings = around.settings, .state = around.state, .notices = around.notices, .shell = around.shell, .keys = keyboards->back()->keys});
            auto* background = new overlay::BackgroundChoice;
            overlay::WriteLook(around.settings.Section(L"overlay"), ui::theme::CurrentLook());
            const auto microphone = IdleMicrophone(*services);
            if (key == VK_RCONTROL) microphone->SetTalkKey(VK_RCONTROL);
            auto panel = MakeSettingsPanel(*services, *background, std::make_shared<FakeReplay>(around.settings), microphone,
                                           {.hasDiscreteGpu = [] { return false; },
                                            .displayLanguage = [] { return std::wstring(L"en-US"); },
                                            .transparency = [] { return overlay::Transparency::Shown; }});
            return std::make_unique<Keyed>(std::move(services), std::move(panel), background);
        };
        if (key != VK_RCONTROL) {
            shot.pose = [keyboards, key](PanelStage& stage) {
                stage.Click(*FindView<ui::KeyPicker>(*stage.content));
                if (!key) return;
                FakeKeyboard& keyboard = *keyboards->back();
                keyboard.Tap(static_cast<uint32_t>(key));
                keyboard.Deliver();
            };
        }
        shots.push_back(std::move(shot));
    }
    return shots;
}

// ---- Timers, as a panel and as sectors of the wheel

struct TimersCase {
    const wchar_t* name;
    std::function<void(TimersAt&)> set;
};
const TimersCase kTimersCases[] = {
    {L"usual", [](TimersAt&) {}},
    {L"running", [](TimersAt& t) { t.Start(TimerKind::Sleep, 45), t.Pass(20 * 60), t.Start(TimerKind::Mute, 15), t.Pass(70); }},
    {L"ending", [](TimersAt& t) { t.Start(TimerKind::Sleep, 5), t.Start(TimerKind::Mute, 10), t.Pass(5 * 60 + 12), t.Start(TimerKind::Mute, 120); }},
    // Muted until somebody unmutes it; and the longest time there is, with nothing beyond it to choose.
    {L"muted", [](TimersAt& t) {
         t.PlayGame();
         t.timers->SetMinutes(TimerKind::Mute, 120);
         t.Start(TimerKind::Sleep, 5), t.Pass(6 * 60);
     }}};

std::vector<Shot> TimersShots() {
    std::vector<Shot> shots;
    for (const TimersCase& c : kTimersCases) {
        Shot shot;
        shot.name = std::wstring(L"timers-") + c.name;
        shot.large = {620, 420};
        shot.make = [set = c.set](Surroundings& around) {
            auto world = std::make_unique<TimersAt>(around.services, around.state);
            set(*world);
            // Each of the three panels has a computer of its own, which goes with it.
            struct Both : Panel {
                Both(Services& services, std::unique_ptr<TimersAt> w, std::unique_ptr<Panel> p)
                    : Panel(services, p->Info()), world(std::move(w)), panel(std::move(p)) {}
                std::unique_ptr<ui::View> CreateView() override { return panel->CreateView(); }
                void DestroyView() override { panel->DestroyView(); }
                void Refresh() override { panel->Refresh(); }
                std::unique_ptr<TimersAt> world;
                std::unique_ptr<Panel> panel;
            };
            std::unique_ptr<Panel> panel = MakeTimersPanel(around.services, world->timers);
            return std::make_unique<Both>(around.services, std::move(world), std::move(panel));
        };
        if (c.name == std::wstring(L"usual"))
            shot.pose = [](PanelStage& stage) { stage.scene.PointerMove(FindViews<ui::IconButton>(*stage.content)[1]->WindowBounds().Center()); };
        shots.push_back(std::move(shot));
    }
    return shots;
}

// ---- Scenes, as a panel and as sectors of the wheel

json::Value Written(const char* text) { return json::Parse(text).value_or(json::Value()); }

// As SoundHUD writes them, and the last ones as somebody might.
json::Value SomeScenes() {
    return Written(R"([
      {"id": "meeting", "icon": "meeting", "output": {"device": "headphones", "name": "WH-1000XM5"}, "input": {"device": "headset", "name": "WH-1000XM5"},
       "microphone": "open", "apps": [{"name": "Spotify", "path": "C:\\Music\\music.exe", "muted": true}]},
      {"id": "game", "icon": "game", "output": {"device": "headphones", "name": "WH-1000XM5"}, "volume": {"device": "headphones", "name": "WH-1000XM5", "percent": 62},
       "input": {"device": "headset", "name": "WH-1000XM5"},
       "apps": [{"name": "Baldur's Gate 3", "path": "C:\\Games\\game.exe", "volume": 100, "muted": false}, {"name": "Discord", "path": "C:\\Chat\\chat.exe", "volume": 70, "muted": false},
                {"name": "Spotify", "path": "C:\\Music\\music.exe", "volume": 18, "muted": false}, {"system": true, "volume": 40, "muted": true}]},
      {"id": "music", "icon": "music", "volume": {"device": "speakers", "name": "Realtek(R) Audio", "percent": 45}},
      {"id": "night", "icon": "night", "volume": {"device": "speakers", "name": "Realtek(R) Audio", "percent": 12}, "microphone": "muted"}
    ])");
}
json::Value ManyScenes() {
    json::Value all = SomeScenes();
    for (const SceneIcon& icon : SceneIcons()) all = AddScene(all, NewScene(ReadScenes(all), icon));
    const json::Value byHand = Written(R"([
      {"id": "stream", "icon": "streaming", "name": "Streaming with the second microphone and the monitor speakers",
       "output": {"device": "dac", "name": "FiiO K7 Desktop Balanced Headphone Amplifier"}, "volume": {"device": "dac", "name": "FiiO K7 Desktop Balanced Headphone Amplifier", "percent": 7.5},
       "input": {"device": "xlr", "name": "Focusrite Scarlett Solo (3rd Generation) Analogue 1 + 2"}, "microphone": "muted",
       "apps": [{"name": "A", "path": "C:\\a.exe", "volume": 1}, {"name": "B", "path": "C:\\b.exe", "volume": 2}, {"name": "C", "path": "C:\\c.exe", "volume": 3},
                {"name": "D", "path": "C:\\d.exe", "volume": 4}, {"name": "E", "path": "C:\\e.exe", "volume": 5}, {"name": "F", "path": "C:\\f.exe", "volume": 6},
                {"name": "G", "path": "C:\\g.exe", "volume": 7}, {"name": "H", "path": "C:\\h.exe", "volume": 8}, {"name": "I", "path": "C:\\i.exe", "volume": 9},
                {"name": "J", "path": "C:\\j.exe", "volume": 10}, {"name": "K", "path": "C:\\k.exe", "volume": 11}, {"name": "L", "path": "C:\\l.exe", "volume": 12}]},
      {"id": "friday", "name": "Friday", "icon": "party", "volume": "loud", "output": 3, "apps": "all"},
      {"id": "dnd"}, {"name": "Weihnachtsfeier"}
    ])");
    for (const json::Value& v : byHand.Items()) all.Append(v);
    return all;
}

struct ScenesCase {
    const wchar_t* name;
    json::Value scenes;
    const wchar_t* on = L"";
    const wchar_t* last = L"";  // whose parts are shown first, where none is on
    std::function<void(PanelStage&, ScenesAt&)> pose = [](PanelStage&, ScenesAt&) {};
};
ui::IconButton& WayOf(PanelStage& stage) { return *FindView<ui::IconButton>(*stage.bar); }
// Not by the pointer: in the least panel it is out of sight.
void Plus(PanelStage& stage) {
    ui::View& tiles = *FindViews<ui::ScrollView>(*stage.content)[0]->Content().Children()[0];
    dynamic_cast<ui::Pressable&>(*tiles.Children().back()).onClick();
}

std::vector<ScenesCase> ScenesCases() {
    const auto edit = [](PanelStage& stage, ScenesAt&) { stage.Click(WayOf(stage)); };
    return {
        {L"usual", SomeScenes(), L"game", L"", [](PanelStage& stage, ScenesAt&) { stage.scene.PointerMove(FindViews<ui::Tile>(*stage.content)[2]->WindowBounds().Center()); }},
        {L"off", SomeScenes()},
        {L"none", json::Value::Array()},
        {L"many", ManyScenes(), L"stream"},
        {L"choose", SomeScenes(), L"game", L"", [](PanelStage& stage, ScenesAt&) { Plus(stage); }},
        {L"edit", SomeScenes(), L"game", L"", edit},
        {L"edit-long", ManyScenes(), L"", L"stream", edit},
        {L"edit-broken", ManyScenes(), L"", L"friday", edit},
        {L"icon", SomeScenes(), L"game", L"", [edit](PanelStage& stage, ScenesAt& at) {
             edit(stage, at);
             stage.Step();
             dynamic_cast<ui::Pressable&>(*FindView<ui::Button>(*stage.content)->Parent()->Children()[0]).onClick();
         }},
        {L"updated", SomeScenes(), L"game", L"", [edit](PanelStage& stage, ScenesAt& at) {
             edit(stage, at);
             stage.Step();
             FindView<ui::Button>(*stage.content)->onClick();
             at.Run();
         }},
    };
}

// A computer on which this scene is on, if any.
std::unique_ptr<ScenesAt> SceneWorld(const ScenesCase& c, Services& services, Store& settings, Store& state) {
    settings.Set(L"scenes", c.scenes);
    auto world = std::make_unique<ScenesAt>(services, state);
    if (*c.last) state.Section(L"scenes").Set(L"last", c.last);
    world->sessions->Play(kGame, 1).name = L"Baldur's Gate 3";
    world->sessions->Play(kMusic, 2).name = L"Spotify";
    world->Start();
    if (*c.on) world->scenes->TurnOn(c.on, nullptr), world->Run();
    return world;
}

std::vector<Shot> ScenesShots() {
    std::vector<Shot> shots;
    for (const ScenesCase& c : ScenesCases()) {
        Shot shot;
        shot.name = std::wstring(L"scenes-") + c.name;
        shot.large = {620, 440};
        const auto made = std::make_shared<std::vector<ScenesAt*>>();
        shot.make = [c, made](Surroundings& around) {
            struct Both : Panel {
                Both(Services& services, std::unique_ptr<ScenesAt> w, std::unique_ptr<Panel> p)
                    : Panel(services, p->Info()), world(std::move(w)), panel(std::move(p)) {}
                std::unique_ptr<ui::View> CreateView() override { return panel->CreateView(); }
                std::unique_ptr<ui::View> CreateBar() override { return panel->CreateBar(); }
                void DestroyView() override { panel->DestroyView(); }
                void Refresh() override { panel->Refresh(); }
                std::unique_ptr<ScenesAt> world;
                std::unique_ptr<Panel> panel;
            };
            std::unique_ptr<ScenesAt> world = SceneWorld(c, around.services, around.settings, around.state);
            made->push_back(world.get());
            std::unique_ptr<Panel> panel = MakeScenesPanel(around.services, world->scenes);
            return std::make_unique<Both>(around.services, std::move(world), std::move(panel));
        };
        shot.pose = [c, made](PanelStage& stage) { c.pose(stage, *made->back()); };
        shots.push_back(std::move(shot));
    }
    return shots;
}

// ---- Wheel: the panel in which it is arranged

struct WheelCase {
    const wchar_t* name;
    std::vector<std::wstring> sectors;
    json::Value scenes = json::Value::Array();
    // With the pointer: where the middle of the ring is, and how far from it the symbols are.
    std::function<void(ui::Scene&, ui::Point middle, float away)> pose = [](ui::Scene&, ui::Point, float) {};
    bool desk = false;  // on the overlay, where there is room for the card, and not by itself in three sizes
};

// The panel with the world behind it.
std::unique_ptr<Panel> WheelPanelOf(const WheelCase& c, Surroundings& around) {
    struct Both : Panel {
        Both(Services& services, std::unique_ptr<ScenesAt> w, std::unique_ptr<Panel> p)
            : Panel(services, p->Info()), world(std::move(w)), panel(std::move(p)) {}
        std::unique_ptr<ui::View> CreateView() override { return panel->CreateView(); }
        std::unique_ptr<ui::View> CreateBar() override { return panel->CreateBar(); }
        void DestroyView() override { panel->DestroyView(); }
        void Refresh() override { panel->Refresh(); }
        std::unique_ptr<ScenesAt> world;
        std::unique_ptr<Panel> panel;
    };
    auto world = SceneWorld({L"", c.scenes}, around.services, around.settings, around.state);
    const auto sectors = std::make_shared<Sectors>(around.settings);
    if (!c.sectors.empty()) sectors->Set(c.sectors);
    auto panel = MakeWheelPanel(around.services, sectors, world->scenes);
    return std::make_unique<Both>(around.services, std::move(world), std::move(panel));
}

std::vector<WheelCase> WheelCases() {
    const auto click = [](ui::Scene& scene, ui::Point at) { scene.PointerMove(at), scene.PointerDown(at), scene.PointerUp(at); };
    const auto top = [click](ui::Scene& scene, ui::Point middle, float away) {
        click(scene, {middle.x, middle.y - away});
        scene.PointerMove({middle.x + 230, middle.y});
    };
    const std::vector<std::wstring> seven{L"output", L"media.play_pause", L"solo", L"mute.foreground", L"scene", L"replay.save", L"mic.mute"},
        five{L"output", L"media.previous", L"media.play_pause", L"media.next", L"ab"};
    return {
        {L"eight", {}},
        {L"seven", seven},
        {L"five", five},
        {L"three", {L"output", L"solo", L"mute.foreground"}},
        {L"two", {L"mic.mute", L"scene.night"}, SomeScenes()},
        {L"strange", {L"output", L"output.next", L"solo", L"scene.gone", L"solo", L"scene.stream"}, ManyScenes()},
        {L"lit", {}, json::Value::Array(), [](ui::Scene& scene, ui::Point middle, float away) { scene.PointerMove({middle.x + away, middle.y}); }},
        {L"plus", five, json::Value::Array(), [](ui::Scene& scene, ui::Point middle, float) { scene.PointerMove(middle); }},
        {L"dragged", {}, json::Value::Array(), [](ui::Scene& scene, ui::Point middle, float away) {
             const ui::Point from{middle.x, middle.y - away};
             scene.PointerMove(from), scene.PointerDown(from);
             scene.PointerMove({middle.x + away * 0.8f, middle.y - away * 0.4f});
             scene.PointerMove({middle.x + away * 0.95f, middle.y + away * 0.25f});
         }},
        {L"card", {}, json::Value::Array(), top, true},
        {L"card-scenes", seven, SomeScenes(), top, true},
        {L"card-many", seven, ManyScenes(), top, true},
        {L"card-plus", five, json::Value::Array(), [click](ui::Scene& scene, ui::Point middle, float) { click(scene, middle); }, true},
    };
}

std::vector<Shot> WheelShots() {
    std::vector<Shot> shots;
    for (const WheelCase& c : WheelCases()) {
        if (c.desk) continue;
        Shot shot;
        shot.name = std::wstring(L"wheel-panel-") + c.name;
        shot.large = {460, 480};
        shot.make = [c](Surroundings& around) { return WheelPanelOf(c, around); };
        shot.pose = [c](PanelStage& stage) {
            const ui::Rect r = stage.content->WindowBounds();
            const float wide = std::min(std::min(r.w - 28, r.h - 14), 300.0f);
            c.pose(stage.scene, {r.x + r.w / 2, r.y + (r.h - 14) / 2}, 106 * wide / 300);
        };
        shots.push_back(std::move(shot));
    }
    return shots;
}

// wheel-scenes-<case>-<dpi>.png: the sector of the scenes at the top and at the side, one of its own for some of them, and
// the one at the top being scrolled on.
bool DrawSceneSectors(const ScenesCase& c, const std::wstring& folder, int dpi) {
    Surroundings around;
    const std::unique_ptr<ScenesAt> world = SceneWorld(c, around.services, around.settings, around.state);
    SectorAction& scene = world->Sector();
    const auto one = [&](const wchar_t* id) {
        SectorAction* sector = world->actions.Find(std::wstring(L"scene.") + id);
        return sector ? sector->Describe(nullptr) : wheel::Item{Tr(Str::Overlay), 0xE8A9};
    };
    wheel::Wheel w;
    if (!w.Create(GetModuleHandleW(nullptr))) return false;
    const wheel::Item any = scene.Describe(nullptr);
    w.SetItems({any, one(L"meeting"), any, one(L"night"), any, one(L"game"), any, one(L"stream")});
    wheel::Center center;
    if (scene.Scroll(-1, &center)) w.SetCenter(center);
    std::wstring error;
    return w.RenderPng(folder + L"\\wheel-scenes-" + c.name + Fmt(L"-%d.png", dpi), static_cast<UINT>(dpi), 0, 90, true, &error);
}

// scenes-notice-<dpi>.png: what is said when one comes or goes, one below the other.
// One below the other.
bool DrawNotices(const std::vector<ui::Notice>& all, const std::wstring& file, int dpi) {
    constexpr float kLine = 72;
    const ui::Size sheet{560, kLine * static_cast<float>(all.size()) + 40};
    const float scale = dpi / 96.0f;
    ui::Offscreen out(sheet, scale);
    if (!out.Ok()) return false;
    out.Backdrop(g_desktop);
    ui::Scene scene;
    scene.Resize(sheet, scale);
    float y = 28;
    for (const ui::Notice& notice : all) {
        // Read before it is drawn: nobody waits for it here.
        if (!notice.iconPath.empty()) ui::program_icons::Load(notice.iconPath, static_cast<int>(std::lround(ui::NoticeView::kPicture * scale)));
        ui::Layer& layer = scene.AddLayer();
        layer.SetOutset(ui::theme::kNoticeShadow.Extent());
        layer.SetRoot<ui::NoticeView>().Set(notice);
        const ui::Size size = layer.Measure({480, 48});
        layer.SetBounds({std::round((sheet.w - size.w) / 2), y, size.w, size.h});
        y += kLine;
    }
    scene.Layout();
    out.Draw(scene, {0, 0});
    return out.Save(file);
}

bool DrawSceneNotices(const std::wstring& folder, int dpi) {
    std::vector<ui::Notice> all;
    const auto said = [&](const wchar_t* id, const std::function<void(ScenesAt&)>& before) {
        Surroundings around;
        const std::unique_ptr<ScenesAt> world = SceneWorld({L"", ManyScenes()}, around.services, around.settings, around.state);
        before(*world);
        around.notices.shown.clear();
        world->scenes->TurnOn(id, nullptr);
        world->Run();
        all.insert(all.end(), around.notices.shown.begin(), around.notices.shown.end());
    };
    const auto muted = [](ScenesAt& at) {
        at.microphone.microphone->SetMuted(true);
        LookUntil([&] { return at.mics->Muted(L"headset"); });
        at.Run();
    };
    said(L"music", [](ScenesAt&) {});
    said(L"meeting", muted);
    said(L"stream", [](ScenesAt&) {});
    said(L"game", [](ScenesAt& at) { at.Unplug(L"headphones", L"speakers"); });
    said(L"game", [](ScenesAt& at) { at.outputs->refuse = true; });
    // And one that goes.
    Surroundings around;
    const std::unique_ptr<ScenesAt> world = SceneWorld({L"", SomeScenes(), L"night"}, around.services, around.settings, around.state);
    world->scenes->TurnOff(nullptr);
    world->Run();
    all.push_back(around.notices.shown.back());

    return DrawNotices(all, folder + Fmt(L"\\scenes-notice-%d.png", dpi), dpi);
}

// ---- A/B on the wheel, and what it says

// Three apps play. With `groups`, two of them are in A and one is in B.
struct AbWorld {
    explicit AbWorld(bool groups = true) {
        const auto play = [&](const std::wstring& path, const std::wstring& name) {
            audio::Session& s = sessions->Play(path, static_cast<DWORD>(sessions->world.size() + 1));
            s.name = name;
        };
        // Programs that are there, for their icons.
        play(Folder(L"%SystemRoot%") + L"\\System32\\mmc.exe", LongName());
        play(Folder(L"%SystemRoot%") + L"\\explorer.exe", Sample(L"Windows Explorer", L"资源管理器"));
        play(Folder(L"%ProgramFiles(x86)%") + L"\\Microsoft\\Edge\\Application\\msedge.exe", L"Microsoft Edge");
        // Nothing is muted before it is written down.
        wchar_t folder[MAX_PATH] = L"", name[MAX_PATH] = L"";
        GetTempPathW(MAX_PATH, folder);
        GetTempFileNameW(folder, L"mxb", 0, name);
        file = name;
        DeleteFileW(name);
        around.state.Load(file);
        auto silencer = std::make_shared<Silencer>(around.services, sessions, [](const std::wstring&) { return true; });
        RegisterSolo(actions, silencer);
        ab = RegisterAb(around.services, actions, sessions, silencer);
        if (!groups) return;
        Put(1, AbGroup::A);
        Put(2, AbGroup::A);
        Put(0, AbGroup::B);
    }
    ~AbWorld() {
        actions = {};
        ab.reset();
        DeleteFileW(file.c_str());
    }
    void Put(int app, AbGroup group) {
        const audio::Session& s = sessions->world[app];
        ab->Put({s.name, s.path}, group);
    }
    void Front(int app) {
        sessions->front = {};
        if (app >= 0) sessions->front = {sessions->world[app].pid, sessions->world[app].path, sessions->world[app].name};
    }
    // Runs the sector, and returns what it says about it.
    ui::Notice Run(const wchar_t* sector = L"ab") {
        around.notices.shown.clear();
        actions.Find(sector)->Run(Window());
        sessions->Pump();
        return around.notices.shown.empty() ? ui::Notice{} : around.notices.shown.back();
    }
    wheel::Item Item() {
        actions.Find(L"ab")->Describe(Window());
        sessions->Pump();
        return actions.Find(L"ab")->Describe(Window());
    }
    static HWND Window() { return reinterpret_cast<HWND>(1); }

    std::wstring file;
    Surroundings around;
    std::shared_ptr<FakeSessions> sessions = std::make_shared<FakeSessions>();
    Actions actions;
    std::shared_ptr<AbStatus> ab;
};

// Turned off, the one group heard, the other one, about to be turned off, and with a group missing. In the middle what
// the mouse wheel has picked.
bool DrawAbSectors(const std::wstring& folder, int dpi, bool off) {
    AbWorld world, none(false);
    const wheel::Item idle = world.Item();
    none.Front(0);
    const wheel::Item first = none.Item();
    none.Put(0, AbGroup::A);
    none.Front(1);
    none.actions.Find(L"ab")->Dismiss();
    const wheel::Item second = none.Item();
    world.Run();
    const wheel::Item b = world.Item();
    world.Run();
    const wheel::Item a = world.Item();
    wheel::Center center;
    SectorAction& sector = *world.actions.Find(L"ab");
    sector.Scroll(1, &center);
    const wheel::Item ending = world.Item();
    if (!off) sector.Scroll(-1, &center);
    wheel::Wheel w;
    if (!w.Create(GetModuleHandleW(nullptr))) return false;
    w.SetItems({off ? ending : a, {Tr(Str::PlayPause), 0xE768}, b, {.label = Tr(Str::Solo), .iconText = kSoloIcon}, idle, first, off ? a : ending, second});
    w.SetCenter(center);
    std::wstring error;
    return w.RenderPng(folder + (off ? L"\\wheel-ab-off" : L"\\wheel-ab") + Fmt(L"-%d.png", dpi), static_cast<UINT>(dpi), 0, 90, true, &error);
}

bool DrawAbNotices(const std::wstring& folder, int dpi) {
    std::vector<ui::Notice> all;
    AbWorld making(false);
    making.Front(1);
    all.push_back(making.Run());
    all.push_back(making.Run());  // it is there already
    making.Front(-1);
    all.push_back(making.Run());
    AbWorld world;
    all.push_back(world.Run());
    all.push_back(world.Run());
    world.Front(1);
    all.push_back(world.Run(L"solo"));
    all.push_back(world.Run());
    world.Run();
    world.Run(L"solo");
    for (const DWORD pid : {2, 3}) world.sessions->Quit(pid);
    world.sessions->Pump();
    all.push_back(world.around.notices.shown.back());
    world.ab->SwitchTo(AbGroup::A, nullptr);  // nobody is there to be heard
    world.sessions->Pump();
    all.push_back(world.around.notices.shown.back());
    AbWorld ends;
    ends.Run();
    ends.ab->TurnOff(nullptr);
    all.push_back(ends.around.notices.shown.back());
    return DrawNotices(all, folder + Fmt(L"\\ab-notice-%d.png", dpi), dpi);
}

// ---- The microphone, as a panel and as sectors of the wheel

struct MicCase {
    const wchar_t* name;
    uint32_t key = 0;        // for push to talk
    bool held = false;
    int recording = 3;       // programs
    bool muted = false;
    std::function<void(MicPanelAt&)> before = [](MicPanelAt&) {};       // before it is seen
    std::function<void(MicPanelAt&, PanelStage&)> then = [](MicPanelAt&, PanelStage&) {};  // when it is there
};

// Somebody who speaks so loud, in such a room.
std::vector<audio::Frame> Spoken(double seconds, float loud, float room) {
    std::vector<audio::Frame> all(static_cast<size_t>(seconds * audio::kRate));
    uint32_t random = 1;
    for (size_t i = 0; i < all.size(); ++i) {
        const double t = static_cast<double>(i) / audio::kRate, in = std::fmod(t, 0.3);
        random = random * 1664525 + 1013904223;
        const float noise = room * (static_cast<float>(random >> 16) / 32768.0f - 1);
        const float voice = std::fmod(t, 1.5) < 1.2 && in < 0.2 ? loud * static_cast<float>(std::sin(in / 0.2 * 3.1416) * std::sin(t * 880)) : 0;
        all[i].left = all[i].right = voice + noise;
    }
    return all;
}
// The test has run over this.
void Tested(MicPanelAt& mic, float loud, float room) {
    mic.test->Start();
    HandleUntil([&] { return mic.testing.ears == 1 || !mic.test->Running(); });
    mic.testing.Hear(Spoken(MicTest::kWaking + 5, loud, room));
    mic.at.clock->Pass(MicTest::kWaking + MicTest::kSeconds + 0.01);
    if (mic.playedAll) mic.playedAll(S_OK);
}

std::vector<MicCase> MicCases() {
    using Kind = audio::CaptureState::Kind;
    const auto press = [](MicPanelAt&, PanelStage& stage) { stage.Click(*FindViews<ui::Pressable>(*stage.content)[1]); };
    std::vector<MicCase> all{
        {.name = L"usual"},
        {.name = L"muted", .muted = true},
        {.name = L"waiting", .key = VK_RCONTROL},
        {.name = L"talking", .key = VK_RCONTROL, .held = true},
        {.name = L"muted-by-hand", .key = VK_RCONTROL, .muted = true},
        {.name = L"listening", .then = press},
        {.name = L"recording", .recording = 1, .then = [](MicPanelAt& mic, PanelStage&) {
             mic.test->Start();
             HandleUntil([&] { return mic.testing.ears == 1; });
             mic.at.clock->Pass(3.1);
         }},
        {.name = L"playing", .recording = 1, .then = [](MicPanelAt& mic, PanelStage&) {
             mic.test->Start();
             HandleUntil([&] { return mic.testing.ears == 1; });
             mic.testing.Hear(Spoken(MicTest::kWaking + 5, 0.3f, 0.001f));
             mic.at.clock->Pass(MicTest::kWaking + MicTest::kSeconds + 0.01);
             mic.played = 1.6;
         }},
        {.name = L"good", .recording = 0, .then = [](MicPanelAt& mic, PanelStage&) { Tested(mic, 0.3f, 0.0005f); }},
        {.name = L"quiet", .recording = 0, .then = [](MicPanelAt& mic, PanelStage&) { Tested(mic, 0.01f, 0.0002f); }},
        {.name = L"noisy", .recording = 0, .then = [](MicPanelAt& mic, PanelStage& stage) {
             Tested(mic, 0.2f, 0.03f);
             stage.Step();
             stage.scene.PointerMove(FindViews<ui::Pressable>(*stage.content)[2]->WindowBounds().Center());
         }},
        {.name = L"silent", .recording = 0, .then = [](MicPanelAt& mic, PanelStage&) { Tested(mic, 0, 0); }},
        {.name = L"none", .recording = 0, .before = [](MicPanelAt& mic) {
             mic.at.mics->Plug(L"headset", false);
             mic.at.inputs->Set({}, L"");
             *mic.hasVolume = false;
         }},
        {.name = L"no-permission", .recording = 0, .before = [](MicPanelAt& mic) { mic.level.state.kind = Kind::NoPermission; }},
        {.name = L"in-use", .recording = 1, .before = [](MicPanelAt& mic) { mic.level.state.kind = Kind::InUse; }},
        {.name = L"many", .recording = 14, .before = [](MicPanelAt& mic) {
             mic.at.inputs->Set({{L"headset", Sample(L"Headset Microphone with a Very Long Name", L"名字很长的耳机麦克风"), L"2- Focusrite Scarlett 18i20 USB Audio Interface"}}, L"headset");
         }},
        {.name = L"devices", .then = [](MicPanelAt&, PanelStage& stage) { stage.Click(*FindView<ui::DropDown>(*stage.bar)); }},
        {.name = L"hover", .then = [](MicPanelAt&, PanelStage& stage) { stage.scene.PointerMove(FindViews<ui::Picture>(*stage.content)[1]->WindowBounds().Center()); }},
    };
    return all;
}

std::vector<Shot> MicShots() {
    std::vector<Shot> shots;
    for (const MicCase& c : MicCases()) {
        Shot shot;
        shot.name = std::wstring(L"mic-") + c.name;
        shot.large = {560, 420};
        auto made = std::make_shared<std::vector<MicPanelAt*>>();  // the panels there are, the newest last
        shot.make = [c, made](Surroundings& around) {
            struct Both : Panel {
                Both(std::unique_ptr<FakeKeyboard> k, std::unique_ptr<Services> s, std::unique_ptr<MicPanelAt> w)
                    : Panel(*s, w->panel->Info()), keyboard(std::move(k)), services(std::move(s)), world(std::move(w)) {}
                void Start() override { world->panel->Start(); }
                void Stop() override { world->panel->Stop(); }
                std::unique_ptr<ui::View> CreateView() override { return world->panel->CreateView(); }
                std::unique_ptr<ui::View> CreateBar() override { return world->panel->CreateBar(); }
                void DestroyView() override { world->panel->DestroyView(); }
                void Refresh() override { world->panel->Refresh(); }
                std::unique_ptr<FakeKeyboard> keyboard;
                std::unique_ptr<Services> services;
                std::unique_ptr<MicPanelAt> world;
            };
            auto keyboard = std::make_unique<FakeKeyboard>();
            auto services = std::make_unique<Services>(Services{.settings = around.settings, .state = around.state, .notices = around.notices, .shell = around.shell, .keys = keyboard->keys});
            auto mic = std::make_unique<MicPanelAt>(*services, around.state);
            mic->at.inputs->Set({{L"headset", Sample(L"Headset Microphone", L"耳机麦克风"), L"2- WH-1000XM5"}, {L"desk", Sample(L"Microphone", L"麦克风"), L"Realtek(R) Audio"}}, L"headset");
            const World programs = c.recording > 5 ? ManyPrograms() : Programs(c.recording);
            for (int i = 0; i < c.recording; ++i) {
                FakeSessions::Session s = programs.sessions->world[static_cast<size_t>(i)];
                s.device = L"headset";
                s.active = true;
                mic->recording->world.push_back(s);
            }
            c.before(*mic);
            mic->Start(c.key);
            if (c.muted) mic->at.microphone->SetMuted(true);
            if (c.held) {
                mic->at.Until(MicrophoneAt::State::Waiting);
                keyboard->Press(c.key);
            }
            mic->level.Hear(Spoken(0.5, 0.35f, 0.0005f));
            mic->at.clock->Pass(0.1);
            made->push_back(mic.get());
            return std::make_unique<Both>(std::move(keyboard), std::move(services), std::move(mic));
        };
        shot.run = [made] {
            MicPanelAt& mic = *made->back();
            mic.at.inputs->Tell();
            mic.recording->Pump();
            mic.recording->Tell();
        };
        shot.pose = [c, made](PanelStage& stage) { c.then(*made->back(), stage); };
        shots.push_back(std::move(shot));
    }
    return shots;
}

// wheel-mic-<dpi>.png: the sectors of the microphone as they can be, with Voice memo going on.
bool DrawMicSectors(const std::wstring& folder, int dpi) {
    const auto item = [&](std::function<void(MicrophoneAt&)> set, const wchar_t* sector, uint32_t key = 0) {
        Surroundings own;
        FakeKeyboard keyboard;
        Services services{.settings = own.settings, .state = own.state, .notices = own.notices, .shell = own.shell, .keys = keyboard.keys};
        MicrophoneAt at(services, own.state);
        at.Start(key);
        RegisterMicTest(services, at.actions, at.microphone);
        RegisterMemo(services, at.actions, at.microphone);
        set(at);
        const auto watch = at.microphone->Watch([] {});
        LookUntil([&] { return at.Now() != MicrophoneAt::State::Unknown; });
        return at.actions.Find(sector)->Describe(nullptr);
    };
    const auto muted = [](MicrophoneAt& at) { at.microphone->SetMuted(true); };
    const auto none = [](MicrophoneAt& at) { at.mics->Plug(L"headset", false); };
    const auto usual = [](MicrophoneAt&) {};
    const wheel::Item memo = item(usual, L"memo");
    wheel::Wheel w;
    if (!w.Create(GetModuleHandleW(nullptr))) return false;
    w.SetItems({item(usual, L"mic.mute"), item(muted, L"mic.mute"), item(usual, L"mic.mute", VK_RCONTROL), item(none, L"mic.mute"), item(usual, L"mic.test"),
                item(usual, L"input"), memo, {.label = Tr(Str::SaveMemo), .glyph = memo.glyph, .on = true, .detail = L"12:34"}});
    std::wstring error;
    return w.RenderPng(folder + Fmt(L"\\wheel-mic-%d.png", dpi), static_cast<UINT>(dpi), 1, 90, true, &error);
}

// wheel-timers-<case>-<dpi>.png: both sectors at the top and at the side, the one at the side being scrolled on.
bool DrawSectors(const TimersCase& c, const std::wstring& folder, int dpi) {
    Surroundings around;
    TimersAt world(around.services, around.state);
    c.set(world);
    SectorAction& mute = *world.actions.Find(L"mute.timed");
    SectorAction& sleep = *world.actions.Find(L"sleep.timer");
    const wheel::Item m = mute.Describe(nullptr), s = sleep.Describe(nullptr);
    wheel::Wheel w;
    if (!w.Create(GetModuleHandleW(nullptr))) return false;
    w.SetItems({m, {Tr(Str::PlayPause), 0xE768}, s, {Tr(Str::Overlay), 0xE8A9}, s, {Tr(Str::SaveReplay), kReplayGlyph}, m, {Tr(Str::SoundHistory), 0xE81C}});
    wheel::Center center;
    sleep.Scroll(1, &center);
    w.SetCenter(center);
    std::wstring error;
    return w.RenderPng(folder + L"\\wheel-timers-" + c.name + Fmt(L"-%d.png", dpi), static_cast<UINT>(dpi), 2, 90, true, &error);
}

// ---- Rules

std::vector<rules::AppSound> AppsThatNotify() {
    const std::wstring w = Folder(L"%SystemRoot%"), p = Folder(L"%ProgramFiles(x86)%");
    return {{{L"1"}, Sample(L"Calculator", L"计算器"), w + L"\\System32\\calc.exe", true},
            {{L"2"}, L"Microsoft Edge", p + L"\\Microsoft\\Edge\\Application\\msedge.exe", true},
            {{L"3"}, Sample(L"Notepad", L"记事本"), w + L"\\System32\\notepad.exe", false},
            {{L"4"}, Sample(L"Paint", L"画图"), w + L"\\System32\\mspaint.exe", true},
            {{L"5"}, Sample(L"Security and maintenance", L"安全和维护"), L"", true},
            {{L"6"}, Sample(L"Windows Explorer", L"资源管理器"), w + L"\\explorer.exe", false}};
}

struct RulesCase {
    const wchar_t* name;
    int limit;                       // of the current device; 100 for none
    bool keep;
    int fresh;                       // 100 for none
    bool unplug, keys;
    bool device = true;
    std::vector<rules::AppSound> sounds;
    bool open = false;               // the list of them
    const wchar_t* point = nullptr;  // where the pointer is: on this text
};

std::vector<Shot> RulesShots() {
    std::vector<rules::AppSound> many = AppsThatNotify();
    for (int i = 7; i < 40; ++i)
        many.push_back({{std::to_wstring(i)}, i % 5 == 0 ? std::wstring(LongName()) + Fmt(L" %d", i) : Fmt(Sample(L"App %d", L"应用 %d"), i), L"", i % 3 != 0});
    const std::vector<RulesCase> cases = {
        {L"off", 100, false, 100, false, false},
        {L"usual", 70, true, 40, true, true},
        {L"mixed", 100, true, 100, false, true, true, {}, false, Tr(Str::AppNotificationSounds).c_str()},
        {L"least", 5, false, 5, false, false},
        {L"no-device", 60, true, 40, true, true, false},
        {L"sounds", 70, true, 100, true, false, true, AppsThatNotify(), true},
        {L"sounds-many", 100, false, 100, false, false, true, many, true},
        {L"sounds-none", 100, false, 100, false, false, true, {}, true},
    };
    std::vector<Shot> shots;
    for (const RulesCase& c : cases) {
        Shot shot;
        shot.name = std::wstring(L"rules-") + c.name;
        shot.large = {600, 460};
        shot.make = [c](Surroundings& around) {
            json::Value& set = around.settings.Section(L"rules");
            if (c.limit < 100) set.At(L"volumeLimits").Set(L"speakers", c.limit);
            if (c.keep) set.Set(L"keepAppVolumes", true);
            if (c.fresh < 100) set.Set(L"newAppVolume", c.fresh);
            if (c.unplug) set.Set(L"pauseOnUnplug", true);
            if (c.keys) set.Set(L"volumeKeys", true);
            auto world = std::make_unique<RulesAt>(around.services);
            world->sounds = c.sounds;
            world->endpoint.name = Sample(L"Speakers (Realtek(R) Audio)", L"扬声器 (Realtek(R) Audio)");
            if (!c.device) world->endpoint = {};
            world->Start();
            struct Both : Panel {
                Both(Services& services, std::unique_ptr<RulesAt> w, std::unique_ptr<Panel> p)
                    : Panel(services, p->Info()), world(std::move(w)), panel(std::move(p)) {}
                std::unique_ptr<ui::View> CreateView() override { return panel->CreateView(); }
                void DestroyView() override { panel->DestroyView(); }
                void Refresh() override { panel->Refresh(); }
                std::unique_ptr<RulesAt> world;
                std::unique_ptr<Panel> panel;
            };
            std::unique_ptr<Panel> panel = MakeRulesPanel(around.services, world->rules, [endpoint = world->endpoint] { return endpoint; });
            return std::make_unique<Both>(around.services, std::move(world), std::move(panel));
        };
        shot.pose = [open = c.open, point = c.point ? std::wstring(c.point) : std::wstring()](PanelStage& stage) {
            for (ui::Label* l : FindViews<ui::Label>(*stage.content)) {
                if (open && l->Text() == Tr(Str::AppNotificationSounds)) {
                    FindView<ui::ScrollView>(*stage.content)->ScrollIntoView(*l);
                    stage.scene.Layout();
                    return stage.Click(*l);
                }
                if (!point.empty() && l->Text() == point) return stage.scene.PointerMove(l->WindowBounds().Center());
            }
        };
        shot.steps = 50;
        shots.push_back(std::move(shot));
    }
    return shots;
}

// The notice of the volume keys, at several volumes one below the other.
bool DrawLevels(const std::wstring& folder, int dpi) {
    using Tone = ui::Notice::Tone;
    struct Example {
        std::wstring device;
        wchar_t glyph;
        int percent, most;
        Tone tone;
    };
    const std::wstring longer = Sample(L"Output device with a name too long for a whole line (S/PDIF)", L"名字很长的输出设备，写满一整行还不够 (S/PDIF)");
    const std::vector<Example> all = {
        {L"Realtek(R) Audio", 0xE7F5, 42, 100, Tone::Plain}, {L"WH-1000XM5", 0xE7F6, 100, 100, Tone::Plain},
        {L"Realtek(R) Audio", 0xE7F5, 34, 60, Tone::Plain},  {L"Realtek(R) Audio", 0xE7F5, 60, 60, Tone::Plain},
        {L"Realtek(R) Audio", 0xE74F, 42, 100, Tone::Off},   {L"Realtek(R) Audio", 0xE7F5, 0, 100, Tone::Plain},
        {L"Realtek(R) Audio", 0xE7F5, 2, 60, Tone::Plain},   {longer, 0xE7F4, 8, 100, Tone::Plain},
    };
    constexpr float kLine = 72;
    const float scale = dpi / 96.0f;
    const ui::Size sheet{560, kLine * static_cast<float>(all.size()) + 40};
    ui::Offscreen out(sheet, scale);
    if (!out.Ok()) return false;
    out.Backdrop(g_desktop);
    ui::Scene scene;
    scene.Resize(sheet, scale);
    float y = 28;
    for (const Example& e : all) {
        ui::Layer& layer = scene.AddLayer();
        layer.SetOutset(ui::theme::kNoticeShadow.Extent());
        ui::Notice notice{e.device, {}, {}, e.glyph, e.tone};
        notice.level = ui::Notice::Level{e.percent, e.most};
        layer.SetRoot<ui::NoticeView>().Set(notice);
        const ui::Size size = layer.Measure({480, 48});
        layer.SetBounds({std::round((sheet.w - size.w) / 2), y, size.w, size.h});
        y += kLine;
    }
    scene.Layout();
    out.Draw(scene, {0, 0});
    return out.Save(folder + Fmt(L"\\volume-notice-%d.png", dpi));
}

// ---- Audio paths

struct PathsWorld : PathsAt {
    // Four outputs and two microphones; the first of each is the default one. The headset has one end in both lists.
    PathsWorld() {
        using audio::DeviceForm;
        outputs->Set(UsualDevices(), L"1");
        inputs->Set({{L"m", Sample(L"Microphone", L"麦克风"), L"Realtek(R) Audio", DeviceForm::Microphone, 0, L"HDAUDIO"},
                     {L"h", Sample(L"Headset", L"头戴式耳机"), L"WH-1000XM5", DeviceForm::Headset, 0, L"BTHENUM"}},
                    L"m");
    }
    static std::wstring Edge() { return Folder(L"%ProgramFiles(x86)%") + L"\\Microsoft\\Edge\\Application\\msedge.exe"; }
    static std::wstring Player() { return Folder(L"%ProgramFiles(x86)%") + L"\\Windows Media Player\\wmplayer.exe"; }
    static std::wstring Explorer() { return Folder(L"%SystemRoot%") + L"\\explorer.exe"; }
    static std::wstring Call() { return Folder(L"%SystemRoot%") + L"\\System32\\mmc.exe"; }
    void System(const std::wstring& device) {
        FakeSessions::Session& s = playing->PlaySystemSounds(device);
        s.active = false;
        s.volume = 1;
    }
    Shot Make(const std::wstring& name) const {
        Shot shot;
        shot.name = L"paths-" + name;
        shot.large = {800, 560};
        shot.make = [w = *this](Surroundings& around) { return static_cast<const PathsAt&>(w).Make(around.services); };
        shot.run = [w = *this] { w.Tell(); };
        return shot;
    }
};

PathsWorld UsualPaths() {
    PathsWorld w;
    w.Play(w.Edge(), L"Microsoft Edge", 100, L"1");
    w.Play(w.Player(), L"Windows Media Player", 101, L"2");
    w.Play(w.Explorer(), Sample(L"Windows Explorer", L"资源管理器"), 102, L"1", false);
    w.Play(w.Call(), Sample(L"Meeting", L"会议"), 103, L"1", false);
    w.System(L"1");
    w.System(L"2");
    w.routes->kept[w.Player()] = L"2";
    w.Record(w.Call(), Sample(L"Meeting", L"会议"), 103, L"m");
    return w;
}

// A headset that is the default for everything, and an app that has its microphone open. `mix`: what it is mixed in then.
PathsWorld HeadsetPaths(audio::MixFormat mix) {
    PathsWorld w;
    w.outputs->Set(UsualDevices(), L"2");
    w.inputs->Set(w.inputs->devices, L"h");
    w.Play(w.Edge(), L"Microsoft Edge", 100, L"2");
    w.Play(w.Player(), L"Windows Media Player", 101, L"2", false);
    w.Play(w.Call(), Sample(L"Meeting", L"会议"), 103, L"2");
    w.System(L"2");
    w.Record(w.Call(), Sample(L"Meeting", L"会议"), 103, L"h");
    w.headsets->list = {{{{L"2", mix}}, {L"h"}}};
    return w;
}

std::vector<Shot> PathsShots() {
    using audio::DeviceForm;
    std::vector<Shot> shots;
    const PathsWorld usual = UsualPaths();
    shots.push_back(usual.Make(L"usual"));
    // The pointer on an app, and its list open.
    shots.push_back(usual.Make(L"list"));
    shots.back().pose = [](PanelStage& stage) {
        for (ui::MenuButton* b : FindViews<ui::MenuButton>(*stage.content))
            if (b->menu && b->menu().selected > 0) return stage.Click(*b);
    };
    PathsWorld one;
    one.Play(one.Edge(), L"Microsoft Edge", 100, L"1");
    shots.push_back(one.Make(L"one"));
    shots.push_back(PathsWorld().Make(L"nothing"));
    PathsWorld none;
    none.outputs->Set({}, L"");
    none.inputs->Set({}, L"");
    shots.push_back(none.Make(L"no-devices"));

    shots.push_back(HeadsetPaths({16000, 1}).Make(L"headset"));
    shots.push_back(HeadsetPaths({32000, 2}).Make(L"headset-le"));
    {
        // Windows 10 has one device for music and one for calls.
        PathsWorld two = HeadsetPaths({48000, 2});
        audio::OutputList list = UsualDevices();
        list.push_back({L"call", Sample(L"Headset", L"耳机"), L"WH-1000XM5 Hands-Free AG Audio", DeviceForm::Headset});
        two.outputs->Set(list, L"2", L"call");
        for (FakeSessions::Session& s : two.playing->world)
            if (s.pid == 103) s.device = L"call";
        two.headsets->list = {{{{L"2", {48000, 2}}, {L"call", {16000, 1}}}, {L"h"}}};
        shots.push_back(two.Make(L"headset-two"));
    }
    {
        PathsWorld w = HeadsetPaths({16000, 1});
        for (FakeSessions::Session& s : w.playing->world)
            if (s.pid >= 101) s.name = LongName();
        w.recording->world.front().name = LongName();
        w.outputs->Set({{L"1", Sample(L"Output device with a name too long for a whole line (S/PDIF)", L"名字很长的输出设备，写满一整行还不够 (S/PDIF)"),
                         L"Focusrite Scarlett 18i20 USB Audio Interface (3rd Generation)", DeviceForm::Speakers},
                        {L"2", Sample(L"Headphones", L"头戴式耳机"), L"Noise Cancelling Headphones 1000X Series, Limited Anniversary Edition", DeviceForm::Headphones}},
                       L"2");
        w.inputs->Set({{L"m", Sample(L"Analogue inputs 1 and 2", L"模拟输入 1 和 2"), L"Focusrite Scarlett 18i20 USB Audio Interface (3rd Generation)", DeviceForm::Microphone},
                       {L"h", Sample(L"Headset", L"头戴式耳机"), L"Noise Cancelling Headphones 1000X Series, Limited Anniversary Edition", DeviceForm::Headset}},
                      L"h");
        w.routes->kept[w.Player()] = L"away";
        w.routes->devices = {{L"away", Sample(L"Headphones", L"耳机"), L"AirPods Pro", DeviceForm::Headphones}};
        shots.push_back(w.Make(L"long"));
    }
    {
        PathsWorld w;
        audio::OutputList list = UsualDevices();
        list.push_back({L"5", Sample(L"Speakers", L"扬声器"), L"USB Audio", DeviceForm::Speakers});
        list.push_back({L"6", L"Line 5/6", L"Focusrite USB Audio", DeviceForm::Other});
        w.outputs->Set(list, L"1");
        const World many = ManyPrograms();
        DWORD pid = 200;
        for (const FakeSessions::Session& s : many.sessions->world) {
            if (s.system) continue;
            const DWORD n = pid++ - 200;
            const std::wstring device = n % 5 == 4 ? std::to_wstring(2 + n / 5) : n % 7 == 3 ? L"6" : L"1";
            w.Play(s.path, s.name, 200 + n, device, n % 3 != 1);
            if (n % 9 == 2) w.Play(s.path, s.name, 300 + n, L"3", true);  // it plays on two
        }
        w.System(L"1");
        w.Record(w.Call(), Sample(L"Meeting", L"会议"), 103, L"m");
        w.Record(w.Edge(), L"Microsoft Edge", 100, L"m");
        w.Record(w.Player(), L"Windows Media Player", 101, L"h");
        shots.push_back(w.Make(L"many"));
        shots.back().large = {620, 1100};
        // In the middle of it: the devices of the apps that can be seen are there as well.
        shots.push_back(w.Make(L"scrolled"));
        shots.back().pose = [](PanelStage& stage) {
            auto* list = FindView<ui::ScrollView>(*stage.content);
            stage.scene.PointerMove(list->WindowBounds().Center());
            for (int i = 0; i < 4; ++i) stage.scene.PointerWheel(list->WindowBounds().Center(), -1);
        };
    }
    return shots;
}

// The overlay after these panels have been opened on it, one after another.
bool DrawDesk(const std::vector<Shot>& shots, const std::wstring& path, const overlay::Screen& screen) {
    std::vector<std::unique_ptr<Surroundings>> around;
    Panels panels;
    for (const Shot& shot : shots) panels.Add(shot.make(*around.emplace_back(std::make_unique<Surroundings>())));
    Store state;
    ui::Scene scene;
    double time = 1;
    scene.clock = [&time] { return time; };
    scene.Resize(screen.InDips(), screen.Scale());
    const auto wait = [&](int steps) {
        for (int i = 0; i < steps; ++i) {
            for (const Shot& shot : shots) shot.run();
            time += 1 / 30.0;
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
            scene.RunTimers();
            if (scene.WantsFrame()) scene.Frame();
            scene.Layout();
            Sleep(3);
        }
    };
    overlay::Desk desk(scene, state, panels);
    desk.SetVeil(Veil(overlay::LookOf(overlay::Background::Dim).veil));
    desk.Show(screen);
    wait(5);
    for (const auto& panel : panels.All()) {
        desk.Open(*panel);
        wait(5);
    }
    wait(40);
    ui::Offscreen out(screen.InDips(), screen.Scale());
    if (!out.Ok()) return false;
    out.Backdrop(g_desktop);
    out.Draw(scene, {0, 0});
    return out.Save(path);
}

// wheel-panel-<case>-<size>@<dpi>.png: the panel on the overlay with its card open, on the lowest screen there is and on a
// usual one.
bool DrawWheelDesk(const WheelCase& c, const std::wstring& path, const overlay::Screen& screen) {
    Surroundings around;
    Panels panels;
    panels.Add(WheelPanelOf(c, around));
    Store state;
    ui::Scene scene;
    double time = 1;
    scene.clock = [&time] { return time; };
    scene.Resize(screen.InDips(), screen.Scale());
    const auto wait = [&] {
        for (int i = 0; i < 30; ++i) {
            time += 1 / 30.0;
            scene.RunTimers();
            if (scene.WantsFrame()) scene.Frame();
            scene.Layout();
        }
    };
    overlay::Desk desk(scene, state, panels);
    desk.SetVeil(Veil(overlay::LookOf(overlay::Background::Dim).veil));
    desk.Show(screen);
    desk.Open(*panels.Find(kWheelPanel));
    wait();
    const ui::Rect at = scene.Layers().back()->Bounds();
    c.pose(scene, {at.x + at.w / 2, at.y + 40 + (at.h - 54) / 2}, 106);
    wait();
    ui::Offscreen out(screen.InDips(), screen.Scale());
    if (!out.Ok()) return false;
    out.Backdrop(g_desktop);
    out.Draw(scene, {0, 0});
    return out.Save(path);
}

// Each panel in its usual state, first the three that are open at first.
std::vector<Shot> OnTheDesk() {
    std::vector<Shot> all, chosen;
    for (const auto& shots : {VolumeShots, OutputShots, MediaShots, MicShots, ReplayShots, PathsShots, TimersShots, SettingsShots, ScenesShots, RulesShots, RecorderShots})
        for (Shot& shot : shots()) all.push_back(std::move(shot));
    for (const wchar_t* name : {L"volume-usual", L"output-usual", L"media-usual", L"mic-usual", L"replay-saved", L"paths-usual", L"settings-dim",
                                L"timers-running", L"scenes-off", L"rules-usual", L"record-ready"})
        for (const Shot& shot : all)
            if (shot.name == name) chosen.push_back(shot);
    return chosen;
}

int Render(const std::wstring& folder, const std::wstring& only) {
    wchar_t full[MAX_PATH];
    if (!GetFullPathNameW(folder.c_str(), MAX_PATH, full, nullptr)) return 1;
    SHCreateDirectoryExW(nullptr, full, nullptr);
    int failed = 0, drawn = 0;
    for (const auto& shots : {VolumeShots, OutputShots, MicShots, MediaShots, TimersShots, ScenesShots, PathsShots, ReplayShots, RecorderShots, RulesShots, SettingsShots, WheelShots}) {
        for (const Shot& shot : shots()) {
            if (!only.empty() && shot.name.find(only) == std::wstring::npos) continue;
            for (const int dpi : {96, 144, 192}) {
                ++drawn;
                if (Draw(shot, full, dpi)) continue;
                ++failed;
                std::printf("failed: %ls at %d\n", shot.name.c_str(), dpi);
            }
        }
    }
    if (only.empty() || std::wstring(L"wheel-mic").find(only) != std::wstring::npos) {
        for (const int dpi : {96, 144, 192}) {
            ++drawn;
            if (DrawMicSectors(full, dpi)) continue;
            ++failed;
            std::printf("failed: wheel-mic at %d\n", dpi);
        }
    }
    if (only.empty() || std::wstring(L"wheel-record").find(only) != std::wstring::npos) {
        for (const int dpi : {96, 144, 192}) {
            ++drawn;
            if (DrawRecordSectors(full, dpi)) continue;
            ++failed;
            std::printf("failed: wheel-record at %d\n", dpi);
        }
    }
    for (const TimersCase& c : kTimersCases) {
        const std::wstring name = std::wstring(L"wheel-timers-") + c.name;
        if (!only.empty() && name.find(only) == std::wstring::npos) continue;
        for (const int dpi : {96, 144, 192}) {
            ++drawn;
            if (DrawSectors(c, full, dpi)) continue;
            ++failed;
            std::printf("failed: %ls at %d\n", name.c_str(), dpi);
        }
    }
    for (const ScenesCase& c : ScenesCases()) {
        const std::wstring name = std::wstring(L"wheel-scenes-") + c.name;
        if ((!only.empty() && name.find(only) == std::wstring::npos) || wcsncmp(c.name, L"edit", 4) == 0) continue;
        for (const int dpi : {96, 144, 192}) {
            ++drawn;
            if (DrawSceneSectors(c, full, dpi)) continue;
            ++failed;
            std::printf("failed: %ls at %d\n", name.c_str(), dpi);
        }
    }
    if (only.empty() || std::wstring(L"scenes-notice").find(only) != std::wstring::npos)
        for (const int dpi : {96, 144, 192}) {
            ++drawn;
            if (DrawSceneNotices(full, dpi)) continue;
            ++failed;
            std::printf("failed: scenes-notice at %d\n", dpi);
        }
    for (const int dpi : {96, 144, 192}) {
        const std::pair<const wchar_t*, std::function<bool()>> pictures[] = {{L"wheel-ab", [&] { return DrawAbSectors(full, dpi, false); }},
                                                                             {L"wheel-ab-off", [&] { return DrawAbSectors(full, dpi, true); }},
                                                                             {L"ab-notice", [&] { return DrawAbNotices(full, dpi); }}};
        for (const auto& [name, draw] : pictures) {
            if (!only.empty() && std::wstring(name).find(only) == std::wstring::npos) continue;
            ++drawn;
            if (draw()) continue;
            ++failed;
            std::printf("failed: %ls at %d\n", name, dpi);
        }
    }
    if (only.empty() || std::wstring(L"volume-notice").find(only) != std::wstring::npos)
        for (const int dpi : {96, 144, 192}) {
            ++drawn;
            if (DrawLevels(full, dpi)) continue;
            ++failed;
            std::printf("failed: volume-notice at %d\n", dpi);
        }
    for (const WheelCase& c : WheelCases()) {
        const std::wstring name = std::wstring(L"wheel-panel-") + c.name;
        if (!c.desk || (!only.empty() && name.find(only) == std::wstring::npos)) continue;
        for (const overlay::Screen& screen : {overlay::Screen{1440, 810, 144}, {1920, 1080, 144}}) {
            ++drawn;
            if (DrawWheelDesk(c, full + Fmt(L"\\%ls-%dx%d@%d.png", name.c_str(), screen.width, screen.height, screen.dpi), screen)) continue;
            ++failed;
            std::printf("failed: %ls on %dx%d\n", name.c_str(), screen.width, screen.height);
        }
    }
    for (const size_t count : {3, 5, 7, 9, 11}) {
        const std::wstring name = Fmt(L"desk-%d", static_cast<int>(count));
        if (!only.empty() && name.find(only) == std::wstring::npos) continue;
        std::vector<Shot> shots = OnTheDesk();
        shots.resize(std::min(shots.size(), count));
        for (const overlay::Screen& s : {overlay::Screen{1920, 1080, 192}, {1280, 720, 96}, {1366, 768, 96}, {1920, 1080, 96}}) {
            ++drawn;
            if (DrawDesk(shots, full + Fmt(L"\\%ls-%dx%d@%d.png", name.c_str(), s.width, s.height, s.dpi), s)) continue;
            ++failed;
            std::printf("failed: %ls on %dx%d\n", name.c_str(), s.width, s.height);
        }
    }
    std::printf("%d pictures, %d failed\n", drawn, failed);
    return failed ? 1 : 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ui_thread::Init();
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    std::vector<std::wstring> args(argv + 1, argv + argc), plain;
    SetLanguage(LanguageArgument(args));
    for (size_t i = 0; i < args.size(); ++i) {
        const std::wstring value = i + 1 < args.size() ? args[i + 1] : L"";
        if (args[i] == L"--lang" || args[i] == L"--cover" || args[i] == L"--look" || args[i] == L"--desktop" || args[i] == L"--accent") {
            if (args[i] == L"--cover") g_cover = value;
            if (args[i] == L"--look") ui::theme::SetLook(ui::theme::LookNamed(value));
            if (args[i] == L"--desktop") g_desktop = value == L"white" ? ui::White(1) : ui::Black(1);
            if (args[i] == L"--accent") ui::theme::SetAccent(ui::Rgb(std::wcstoul(value.c_str(), nullptr, 16)));
            ++i;
        } else {
            plain.push_back(args[i]);
        }
    }
    int result = 2;
    if (!plain.empty()) result = Render(plain[0], plain.size() > 1 ? plain[1] : L"");
    else std::printf("panels <folder> [name] [--lang en|zh-CN] [--look layers|glass|tinted] [--desktop white|black] [--accent RRGGBB] [--cover <image file>]\n");
    ui_thread::Shutdown();
    CoUninitialize();
    return result;
}
