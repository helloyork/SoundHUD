// The backgrounds of the widgets, as pictures, and what they cost. The sound, the piece and everything else is made up.
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "audio/recorders.h"
#include "band.h"
#include "core/log.h"
#include "fake_keyboard.h"
#include "microphone_at.h"
#include "piece.h"
#include "posted.h"
#include "screens.h"
#include "timers_at.h"
#include "ui/backdrop.h"
#include "ui/canvas.h"
#include "ui/offscreen.h"
#include "widgets/countdown.h"
#include "widgets/frame.h"
#include "widgets/media_widget.h"
#include "widgets/microphone.h"
#include "widgets/output_widget.h"

using namespace soundhud;
using namespace soundhud::widgets;
using ui::Rect;
using ui::Rgb;

namespace {

constexpr float kScales[] = {1, 1.5f, 2}, kAround = 20;

enum class Behind { Black, White, Page, Picture };
constexpr std::pair<Behind, const wchar_t*> kBehinds[] = {{Behind::Black, L"black"}, {Behind::White, L"white"}, {Behind::Page, L"page"}, {Behind::Picture, L"picture"}};

void Lay(ui::Offscreen& sheet, Behind behind, ui::Size size) {
    ui::Canvas& canvas = sheet.GetCanvas();
    const Rect all{0, 0, size.w, size.h};
    if (behind == Behind::Picture) return sheet.Backdrop();
    canvas.Fill(all, 0, behind == Behind::Black ? Rgb(0x05070A) : ui::White(1));
    if (behind != Behind::Page) return;
    for (float y = 0; y < size.h; y += 9)
        for (float x = 0; x < size.w; x += 7) canvas.Fill({x, y, 5 - std::fmod(x * 0.37f + y, 4.0f), 6}, 0, Rgb(std::fmod(y, 180.0f) < 90 ? 0x202020 : 0x808080));
}

enum class State {
    Usual,
    Silenced,  // the output device and the microphone are muted, and what is playing has no cover and is paused
    Talking,   // the key is held, and two programs record
};

// Every type, each with something to show.
struct Everything {
    Surrounding around;
    Store kept;
    Services services{.settings = around.settings, .state = kept, .notices = around.notices, .shell = around.shell};
    TimersAt timers{services, kept};
    Surrounding other;
    FakeKeyboard keyboard;
    Services its{.settings = other.settings, .state = other.state, .notices = other.notices, .shell = other.shell, .keys = keyboard.keys};
    MicrophoneAt microphone{its, other.state};
    std::shared_ptr<FakeSessions> recording = std::make_shared<FakeSessions>();
    Band band;

    Everything(ui::Size size, float scale, State state = State::Usual) : band(Song, size, scale) {
        const bool silenced = state == State::Silenced;
        timers.Start(silenced ? TimerKind::Mute : TimerKind::Sleep, 30);
        timers.Pass(16 * 60);
        microphone.Start(state == State::Talking ? VK_RCONTROL : 0);
        if (state == State::Talking) {
            wchar_t windows[MAX_PATH] = L"";
            GetWindowsDirectoryW(windows, MAX_PATH);
            for (const wchar_t* program : {L"\\explorer.exe", L"\\System32\\mspaint.exe"}) recording->Play(windows + std::wstring(program), 10, L"headset");
        }
        band.types.push_back(MakeCountdown(timers.timers));
        band.types.push_back(MakeMicrophone(microphone.microphone, std::make_shared<audio::Recorders>(recording)));
        media::Player piece = Piece();
        if (silenced) piece.cover = nullptr, piece.playback = media::Playback::Paused;
        Play(piece);
        if (silenced) microphone.microphone->SetMuted(true);
        const OutputNow now{L"WH-1000XM5", L"WH-1000XM5", audio::DeviceForm::Headphones, 62, silenced};
        band.types.push_back(MakeOutput([now](const std::function<void(const OutputNow&)>& changed) { return changed(now), std::shared_ptr<void>(); }));
    }
    ~Everything() {
        for (const auto& widget : band.widgets) widget->DestroyView();
    }
    // From now on, for those widgets that are put on the sheet after this.
    void Play(const media::Player& piece) {
        std::erase_if(band.types, [](const auto& type) { return type->Info().id == L"media"; });
        band.types.push_back(MakeMedia(std::make_shared<PlayerControl>(around.services, PlayersWith(piece)), Noon));
    }

