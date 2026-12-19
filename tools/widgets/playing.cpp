// Now playing and the output device: as pictures, with a player and a device that are made up, and what they cost in windows.
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/json.h"
#include "core/language.h"
#include "core/log.h"
#include "fake_players.h"
#include "fake_sessions.h"
#include "fake_volume.h"
#include "posted.h"
#include "screens.h"
#include "ui/canvas.h"
#include "ui/offscreen.h"
#include "ui/window.h"
#include "widgets/frame.h"
#include "widgets/media_widget.h"
#include "widgets/output_widget.h"

using namespace soundhud;
using namespace soundhud::widgets;
using namespace std::chrono_literals;
using ui::Rect;

namespace {

constexpr wchar_t kPlayer[] = L"Player.exe";

media::Clock::time_point Noon() { return media::Clock::time_point(std::chrono::hours(500000)); }

// A picture that could be a cover, as a bitmap file: hills under a low sun.
std::shared_ptr<const media::Cover> MakeCover() {
    constexpr int kSide = 300;
    auto f = std::make_shared<media::Cover>(54 + kSide * kSide * 4);
    const auto put = [&](size_t at, uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) (*f)[at + i] = static_cast<uint8_t>(v >> (8 * i));
    };
    (*f)[0] = 'B', (*f)[1] = 'M';
    put(2, static_cast<uint32_t>(f->size()), 4), put(10, 54, 4), put(14, 40, 4);
    put(18, kSide, 4), put(22, kSide, 4), put(26, 1, 2), put(28, 32, 2), put(34, kSide * kSide * 4, 4);
    for (int y = 0; y < kSide; ++y) {
        for (int x = 0; x < kSide; ++x) {
            const float u = static_cast<float>(x) / kSide, v = static_cast<float>(y) / kSide;  // from the bottom
            const float hill = 0.28f + 0.07f * std::sin(u * 7), slope = 0.16f + 0.05f * std::sin(u * 11 + 1);
            const float sun = std::hypot(u - 0.66f, v - 0.5f);
            uint32_t c = (static_cast<uint32_t>(250 - 110 * v) << 16) | (static_cast<uint32_t>(150 - 70 * v) << 8) | static_cast<uint32_t>(90 + 80 * v);
            if (sun < 0.13f) c = 0xFFE9B0;
            if (v < hill) c = 0x4A3B62;
            if (v < slope) c = 0x2A2340;
            put(54 + (static_cast<size_t>(y) * kSide + x) * 4, c, 4);
        }
    }
    return f;
}

media::Player Piece() {
    media::Player p;
    p.ref = {kPlayer, 0};
    p.name = L"Player";
    p.title = Sample(L"Sunset by the Sea", L"海边的日落");
    p.artist = Sample(L"Morning Radio", L"晨间电台");
    p.cover = MakeCover();
    p.playback = media::Playback::Playing;
    p.duration = 247s;
    p.position = 103s;
    p.asOf = Noon();
    return p;
}

struct Surrounding {
    Store settings, state;
    FakeNotices notices;
    FakeShell shell;
    Services services{settings, state, notices, shell};
};

std::shared_ptr<FakePlayers> PlayersWith(const std::optional<media::Player>& piece) {
    auto players = std::make_shared<FakePlayers>();
    wchar_t windows[MAX_PATH] = L"";
    GetWindowsDirectoryW(windows, MAX_PATH);
    players->programs[kPlayer] = std::wstring(windows) + L"\\explorer.exe";
    players->Set({.players = piece ? std::vector{*piece} : std::vector<media::Player>{}, .system = piece ? 0 : -1});
    return players;
}

// Widgets on black, on white, on a page full of text and on the backdrop, each where it says.
struct Placed {
    Rect at;
    std::function<std::unique_ptr<Widget>(bool background)> start;
    bool background = false;
    bool overlay = false;
};

bool DrawOnEverything(const std::vector<Placed>& all, ui::Size column, const std::wstring& path) {
    bool good = true;
    for (const float scale : {1.0f, 1.5f, 2.0f}) {
        const ui::Size sheet{4 * column.w, column.h};
        ui::Offscreen out(sheet, scale);
        if (!out.Ok()) return false;
        out.Backdrop();
        ui::Canvas& canvas = out.GetCanvas();
        canvas.Fill({0, 0, column.w, column.h}, 0, ui::Rgb(0x05070A));
        canvas.Fill({column.w, 0, column.w, column.h}, 0, ui::White(1));
        for (float y = 0; y < column.h; y += 9)
            for (float x = 2 * column.w; x < 3 * column.w; x += 7)
                canvas.Fill({x, y, 5 - std::fmod(x * 0.37f + y, 4.0f), 6}, 0, ui::Rgb(std::fmod(y, 180.0f) < 90 ? 0x202020 : 0xE8E8E8));
        for (int i = 0; i < 4; ++i) {
            for (const Placed& p : all) {
                const auto widget = p.start(p.background);
                double time = 100;
                ui::Scene scene;
                scene.clock = [&time] { return time; };
                scene.Resize(sheet, scale);
                ui::Layer& layer = scene.AddLayer();
                auto& body = layer.SetRoot<WidgetBody>();
                body.SetBackground(p.background);
                body.SetContent(widget->CreateView(!p.overlay));
                layer.SetBounds(p.at.Offset({i * column.w, 0}));
                scene.Layout();
                // For covers and icons, which are read on other threads.
                for (const ULONGLONG end = GetTickCount64() + (i == 0 ? 150 : 60); GetTickCount64() < end;) {
                    LookUntil([end] { return GetTickCount64() >= end; });
                }
                time += 1;
                if (scene.WantsFrame()) scene.Frame();
                scene.Layout();
                out.Draw(scene, {0, 0});
                widget->DestroyView();
            }
        }
        good &= out.Save(path + Fmt(L"-%d.png", static_cast<int>(scale * 96)));
    }
    return good;
}

