#include "features/sectors.h"

#include <algorithm>
#include <utility>

#include "core/log.h"
#include "core/tr.h"
#include "features/ab.h"
#include "features/app_recording.h"
#include "features/microphone.h"
#include "features/replay.h"
#include "features/scene_rules.h"
#include "features/solo.h"
#include "features/timers.h"

namespace soundhud {

namespace {

constexpr wchar_t kWheel[] = L"wheel", kSectors[] = L"sectors", kScenes[] = L"scenes";  // in settings.json
constexpr std::wstring_view kOneScene = L"scene.";
constexpr wchar_t kUnknown = 0xE9CE;

enum class Group { Sound, Media, Microphone, Capture, SoundHUD };

struct Function {
    Group group;
    const wchar_t* id;
    Str label;  // shown until the action is asked, which is when the wheel opens
    wchar_t glyph = 0;
    const wchar_t* iconText = L"";
};

// Glyphs are Segoe Fluent Icons code points that the Segoe MDL2 Assets of Windows 10 has as well. The one that comes with
// Windows 11 is newer and says nothing about that.
const Function kFunctions[] = {
    {Group::Sound, L"output", Str::WheelOutput, 0xE7F5},  // Speakers
    {Group::Sound, L"input", Str::WheelInput, kMicGlyph},
    {Group::Sound, L"mute.foreground", Str::MuteApp, 0xE74F},  // Mute
    {Group::Sound, L"solo", Str::Solo, 0, kSoloIcon},
    {Group::Sound, L"ab", Str::Ab, 0, kAbIcon},
    {Group::Sound, L"mute.timed", Str::TimedMute, kTimersGlyph},
    {Group::Sound, L"sleep.timer", Str::SleepTimer, kSleepGlyph},
    {Group::Sound, L"scene", Str::WheelScene, kScenesGlyph},
    {Group::Media, L"media.previous", Str::Previous, 0xE892},     // Previous
    {Group::Media, L"media.play_pause", Str::PlayPause, 0xE768},  // Play
    {Group::Media, L"media.next", Str::Next, 0xE893},             // Next
    {Group::Microphone, L"mic.mute", Str::WheelMuteMicrophone, kMicOffGlyph},
    {Group::Microphone, L"mic.test", Str::WheelTestMicrophone, 0xEC71},  // MicOn
    {Group::Microphone, L"memo", Str::VoiceMemo, 0xE70B},                // QuickNote
    {Group::Capture, L"replay.save", Str::SaveReplay, kReplayGlyph},
    {Group::Capture, L"record", Str::AppRecorder, kAppRecorderGlyph},
    {Group::Capture, L"who", Str::SoundHistory, 0xE81C},  // History
    {Group::SoundHUD, L"overlay", Str::Overlay, 0xE8A9},    // ViewAll
    {Group::SoundHUD, L"widgets", Str::HideWidgets, 0xE77A},  // Unpin
};

}  // namespace

std::vector<WheelIds> SectorGroups(const json::Value& settings) {
    std::vector<WheelIds> groups;
    for (const Function& f : kFunctions) {
        if (groups.size() <= static_cast<size_t>(f.group)) groups.emplace_back();
        groups.back().push_back(f.id);
    }
    for (const SoundScene& s : ReadScenes(settings[kScenes])) groups.front().push_back(std::wstring(kOneScene) + s.id);
    return groups;
}

wheel::Item PlainSector(const std::wstring& id, const json::Value& settings) {
    for (const Function& f : kFunctions)
        if (id == f.id) return {.label = Tr(f.label), .glyph = f.glyph, .iconText = f.iconText};
    if (id.starts_with(kOneScene))
        for (const SoundScene& s : ReadScenes(settings[kScenes]))
            if (id.substr(kOneScene.size()) == s.id) return {.label = s.Label(), .glyph = s.Glyph()};
    return {.label = id, .glyph = kUnknown};
}

std::vector<wheel::Item> DescribeSectors(const WheelIds& ids, const json::Value& settings, const Actions& actions, HWND foreground) {
    std::vector<wheel::Item> items;
    for (const std::wstring& id : ids) {
        SectorAction* action = actions.Find(id);
        items.push_back(action ? action->Describe(foreground) : PlainSector(id, settings));
    }
    return items;
}

// ---------------------------------------------------------------- what can be done to a wheel

// The most used controls, one diagnostic entry, and getting the widgets out of sight. The overlay has a hotkey and the icon
// in the tray.
const WheelIds& DefaultSectors() {
    static const WheelIds ids{L"output", L"media.play_pause", L"solo", L"mute.foreground", L"widgets", L"replay.save", L"mic.mute", L"who"};
    return ids;
}

WheelIds ReadSectors(const json::Value& settings) {
    WheelIds ids;
    for (const json::Value& v : settings[kWheel][kSectors].Items())
        if (std::wstring id = v.AsString(); !id.empty() && ids.size() < kMostSectors) ids.push_back(std::move(id));
    return ids.empty() ? DefaultSectors() : ids;
}

WheelIds Swapped(WheelIds ids, size_t a, size_t b) {
    if (a < ids.size() && b < ids.size()) std::swap(ids[a], ids[b]);
    return ids;
}

WheelIds WithFunction(WheelIds ids, size_t at, const std::wstring& id) {
    if (at >= ids.size() || ids[at] == id) return ids;
    const auto other = std::find(ids.begin(), ids.end(), id);
    if (other != ids.end()) *other = ids[at];
    ids[at] = id;
    return ids;
}

WheelIds WithOneMore(WheelIds ids, const std::wstring& id) {
    if (ids.size() < kMostSectors && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
    return ids;
}

WheelIds Without(WheelIds ids, size_t at) {
    if (at < ids.size() && ids.size() > kFewestSectors) ids.erase(ids.begin() + static_cast<std::ptrdiff_t>(at));
    return ids;
}

// ---------------------------------------------------------------- what is on the wheel

void Sectors::Change(WheelIds ids, std::optional<WheelIds> before) {
    if (ids == ids_ || ids.empty()) return;
    ids_ = std::move(ids);
    before_ = std::move(before);
    json::Value& wheel = settings_.Section(kWheel);
    if (AreDefault()) {
        wheel.Remove(kSectors);
        if (wheel.Members().empty()) settings_.Remove(kWheel);
    } else {
        json::Value all = json::Value::Array();
        for (const std::wstring& id : ids_) all.Append(id);
        wheel.Set(kSectors, std::move(all));
    }
    settings_.SaveSoon();
    Log(L"wheel: %ls from now on", ListOf(ids_).c_str());
    std::erase_if(watchers_, [](const auto& w) { return w.expired(); });
    const auto all = watchers_;  // a call may add one, or end one
    for (const auto& weak : all)
        if (const auto watcher = weak.lock()) (*watcher)();
}

void Sectors::Undo() {
    if (before_) Change(WheelIds(*before_), {});
}

std::shared_ptr<void> Sectors::Watch(std::function<void()> changed) {
    auto watcher = std::make_shared<std::function<void()>>(std::move(changed));
    watchers_.push_back(watcher);
    return watcher;
}

std::wstring ListOf(const WheelIds& ids) {
    std::wstring list;
    for (const std::wstring& id : ids) list += (list.empty() ? L"" : L", ") + id;
    return list;
}

}  // namespace soundhud