    void DrawOn(ui::Offscreen& sheet, double seconds = 2.5, int wait = 400) {
        band.Begin(sheet, seconds);
        // For covers and their colours, which are read on other threads.
        for (const ULONGLONG end = GetTickCount64() + wait; GetTickCount64() < end;) LookUntil([end] { return GetTickCount64() >= end; });
        band.Play(wait ? 1 : 0);
        sheet.Draw(band.scene, {0, 0});
    }
};

struct Row {
    const wchar_t* type;
    const char* settings;
    ui::Size size;
};

bool DrawEvery(const std::wstring& folder) {
    const Row rows[] = {
        {L"waveform", R"({})", {280, 72}},
        {L"spectrum", R"({ "style": "segments", "colour": "green", "gradient": "amber" })", {280, 72}},
        {L"spectrum", R"({ "style": "peaks" })", {280, 72}},
        {L"scope", R"({ "colour": "violet" })", {280, 60}},
        {L"meter", R"({})", {280, 60}},
        {L"countdown", R"({})", {216, 68}},
        {L"microphone", R"({ "show": "always" })", {136, 48}},
        {L"media", R"({})", {280, 72}},
        {L"output", R"({ "always": true })", {230, 60}},
        {L"output", R"({ "always": true, "style": "ring", "colour": "white" })", {230, 60}},
    };
    ui::Size size{kAround + std::size(kBackings) * (280 + kAround), kAround};
    for (const Row& row : rows) size.h += row.size.h + kAround;
    bool good = true;
    for (const float scale : kScales) {
        for (const auto& [behind, name] : kBehinds) {
            ui::Offscreen sheet(size, scale);
            if (!sheet.Ok()) return false;
            Lay(sheet, behind, size);
            Everything all(size, scale);
            float y = kAround;
            for (const Row& row : rows) {
                float x = kAround;
                for (const Backing backing : kBackings) {
                    if (backing != Backing::Cover || std::wstring(row.type) == L"media") all.band.Put(row.type, row.settings, {x, y, row.size.w, row.size.h}, backing, 14);
                    x += 280 + kAround;
                }
                y += row.size.h + kAround;
            }
            all.DrawOn(sheet);
            good &= sheet.Save(folder + Fmt(L"\\backgrounds-%s-%d.png", name, static_cast<int>(scale * 96)));
        }
    }
    return good;
}

// What the usual state does not show: every style of the spectrum, and what is muted, paused and spoken into.
bool DrawStates(const std::wstring& folder) {
    struct One {
        const wchar_t* type;
        const char* settings;
        ui::Size size;
        State state = State::Usual;
    };
    const One all[] = {
        {L"spectrum", R"({ "style": "bars", "gradient": "violet" })", {200, 80}},
        {L"spectrum", R"({ "style": "peaks", "colour": "violet" })", {200, 80}},
        {L"spectrum", R"({ "style": "segments", "colour": "white" })", {200, 80}},
        {L"spectrum", R"({ "style": "dots", "colour": "amber" })", {200, 80}},
        {L"spectrum", R"({ "style": "reflection" })", {200, 80}},
        {L"spectrum", R"({ "style": "line", "colour": "green" })", {200, 80}},
        {L"spectrum", R"({ "style": "ring", "gradient": "amber" })", {200, 80}},
        {L"spectrum", R"({ "style": "halo", "colour": "violet", "gradient": "amber" })", {200, 80}},
        {L"countdown", R"({})", {200, 60}, State::Silenced},
        {L"microphone", R"({ "show": "always" })", {200, 60}, State::Silenced},
        {L"microphone", R"({ "show": "always" })", {200, 60}, State::Talking},
        {L"media", R"({})", {200, 60}, State::Silenced},
        {L"output", R"({ "always": true })", {200, 60}, State::Silenced},
        {L"output", R"({ "always": true, "style": "ring" })", {200, 60}, State::Silenced},
        {L"output", R"({ "always": true, "style": "ring", "colour": "green", "gradient": "amber" })", {200, 60}},
    };
    ui::Size size{kAround + std::size(kBackings) * (200 + kAround), kAround};
    for (const One& one : all) size.h += one.size.h + kAround;
    bool good = true;
    for (const float scale : kScales) {
        ui::Offscreen sheet(size, scale);
        if (!sheet.Ok()) return false;
        Lay(sheet, Behind::Picture, size);
        for (const State state : {State::Usual, State::Silenced, State::Talking}) {
            Everything its(size, scale, state);
            float y = kAround;
            for (const One& one : all) {
                for (size_t k = 0; one.state == state && k < std::size(kBackings); ++k)
                    if (kBackings[k] != Backing::Cover || std::wstring(one.type) == L"media")
                        its.band.Put(one.type, one.settings, {kAround + k * (one.size.w + kAround), y, one.size.w, one.size.h}, kBackings[k], 14);
                y += one.size.h + kAround;
            }
            if (state == State::Talking) {
                its.microphone.Until(MicrophoneAt::State::Waiting);
                its.keyboard.Press(VK_RCONTROL);
                its.recording->Pump();
                its.recording->Tell();
            }
            its.DrawOn(sheet);
        }
        good &= sheet.Save(folder + Fmt(L"\\background-states-%d.png", static_cast<int>(scale * 96)));
    }
    return good;
}

// Every colour there is to choose, alone and with another, and accents from all round.
bool DrawColours(const std::wstring& folder) {
    struct Colours {
        const char* ink;
        const char* into;
        uint32_t accent = 0x0078D4;
    };
    const Colours all[] = {{"accent", "none"}, {"white", "none"}, {"amber", "none"}, {"green", "none"}, {"violet", "none"}, {"accent", "violet"}, {"violet", "amber"},
                           {"green", "amber"}, {"white", "accent"}, {"accent", "none", 0xE3242B}, {"accent", "none", 0xF7E600}, {"accent", "none", 0xE8E6F0},
                           {"accent", "none", 0xD6409F}, {"accent", "none", 0x0E7C66}, {"accent", "none", 0x1B1D22}, {"accent", "none", 0x6B4A2B},
                           {"blue", "none"}, {"blue", "violet"}, {"accent", "blue"}, {"#000000", "none"}, {"#0000FF", "none"}, {"#FF0000", "none"},
                           {"#000000", "#FFFFFF"}, {"#3A0CA3", "#F72585"}};
    constexpr Backing kThese[] = {Backing::Dark, Backing::Light, Backing::Tint, Backing::Gradient};
    constexpr ui::Size kOne{240, 64};
    const ui::Size size{kAround + 2 * (std::size(kThese) * (kOne.w + kAround) + kAround), kAround + std::size(all) / 2 * (kOne.h + kAround)};
    bool good = true;
    for (const float scale : kScales) {
        ui::Offscreen sheet(size, scale);
        if (!sheet.Ok()) return false;
        Lay(sheet, Behind::Picture, size);
        for (size_t i = 0; i < std::size(all); ++i) {
            // The accent is one for the whole program, so each has a scene of its own.
            ui::theme::SetAccent(Rgb(all[i].accent));
            Everything its(size, scale);
            const float half = i / (std::size(all) / 2) * (size.w / 2), y = kAround + i % (std::size(all) / 2) * (kOne.h + kAround);
            for (size_t k = 0; k < std::size(kThese); ++k) {
                const std::string settings = std::string(R"({ "style": ")") + (k % 2 ? "bars" : "filled") + R"(", "colour": ")" + all[i].ink + R"(", "gradient": ")" + all[i].into + "\" }";
                its.band.Put(k % 2 ? L"spectrum" : L"waveform", settings, {half + kAround + k * (kOne.w + kAround), y, kOne.w, kOne.h}, kThese[k], 14);
            }
            its.DrawOn(sheet, 0.8, 0);
        }
        ui::theme::SetAccent(Rgb(0x0078D4));
        good &= sheet.Save(folder + Fmt(L"\\colours-%d.png", static_cast<int>(scale * 96)));
    }
    return good;
}

uint32_t Shaded(uint32_t a, uint32_t b, float t) {
    uint32_t c = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        const float x = static_cast<float>(a >> shift & 255), y = static_cast<float>(b >> shift & 255);
        c |= static_cast<uint32_t>(std::clamp(x + (y - x) * t, 0.0f, 255.0f)) << shift;
    }
    return c;
}