json::Value Own(const char* settings) { return json::Parse(settings).value_or(json::Value::Object()); }

bool DrawMedia(const std::wstring& folder) {
    Surrounding around;
    std::vector<std::unique_ptr<WidgetType>> types;
    std::vector<Placed> all;
    const auto add = [&](Rect at, const std::optional<media::Player>& piece, bool background = false, const char* settings = "{}", bool overlay = false) {
        types.push_back(MakeMedia(std::make_shared<PlayerControl>(around.services, PlayersWith(piece)), Noon));
        all.push_back({at, [type = types.back().get(), own = Own(settings)](bool on) { return type->Start(type->Complete(own), on); }, background, overlay});
    };
    const media::Player usual = Piece();
    media::Player english = usual, chinese = usual, radio = usual, paused = usual, nameless = usual;
    english.title = L"The Unabridged and Slightly Too Long Story of a Very Small Lighthouse (Live at the Harbour, Remastered)";
    english.artist = L"The Philharmonic Orchestra of a Town by the Sea with Several Guests";
    english.cover = nullptr;
    chinese.title = L"一首名字长得不得了的歌：关于一座很小的灯塔和它漫长的故事（港口现场版，重新录制）";
    chinese.artist = L"海边小城爱乐乐团与许多位特邀嘉宾";
    radio.title = Sample(L"Evening Programme", L"晚间节目");
    radio.duration = 0s;
    radio.cover = nullptr;
    paused.playback = media::Playback::Paused;
    nameless.artist.clear();
    add({20, 20, 300, 72}, usual);
    add({20, 112, 300, 72}, english);
    add({20, 204, 300, 72}, chinese);
    add({20, 296, 300, 72}, radio, true);
    add({20, 388, 300, 72}, paused);
    add({20, 480, 300, 72}, {}, false, "{}", true);
    add({20, 572, 300, 72}, usual, true, R"({"colour": "amber", "gradient": "violet"})");
    add({340, 20, 130, 48}, usual);
    add({340, 88, 100, 40}, usual);
    add({340, 148, 64, 24}, usual);
    add({340, 192, 120, 80}, usual);
    add({340, 292, 130, 170}, chinese);
    add({340, 482, 120, 150}, nameless, true);
    add({20, 664, 160, 212}, usual);
    add({200, 664, 200, 200}, english, false, R"({"colour": "green"})");
    add({20, 896, 440, 110}, usual);
    return DrawOnEverything(all, {490, 1026}, folder + L"\\media");
}

bool DrawOutput(const std::wstring& folder) {
    using audio::DeviceForm;
    std::vector<std::unique_ptr<WidgetType>> types;
    std::vector<Placed> all;
    const auto add = [&](Rect at, const char* settings, const wchar_t* name, DeviceForm form = DeviceForm::Headphones, bool muted = false, bool background = false) {
        const OutputNow now{name, name, form, *name ? 62 : -1, muted};
        types.push_back(MakeOutput([now](const std::function<void(const OutputNow&)>& changed) { return changed(now), std::shared_ptr<void>(); }));
        all.push_back({at, [type = types.back().get(), own = Own(settings)](bool on) { return type->Start(type->Complete(own), on); }, background, false});
    };
    const char* const bar = R"({"always": true})";
    const char* const ring = R"({"always": true, "style": "ring"})";
    const wchar_t* const usual = L"WH-1000XM5";
    const wchar_t* const other = L"Realtek(R) Audio";
    add({20, 20, 240, 56}, "{}", usual);
    add({20, 92, 240, 56}, bar, usual);
    add({20, 164, 240, 56}, ring, other, DeviceForm::Speakers);
    add({20, 236, 240, 56}, bar, usual, DeviceForm::Headphones, true);
    add({20, 308, 240, 56}, ring, other, DeviceForm::Speakers, true, true);
    add({20, 380, 240, 56}, bar, L"");
    add({20, 452, 240, 56}, R"({"always": true, "colour": "violet", "gradient": "amber"})", Sample(L"The Amplifier in the Living Room (Digital Output)", L"客厅里的大功放（数字音频输出接口）"), DeviceForm::Other, false, true);
    add({20, 524, 340, 96}, R"({"always": true, "style": "ring", "colour": "green", "gradient": "amber"})", L"UHD Monitor", DeviceForm::Display);
    add({290, 20, 48, 48}, ring, usual);
    add({290, 92, 48, 56}, bar, usual);
    add({290, 164, 32, 32}, ring, other, DeviceForm::Speakers, true);
    add({290, 216, 32, 24}, bar, other, DeviceForm::Speakers);
    add({280, 260, 90, 110}, bar, usual);
    add({280, 390, 90, 110}, ring, usual, DeviceForm::Headphones, false, true);
    return DrawOnEverything(all, {380, 640}, folder + L"\\output");
}