// As different as covers are.
std::vector<std::shared_ptr<const media::Cover>> MadeUpCovers() {
    const auto stripes = [](uint32_t a, uint32_t b, uint32_t c) {
        return CoverOf([=](float u, float v) { return u + v < 0.7f ? a : u + v < 1.35f ? b : c; });
    };
    return {
        MakeCover(),
        // The sea; roses; black with a little red; grey as a photograph; white with a line; pastel; yellow; neon; forest.
        CoverOf([](float u, float v) { return v > 0.55f ? Shaded(0xBFE3F2, 0x5BA7D6, (v - 0.55f) * 2.2f) : Shaded(0x0C4A6E, 0x1E88A8, v * 1.8f + 0.1f * std::sin(u * 40)); }),
        CoverOf([](float u, float v) { return Shaded(0x7A0F2B, 0xF2A7B5, 0.5f + 0.5f * std::sin(u * 9) * std::cos(v * 8)); }),
        CoverOf([](float u, float v) { return std::hypot(u - 0.5f, v - 0.5f) < 0.16f ? 0xD61F26u : 0x0B0B0Du; }),
        CoverOf([](float u, float v) { return Shaded(0x202020, 0xD8D8D8, 0.5f + 0.5f * std::sin(u * 5 + v * 7)); }),
        CoverOf([](float u, float v) { return std::fabs(v - 0.3f) < 0.02f && u > 0.2f && u < 0.8f ? 0x202020u : 0xF7F6F2u; }),
        stripes(0xF9C6D7, 0xC9D8F6, 0xD8F3DC),
        stripes(0xFFD500, 0xFFD500, 0x1A1A1A),
        stripes(0xFF2E93, 0x18E0E6, 0x1B0B3B),
        CoverOf([](float u, float v) { return Shaded(0x10291A, 0x7FA650, v * (0.7f + 0.3f * std::sin(u * 23))); }),
    };
}

bool DrawCovers(const std::wstring& folder, const std::wstring& files) {
    std::vector<std::shared_ptr<const media::Cover>> covers = MadeUpCovers();
    if (!files.empty()) {
        std::error_code error;
        for (const auto& file : std::filesystem::directory_iterator(files, error)) {
            std::ifstream in(file.path(), std::ios::binary);
            covers.push_back(std::make_shared<media::Cover>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()));
        }
    }
    constexpr int kColumns = 4;
    constexpr ui::Size kOne{300, 84};
    const ui::Size size{kAround + kColumns * (kOne.w + kAround), kAround + (covers.size() + kColumns - 1) / kColumns * (kOne.h + kAround)};
    bool good = true;
    for (const float scale : kScales) {
        ui::Offscreen sheet(size, scale);
        if (!sheet.Ok()) return false;
        Lay(sheet, Behind::Picture, size);
        Everything all(size, scale);
        for (size_t i = 0; i < covers.size(); ++i) {
            media::Player piece = Piece();
            piece.cover = covers[i];
            all.Play(piece);
            all.band.Put(L"media", R"({ "colour": "white" })", {kAround + i % kColumns * (kOne.w + kAround), kAround + i / kColumns * (kOne.h + kAround), kOne.w, kOne.h}, Backing::Cover, 14);
        }
        all.DrawOn(sheet, 0.5);
        good &= sheet.Save(folder + Fmt(L"\\covers-%d.png", static_cast<int>(scale * 96)));
    }
    return good;
}

// The colours alone, at every tenth of the second in which one goes over into the next, and that into none.
bool DrawFrames(const std::wstring& folder) {
    constexpr float kScale = 1.5f;
    constexpr ui::Size kOne{120, 60};
    constexpr int kFrames = 10;
    const ui::Size size{kAround + kFrames * (kOne.w + 6) + kAround, 3 * (kOne.h + kAround) + kAround};
    ui::Offscreen sheet(size, kScale);
    if (!sheet.Ok()) return false;
    Lay(sheet, Behind::Black, size);
    double time = 100;
    ui::Scene scene;
    scene.clock = [&time] { return time; };
    scene.Resize(kOne, kScale);
    ui::Layer& layer = scene.AddLayer();
    layer.SetBounds({0, 0, kOne.w, kOne.h});
    auto& body = layer.SetRoot<WidgetBody>();
    const auto covers = MadeUpCovers();
    std::optional<ui::Tones> now;
    const auto change = [&](const std::shared_ptr<const media::Cover>& cover) {
        body.SetCover(cover);
        HandlePosted();
        LookUntil([&] { return ui::cover_tones::Get(cover, &now, [](const auto&) {}); });
    };
    body.SetBackground(Backing::Cover, 14);
    change(covers[0]);
    float y = kAround;
    for (const auto& next : {covers[1], covers[8], std::shared_ptr<const media::Cover>()}) {
        time += 2;
        scene.Layout();
        sheet.Draw(scene, {-10000, -10000});
        if (scene.WantsFrame()) scene.Frame();
        if (next) change(next);
        else body.SetCover(nullptr);
        for (int i = 0; i < kFrames; ++i) {
            if (scene.WantsFrame()) scene.Frame();
            scene.Layout();
            sheet.Draw(scene, {kAround + i * (kOne.w + 6), y});
            time += 0.6 / (kFrames - 1);
        }
        y += kOne.h + kAround;
    }
    return sheet.Save(folder + L"\\background-frames.png");
}

}  // namespace