// ---------------------------------------------------------------- what they cost

// The time of a processor that all threads have used, from the cycles: what Windows counts itself is in steps of 16 ms.
double UsedMs() {
    const auto cycles = [] {
        ULONG64 c = 0;
        QueryProcessCycleTime(GetCurrentProcess(), &c);
        return static_cast<double>(c);
    };
    static const double perMs = [&] {
        const double from = cycles();
        const auto start = std::chrono::steady_clock::now();
        while (std::chrono::steady_clock::now() - start < 100ms) {}
        return (cycles() - from) / 100;
    }();
    return cycles() / perMs;
}

void Pump(double seconds, const std::function<void()>& now_and_then = {}) {
    const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(seconds * 1000);
    ULONGLONG next = GetTickCount64();
    for (ULONGLONG now; (now = GetTickCount64()) < end;) {
        if (now_and_then && now >= next) {
            now_and_then();
            next = now + 100;
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, static_cast<DWORD>((now_and_then ? std::min(end, next) : end) - now), QS_ALLINPUT);
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
    }
}

// A widget in a window of its own, as SoundHUD has it.
struct Shown {
    std::unique_ptr<Widget> widget;
    std::unique_ptr<ui::Window> window = std::make_unique<ui::Window>();
    Shown(WidgetType& type, const char* settings, int top) {
        constexpr float kScale = 1.5f;
        const ui::Size size = type.Info().size;
        widget = type.Start(type.Complete(Own(settings)), false);
        LookUntil([&] { return !widget->WantsToFade(); });
        window->Create({.mouseThrough = true});
        window->SetBounds({100, top, 100 + std::lround(size.w * kScale), top + std::lround(size.h * kScale)}, kScale);
        ui::Layer& layer = window->GetScene().AddLayer();
        layer.SetRoot<WidgetBody>().SetContent(widget->CreateView(true));
        layer.SetBounds({0, 0, size.w, size.h});
        window->Show();
    }
    ~Shown() {
        widget->DestroyView();
        window.reset();
    }
};

}  // namespace

bool DrawPlaying(const std::wstring& folder) {
    const bool media = DrawMedia(folder);
    return DrawOutput(folder) && media;
}

bool MeasurePlaying(const std::wstring& file) {
    FILE* out = nullptr;
    if (_wfopen_s(&out, file.c_str(), L"w") || !out) return false;
    UsedMs();
    const auto during = [&](const char* what, const std::function<void()>& meanwhile = {}) {
        Pump(2, meanwhile);
        const double before = UsedMs();
        Pump(10, meanwhile);
        const double used = UsedMs() - before;
        DWORD handles = 0;
        GetProcessHandleCount(GetCurrentProcess(), &handles);
        std::fprintf(out, "%-44s %6.1f ms of CPU in 10 s = %.2f %% of a core, %lu handles\n", what, used, used / 100, handles);
    };
    during("nothing");

    Surrounding around;
    media::Player piece = Piece();
    piece.asOf = media::Clock::now();
    const auto players = PlayersWith(piece);
    const auto control = std::make_shared<PlayerControl>(around.services, players);
    const auto media = MakeMedia(control);
    const auto tell = [&](media::Playback playback) {
        piece.position = media::PositionAt(piece, media::Clock::now());
        piece.asOf = media::Clock::now();
        piece.playback = playback;
        players->Set({.players = {piece}, .system = 0});
    };
    {
        const Shown shown(*media, "{}", 100);
        tell(media::Playback::Playing);
        during("now playing, a piece of 4 min");
        tell(media::Playback::Paused);
        during("now playing, paused");
    }
    during("now playing, hidden");

    // Through all there is of SoundHUD's own between Windows and the widget.
    const auto volume = Microsoft::WRL::Make<FakeVolume>();
    const auto output = MakeOutput(DefaultOutput([volume] { return audio::VolumeEndpoint{volume, L"WH-1000XM5", audio::DeviceForm::Headphones, {}, L"id"}; }));
    {
        const Shown shown(*output, "{}", 300);
        during("output device, nothing changes");
        during("output device, the volume 10 times a second", [&] { volume->Change(volume->level > 0.9f ? 0.1f : volume->level + 0.01f, GUID{1}); });
        Pump(3);
        during("output device, left alone again");
    }
    during("output device, hidden");
    std::fclose(out);
    return true;
}