bool DrawAcross(const std::wstring& folder) {
    constexpr const char* kBlue = R"("colour": "blue", "gradient": "violet", "direction": "horizontal")";
    constexpr const char* kGreen = R"("colour": "green", "gradient": "amber", "direction": "horizontal")";
    constexpr const char* kOwn = R"("colour": "#FF3D7F", "gradient": "#22D3EE", "direction": "horizontal")";
    struct One {
        const wchar_t* type;
        const char* settings;
        const char* inks;
        float high = 56;
    };
    const One all[] = {{L"waveform", R"("style": "line")", kOwn}, {L"waveform", R"("style": "filled")", kBlue}, {L"waveform", R"("style": "bars")", kGreen},
                       {L"spectrum", R"("style": "bars")", kOwn}, {L"spectrum", R"("style": "peaks", "bars": 24)", kGreen}, {L"spectrum", R"("style": "segments", "bars": 24)", kBlue},
                       {L"spectrum", R"("style": "dots", "bars": 24)", kOwn}, {L"spectrum", R"("style": "reflection")", kBlue}, {L"spectrum", R"("style": "line")", kOwn},
                       {L"spectrum", R"("style": "ring")", kGreen, 80}, {L"spectrum", R"("style": "halo")", kOwn, 80}, {L"scope", R"("lineWidth": 3)", kBlue},
                       {L"meter", R"("fade": true)", kOwn}, {L"media", R"("fade": true)", kBlue}, {L"output", R"("always": true)", kOwn}};
    constexpr float kWide = 180, kGap = 14;
    ui::Size size{kGap + 7 * (kWide + kGap), kGap};
    for (const One& one : all) size.h += one.high + kGap;
    bool good = true;
    for (const float scale : kScales) {
        for (const auto& [behind, name] : kBehinds) {
            if (behind == Behind::Picture) continue;
            ui::Offscreen sheet(size, scale);
            if (!sheet.Ok()) return false;
            Lay(sheet, behind, size);
            Everything its(size, scale);
            float y = kGap;
            for (const One& one : all) {
                float x = kGap;
                for (const Backing backing : kBackings) {
                    if (backing == Backing::Cover) continue;
                    its.band.Put(one.type, std::string("{ ") + one.settings + ", " + one.inks + " }", {x, y, kWide, one.high}, backing, 14);
                    x += kWide + kGap;
                }
                y += one.high + kGap;
            }
            its.DrawOn(sheet);
            good &= sheet.Save(folder + Fmt(L"\\across-%s-%d.png", name, static_cast<int>(scale * 96)));
        }
    }
    return good;
}

bool DrawBackgrounds(const std::wstring& folder, const std::wstring& covers) {
    return DrawEvery(folder) && DrawStates(folder) && DrawColours(folder) && DrawCovers(folder, covers) && DrawFrames(folder);
}

bool MeasureBackgrounds() {
    constexpr ui::Size kSize{360, 96};
    constexpr float kScale = 1.5f;
    constexpr int kFrames = 600;
    for (const auto& [type, settings] : {std::pair{L"spectrum", R"({ "style": "bars" })"}, {L"media", "{}"}}) {
        for (const Backing backing : kBackings) {
            if (backing == Backing::Cover && std::wstring(type) != L"media") continue;
            ui::Offscreen sheet(kSize, kScale);
            if (!sheet.Ok()) return false;
            Everything all(kSize, kScale);
            all.band.Put(type, settings, {0, 0, kSize.w, kSize.h}, backing);
            all.DrawOn(sheet);
            // Only the painting: what the sound takes is the same on all of them. The first pictures take longer, whatever is
            // on them, and now and then something else has the core: so it is the one in the middle that counts.
            std::vector<double> spent;
            for (int i = 0; i < kFrames; ++i) {
                all.band.Play(1.0 / 60);
                const auto from = std::chrono::steady_clock::now();
                sheet.Draw(all.band.scene, {0, 0});
                sheet.GetCanvas().D2D()->Flush();
                spent.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
            }
            std::ranges::nth_element(spent, spent.begin() + kFrames / 2);
            std::printf("%-9ls on %-9ls %6.3f ms to paint\n", type, IdOf(backing), spent[kFrames / 2]);
        }
    }
    // Once for each size and for each colour.
    ui::Pixels out{static_cast<int>(kSize.w * kScale), static_cast<int>(kSize.h * kScale), {}};
    out.data.resize(static_cast<size_t>(out.width) * out.height);
    const ui::Tones tones = ui::TonesOfSunset();
    const auto from = std::chrono::steady_clock::now();
    for (int i = 0; i < 100; ++i) PaintBackdrop(tones, 18, 1, out);
    std::printf("a background in colours, once: %.3f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / 100);
    return true;
}
