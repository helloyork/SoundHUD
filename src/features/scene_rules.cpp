#include "features/scene_rules.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/log.h"
#include "rules/program_id.h"

namespace soundhud {

using audio::Change;
using audio::DeviceList;
using audio::Session;

namespace {

constexpr wchar_t kMutedWord[] = L"muted", kOpenWord[] = L"open";

constexpr float kNothing = 0.002f;
constexpr float kNoticed = 0.004f;  // for devices: a change that is somebody's and no rounding. The flyout goes by 0.01

bool Same(float a, float b) { return std::fabs(a - b) < 0.002f; }
bool Same(bool a, bool b) { return a == b; }
// Also while it is to be as before already, but may still be what the scene before has made of it.
template <class T>
bool Owed(const std::optional<Held<T>>& held) {
    return held && !held->theirs && (!Same(held->before, held->set) || (held->last && !Same(held->before, *held->last)));
}
bool SameLevel(float a, float b) { return std::fabs(a - b) < kNoticed; }

std::wstring Lower(std::wstring text) {
    CharLowerBuffW(text.data(), static_cast<DWORD>(text.size()));
    return text;
}

const audio::Device* Find(const DeviceList& devices, const std::wstring& id) {
    for (const audio::Device& d : devices)
        if (d.id == id) return &d;
    return nullptr;
}

std::wstring NameIn(const DeviceList& devices, const std::wstring& id) {
    const audio::Device* d = Find(devices, id);
    return d ? audio::OutputName(*d, devices) : std::wstring();
}

void AddOnce(std::vector<std::wstring>* names, const std::wstring& name) {
    if (std::find(names->begin(), names->end(), name) == names->end()) names->push_back(name);
}

}  // namespace

// ---------------------------------------------------------------- what a scene is

const std::vector<SceneIcon>& SceneIcons() {
    // Glyphs of Segoe MDL2 Assets as well. None of them stands for something else in SoundHUD: the moon is the sleep timer's.
    static const std::vector<SceneIcon> icons{
        {L"meeting", Str::SceneMeeting, 0xE716},      // People
        {L"game", Str::SceneGame, 0xE7FC},            // Game
        {L"music", Str::SceneMusic, 0xEC4F},          // MusicNote
        {L"movie", Str::SceneMovie, 0xE8B2},          // Movies
        {L"night", Str::SceneNight, 0xF08C},          // BlueLight: the night light of Windows
        {L"work", Str::SceneWork, 0xE821},            // Work
        {L"streaming", Str::SceneStreaming, 0xE714},  // Video: a camera
    };
    return icons;
}

bool SoundScene::Has(ScenePart part) const {
    switch (part) {
    case ScenePart::Output: return output.has_value();
    case ScenePart::Volume: return volume.has_value();
    case ScenePart::Input: return input.has_value();
    case ScenePart::Microphone: return muted.has_value();
    case ScenePart::Apps: return apps.has_value();
    }
    return false;
}

std::wstring SoundScene::Label() const {
    if (!name.empty()) return name;
    if (!icon) return id;
    return number > 1 ? Tr(icon->name) + L" " + std::to_wstring(number) : Tr(icon->name);
}

namespace {

// In percent, as Windows shows volumes, and to a tenth: some headphones are used at 2.5 %.
double AsPercent(float volume) { return std::round(volume * 1000.0) / 10; }
std::optional<float> FromPercent(const json::Value& v) {
    const double percent = v.AsNumber(-1);
    if (!(percent >= 0 && percent <= 100)) return std::nullopt;
    return static_cast<float>(percent / 100);
}

std::optional<SoundScene::Device> ReadDevice(const json::Value& from) {
    SoundScene::Device d{from[L"device"].AsString(), from[L"name"].AsString()};
    if (d.id.empty()) return std::nullopt;
    if (d.name.empty()) d.name = d.id;
    return d;
}

std::optional<SoundScene::Defaults> ReadDefaults(const json::Value& from) {
    const std::optional<SoundScene::Device> device = ReadDevice(from);
    if (!device) return std::nullopt;
    SoundScene::Defaults d{*device, from[L"calls"].AsString()};
    if (d.calls == d.device.id) d.calls.clear();
    return d;
}

std::optional<SoundScene::App> ReadApp(const json::Value& from) {
    SoundScene::App app{.name = from[L"name"].AsString(), .path = from[L"path"].AsString(), .system = from[L"system"].AsBool()};
    if (app.system) app.path.clear();
    else if (app.path.empty()) return std::nullopt;
    app.volume = FromPercent(from[L"volume"]);
    if (from[L"muted"].type() == json::Value::Type::Bool) app.muted = from[L"muted"].AsBool();
    if (!app.volume && !app.muted) return std::nullopt;
    return app;
}

bool Taken(const std::vector<SoundScene>& scenes, const std::wstring& id) {
    return std::any_of(scenes.begin(), scenes.end(), [&](const SoundScene& s) { return s.id == id; });
}

std::wstring Numbered(const std::wstring& id, int number) { return number > 1 ? id + L"-" + std::to_wstring(number) : id; }

// What is in settings.json is a list. Somebody may have written one scene there, and not in a list.
std::vector<json::Value> ItemsOf(const json::Value& all) {
    if (all.IsArray()) return all.Items();
    if (all.IsNull()) return {};
    return {all};
}

template <class F>
json::Value Edited(const json::Value& all, size_t place, F edit) {
    std::vector<json::Value> items = ItemsOf(all);
    if (place < items.size()) edit(items[place]);
    json::Value out = json::Value::Array();
    for (json::Value& v : items) out.Append(std::move(v));
    return out;
}

json::Value* PartAt(json::Value& scene, const wchar_t* name, bool list = false) {
    json::Value& part = scene.At(name);
    if (list ? !part.IsArray() : !part.IsObject()) part = list ? json::Value::Array() : json::Value::Object();
    return &part;
}

void WriteDevice(json::Value* to, const SoundScene::Device& device) {
    to->Set(L"device", device.id);
    to->Set(L"name", device.name);
}

void WriteDefaults(json::Value& scene, const wchar_t* name, const std::optional<SoundScene::Defaults>& defaults) {
    if (!defaults) return scene.Remove(name);
    json::Value* part = PartAt(scene, name);
    WriteDevice(part, defaults->device);
    if (defaults->calls.empty()) part->Remove(L"calls");
    else part->Set(L"calls", defaults->calls);
}

std::wstring KeyOf(const SoundScene::App& app) { return app.system ? L"system" : rules::WithoutVersions(app.path); }
std::wstring KeyOf(const Session& s) { return s.system ? L"system" : s.ownerPath.empty() ? L"" : rules::WithoutVersions(s.ownerPath); }

void WriteApp(json::Value* to, const SoundScene::App& app) {
    to->Set(L"name", app.name);
    if (app.system) to->Set(L"system", true);
    else to->Set(L"path", app.path);
    if (app.volume) to->Set(L"volume", AsPercent(*app.volume));
    if (app.muted) to->Set(L"muted", *app.muted);
}

void WriteApps(json::Value& scene, const std::optional<std::vector<SoundScene::App>>& apps) {
    if (!apps) return scene.Remove(L"apps");
    std::vector<json::Value> items = PartAt(scene, L"apps", true)->Items();
    for (const SoundScene::App& app : *apps) {
        const auto at = std::find_if(items.begin(), items.end(), [&](const json::Value& v) {
            const std::optional<SoundScene::App> known = ReadApp(v);
            return known && KeyOf(*known) == KeyOf(app);
        });
        if (at != items.end()) WriteApp(&*at, app);
        else WriteApp(&items.emplace_back(json::Value::Object()), app);
    }
    json::Value list = json::Value::Array();
    for (json::Value& v : items) list.Append(std::move(v));
    scene.Set(L"apps", std::move(list));
}

void WritePart(json::Value& to, const SoundScene& from, ScenePart part) {
    switch (part) {
    case ScenePart::Output: return WriteDefaults(to, L"output", from.output);
    case ScenePart::Input: return WriteDefaults(to, L"input", from.input);
    case ScenePart::Volume:
        if (!from.volume) return to.Remove(L"volume");
        WriteDevice(PartAt(to, L"volume"), from.volume->device);
        PartAt(to, L"volume")->Set(L"percent", AsPercent(from.volume->volume));
        return;
    case ScenePart::Microphone:
        if (!from.muted) to.Remove(L"microphone");
        else to.Set(L"microphone", *from.muted ? kMutedWord : kOpenWord);
        return;
    case ScenePart::Apps: return WriteApps(to, from.apps);
    }
}

// The first number that none of the scenes has that go by the name of this icon.
int FreeNumber(const std::vector<SoundScene>& all, const SceneIcon& icon, const SoundScene* except) {
    for (int n = 1;; ++n)
        if (std::none_of(all.begin(), all.end(), [&](const SoundScene& s) {
                return s.icon == &icon && s.name.empty() && s.number == n && !(except && s.place == except->place);
            }))
            return n;
}

}  // namespace

std::vector<SoundScene> ReadScenes(const json::Value& all) {
    std::vector<SoundScene> scenes;
    const std::vector<json::Value> items = ItemsOf(all);
    for (size_t i = 0; i < items.size(); ++i) {
        const json::Value& from = items[i];
        SoundScene s{.place = i, .id = from[L"id"].AsString(), .name = from[L"name"].AsString()};
        const std::wstring icon = Lower(from[L"icon"].AsString());
        for (const SceneIcon& one : SceneIcons())
            if (icon == one.id) s.icon = &one;
        if (const int number = from[L"number"].AsInt(); number > 1) s.number = number;
        s.output = ReadDefaults(from[L"output"]);
        s.input = ReadDefaults(from[L"input"]);
        // A bare number is of the output device of the scene.
        const json::Value& volume = from[L"volume"];
        const std::optional<float> percent = FromPercent(volume.IsObject() ? volume[L"percent"] : volume);
        std::optional<SoundScene::Device> device = ReadDevice(volume);
        if (!device && s.output) device = s.output->device;
        if (percent && device) s.volume = SoundScene::Volume{*device, *percent};
        const std::wstring microphone = from[L"microphone"].AsString();
        if (microphone == kMutedWord || microphone == kOpenWord) s.muted = microphone == kMutedWord;
        if (from[L"apps"].IsArray()) {
            s.apps.emplace();
            for (const json::Value& v : from[L"apps"].Items())
                if (std::optional<SoundScene::App> app = ReadApp(v)) s.apps->push_back(std::move(*app));
        }
        const bool anything = std::any_of(std::begin(kSceneParts), std::end(kSceneParts), [&](ScenePart p) { return s.Has(p); });
        if (s.id.empty() && !s.icon && s.name.empty() && !anything) continue;
        if (s.id.empty()) s.id = s.icon ? s.icon->id : L"scene";
        const std::wstring id = s.id;
        for (int n = 2; Taken(scenes, s.id); ++n) s.id = Numbered(id, n);
        scenes.push_back(std::move(s));
    }
    return scenes;
}

json::Value AddScene(const json::Value& all, const SoundScene& scene) {
    json::Value item = json::Value::Object();
    item.Set(L"id", scene.id);
    if (scene.icon) item.Set(L"icon", scene.icon->id);
    if (!scene.name.empty()) item.Set(L"name", scene.name);
    if (scene.number > 1) item.Set(L"number", scene.number);
    for (const ScenePart part : kSceneParts) WritePart(item, scene, part);
    json::Value out = Edited(all, SIZE_MAX, [](json::Value&) {});
    out.Append(std::move(item));
    return out;
}

json::Value RemoveScene(const json::Value& all, size_t place) {
    const std::vector<json::Value> items = ItemsOf(all);
    json::Value out = json::Value::Array();
    for (size_t i = 0; i < items.size(); ++i)
        if (i != place) out.Append(items[i]);
    return out;
}

json::Value SetSceneIcon(const json::Value& all, const SoundScene& scene, const SceneIcon& icon) {
    const int number = FreeNumber(ReadScenes(all), icon, &scene);
    return Edited(all, scene.place, [&](json::Value& item) {
        if (item[L"id"].AsString().empty()) item.Set(L"id", scene.id);  // it must not become another with the icon
        item.Set(L"icon", icon.id);
        if (number > 1 && scene.name.empty()) item.Set(L"number", number);
        else item.Remove(L"number");
    });
}

json::Value SetScenePart(const json::Value& all, const SoundScene& scene, const SoundScene& from, ScenePart part) {
    return Edited(all, scene.place, [&](json::Value& item) { WritePart(item, from, part); });
}

SoundScene NewScene(const std::vector<SoundScene>& all, const SceneIcon& icon) {
    SoundScene s{.place = SIZE_MAX, .icon = &icon, .number = FreeNumber(all, icon, nullptr)};
    for (int n = s.number; s.id = Numbered(icon.id, n), Taken(all, s.id);) ++n;
    return s;
}

// ---------------------------------------------------------------- how it is now

Defaults DefaultsIn(const DeviceList& devices) {
    Defaults d;
    for (const audio::Device& one : devices) {
        if (one.IsDefault()) d.device = one.id;
        if (one.roles & audio::kCommunications) d.calls = one.id;
    }
    return d;
}

namespace {

bool MutedBySomebody(const Session& s, const Silenced& silenced) { return s.muted && !silenced(s); }

// A program can have sessions on several devices. Those that count are on the device that plays, if it has any there: the
// others are what Windows has kept from another day.
std::set<std::wstring> KeysOn(const std::vector<Session>& sessions, const std::wstring& device) {
    std::set<std::wstring> keys;
    for (const Session& s : sessions)
        if (s.device == device) keys.insert(KeyOf(s));
    return keys;
}
bool Counts(const Session& s, const std::wstring& device, const std::set<std::wstring>& onIt) {
    return s.device == device || !onIt.count(KeyOf(s));
}

std::optional<SoundScene::Defaults> DefaultsOf(const DeviceList& devices) {
    const Defaults is = DefaultsIn(devices);
    if (is.device.empty()) return std::nullopt;
    return SoundScene::Defaults{{is.device, NameIn(devices, is.device)}, is.calls == is.device ? L"" : is.calls};
}

}  // namespace

namespace {

// Whether `id` is another one now.
bool Moved(const DeviceList& devices, const std::wstring& name, std::wstring* id) {
    const audio::Device* d = id->empty() ? nullptr : audio::Meant(*id, name, devices);
    if (!d || d->id == *id) return false;
    Log(L"scenes: %ls is %ls now, and was %ls", name.c_str(), d->id.c_str(), id->c_str());
    *id = d->id;
    return true;
}

// Nothing is on record of what the one for communications is called, unless it is the same.
bool Moved(const DeviceList& devices, const std::wstring& name, std::wstring* device, std::wstring* calls) {
    const std::wstring before = *device;
    if (!Moved(devices, name, device)) return false;
    if (*calls == before) *calls = *device;
    return true;
}

}  // namespace

void Follow(const audio::OutputList& outputs, const audio::InputList& inputs, SoundScene* scene) {
    if (scene->output) Moved(outputs, scene->output->device.name, &scene->output->device.id, &scene->output->calls);
    if (scene->input) Moved(inputs, scene->input->device.name, &scene->input->device.id, &scene->input->calls);
    if (scene->volume) Moved(outputs, scene->volume->device.name, &scene->volume->device.id);
}

SoundScene SceneOf(const Present& now, const Silenced& silenced) {
    SoundScene s;
    s.output = DefaultsOf(now.outputs);
    s.input = DefaultsOf(now.inputs);
    if (s.output)
        if (const DeviceSound* d = now.sounds.Find(s.output->device.id)) s.volume = SoundScene::Volume{s.output->device, d->volume};
    if (now.muted.value_or(false)) s.muted = true;
    s.apps.emplace();
    const std::wstring device = DefaultsIn(now.outputs).device;
    const std::set<std::wstring> onIt = KeysOn(now.sessions.sessions, device);
    std::map<std::wstring, size_t> at;
    for (const Session& one : now.sessions.sessions) {
        const std::wstring key = KeyOf(one);
        if (key.empty() || !Counts(one, device, onIt)) continue;
        const bool muted = MutedBySomebody(one, silenced);
        const auto [where, isNew] = at.emplace(key, s.apps->size());
        if (isNew) {
            s.apps->push_back({one.name, one.system ? L"" : one.ownerPath, one.system, one.volume, muted});
            continue;
        }
        SoundScene::App& app = (*s.apps)[where->second];
        app.volume = std::max(*app.volume, one.volume);
        app.muted = *app.muted && muted;
    }
    return s;
}

void AddMicrophone(const Present& now, SoundScene* scene) {
    if (now.muted) scene->muted = now.muted;
}

// ---------------------------------------------------------------- the devices

void DefaultKeeper::Look(const DeviceList& devices, double now) {
    const std::wstring is = DefaultsIn(devices).device;
    if (is.empty()) return;  // there is none at all, which is nobody's choice
    if (is == set_) {
        byHand_ = false;
        expected_ = is;
        return;
    }
    if (byHand_) {
        // The one that was left is gone as well, a moment later: it was pulled out, and the other is what Windows took.
        if (!Find(devices, left_) && now - when_ < kGoing) byHand_ = false;
    } else if (is != expected_ && Find(devices, expected_)) {
        byHand_ = true;
        left_ = expected_;
        when_ = now;
    }
    expected_ = is;
}

namespace {

// After a crash in the middle it can be that what the scene before has set is still there.
template <class T, class S>
void Arrive(Held<T>& held, const T& is, S same) {
    if (held.last && !same(is, held.set) && same(is, *held.last)) held.set = *held.last;
    held.last.reset();
}

}  // namespace

void SceneDevices::TurnDefaults(std::optional<Role>& role, const std::optional<SoundScene::Defaults>& wanted, const DeviceList& now,
                                double time, std::optional<Defaults>* to, std::vector<std::wstring>* away) {
    const Defaults is = DefaultsIn(now);
    if (role) role->keeper.Look(now, time);
    const bool ours = role && !role->keeper.ByHand();
    const bool ourCalls = role && (is.calls == role->is.set.calls || !Find(now, role->is.set.calls));
    const Defaults before{ours ? role->is.before.device : is.device, ourCalls ? role->is.before.calls : is.calls};
    Defaults want = is;
    if (wanted && Find(now, wanted->device.id)) {
        want = {wanted->device.id, Find(now, wanted->calls) ? wanted->calls : wanted->device.id};
        const std::wstring name = ours ? role->name : NameIn(now, is.device);
        role.reset();
        if (want != is || want != before) role.emplace(Role{{before, want, is}, name, DefaultKeeper(want.device)});
    } else {
        if (wanted) AddOnce(away, wanted->device.name);
        if (!role) return;
        // Back to what it was. The record stays until that has been done.
        if (Find(now, before.device)) want.device = before.device;
        else if (!before.device.empty()) AddOnce(away, role->name);
        if (Find(now, before.calls)) want.calls = before.calls;
    }
    if (want != is) *to = want;
}

bool SceneDevices::Ours(const Level& level, float now, float limit) {
    return SameLevel(now, level.is.set) || SameLevel(now, std::min(level.is.set, limit)) || (level.is.last && SameLevel(now, *level.is.last)) ||
           (level.low && now < kNothing);
}

void Presence::Look(const DeviceList& devices, double now, bool followed) {
    if (followed)
        for (const std::wstring& id : there_) seen_[id] = now;
    there_.clear();
    for (const audio::Device& d : devices) {
        there_.insert(d.id);
        seen_[d.id] = now;
    }
}

double Presence::Wait(const std::wstring& device, double now) const {
    if (device.empty() || there_.count(device)) return 0;
    if (now - started_ < kArriving) return kReturns;
    const auto seen = seen_.find(device);
    return seen == seen_.end() ? 0 : std::max(seen->second + kReturns - now, 0.0);
}

SceneDevices::Needs SceneDevices::NeedsFor(const SoundScene* to) const {
    const auto of = [](const std::optional<Role>& role, const std::optional<SoundScene::Defaults>& wanted) -> std::vector<SoundScene::Device> {
        if (wanted) return {wanted->device};
        if (role && !role->keeper.ByHand()) return {{role->is.before.device, role->name}, {role->is.before.calls, {}}};
        return {};
    };
    Needs needs{of(output_, to ? to->output : std::nullopt), of(input_, to ? to->input : std::nullopt)};
    if (to && to->volume) needs.outputs.push_back(to->volume->device);
    return needs;
}

bool SceneDevices::FollowOutputs(const audio::OutputList& devices) {
    bool any = output_ && Moved(devices, output_->name, &output_->is.before.device, &output_->is.before.calls);
    std::map<std::wstring, Level> all;
    for (const auto& [id, level] : volumes_) {
        std::wstring now = id;
        if (Moved(devices, level.name, &now)) any = true;
        if (now != id && volumes_.count(now)) continue;  // it has a record of its own by now
        Level& kept = all[now] = level;
        if (const std::wstring name = NameIn(devices, now); !name.empty()) kept.name = name;
    }
    volumes_ = std::move(all);
    return any;
}

bool SceneDevices::FollowInputs(const audio::InputList& devices) {
    return input_ && Moved(devices, input_->name, &input_->is.before.device, &input_->is.before.calls);
}

SceneDevices::Plan SceneDevices::Turn(const SoundScene* to, const Present& now, const Around& around) {
    Plan plan;
    const std::wstring output = DefaultsIn(now.outputs).device;
    TurnDefaults(output_, to ? to->output : std::nullopt, now.outputs, around.now, &plan.output, &plan.away);
    TurnDefaults(input_, to ? to->input : std::nullopt, now.inputs, around.now, &plan.input, &plan.away);

    // The volumes: the one the scene has, and those of the scenes before it, which go back.
    const std::optional<SoundScene::Volume> wanted = to ? to->volume : std::nullopt;
    std::set<std::wstring> ids;
    for (const auto& [id, level] : volumes_) ids.insert(id);
    if (wanted) ids.insert(wanted->device.id);
    const auto change = [&plan](const std::wstring& id, float from, float volume) {
        if (!Same(from, volume)) (volume < from ? plan.down : plan.up).push_back({.device = id, .volume = volume});
    };
    for (const std::wstring& id : ids) {
        const DeviceSound* d = now.sounds.Find(id);
        const bool want = wanted && wanted->device.id == id;
        if (!d) {
            if (want) AddOnce(&plan.away, wanted->device.name);
            continue;  // what is owed to it waits until it is there
        }
        const float limit = around.limit(id);
        const auto level = volumes_.find(id);
        const bool ours = level != volumes_.end() && Ours(level->second, d->volume, limit);
        const float before = ours ? level->second.is.before : d->volume;
        const float volume = std::min(want ? wanted->volume : before, limit);
        if (want) volumes_[id] = {{before, volume, d->volume}, false};
        else if (!ours) volumes_.erase(id);
        if (want || ours) change(id, d->volume, volume);
    }

    if (around.hold && plan.output && plan.output->device != output) {
        const std::wstring& id = plan.output->device;
        if (const DeviceSound* d = now.sounds.Find(id); d && !d->muted && d->volume > kNothing) {
            float volume = d->volume;
            for (std::vector<SoundChange>* list : {&plan.down, &plan.up})
                std::erase_if(*list, [&](const SoundChange& c) { return c.device == id ? (volume = *c.volume, true) : false; });
            plan.down.push_back({.device = id, .volume = 0.0f});
            plan.up.push_back({.device = id, .volume = volume});
            volumes_.try_emplace(id, Level{{d->volume, d->volume, {}}, false}).first->second.low = true;
            plan.held = true;
        }
    }

    for (auto& [id, level] : volumes_)
        if (level.name.empty()) level.name = NameIn(now.outputs, id);

    if (to && to->muted) {
        if (now.muted) {
            const bool ours = microphone_ && !microphone_->theirs && microphone_->set == *now.muted;
            const bool before = ours ? microphone_->before : *now.muted;
            if (*to->muted != *now.muted) plan.mute = to->muted;
            microphone_.reset();
            if (before != *to->muted || plan.mute) microphone_ = Held<bool>{before, *to->muted, now.muted};
            plan.forNow = plan.asBefore = !before;
        }
    } else if (microphone_ && !microphone_->theirs && microphone_->before != now.muted.value_or(!microphone_->before)) {
        plan.mute = microphone_->before;
        plan.asBefore = true;
    } else if (microphone_ && microphone_->theirs && microphone_->set && !microphone_->before) {
        plan.rest = true;
    }
    return plan;
}

void SceneDevices::Turned(const SoundScene* to, const Present& after) {
    const auto arrived = [](std::optional<Role>& role, bool wanted, const DeviceList& devices) {
        if (!role) return;
        const Defaults is = DefaultsIn(devices);
        // Whatever it is now is what came of it.
        role->is.set = is;
        role->is.last.reset();
        role->keeper = DefaultKeeper(is.device);
        if (!wanted || is == role->is.before) role.reset();
    };
    const auto there = [](const std::optional<SoundScene::Defaults>& d, const DeviceList& devices) { return d && Find(devices, d->device.id); };
    arrived(output_, to && there(to->output, after.outputs), after.outputs);
    arrived(input_, to && there(to->input, after.inputs), after.inputs);

    std::erase_if(volumes_, [&](auto& one) {
        const DeviceSound* d = after.sounds.Find(one.first);
        if (!d) return false;
        Level& level = one.second;
        // Not every device can be set to every volume.
        level = {{level.is.before, d->volume, {}}, false, 0, level.name};
        return !(to && to->volume && to->volume->device.id == one.first) || SameLevel(level.is.before, level.is.set);
    });

    if (!microphone_) return;
    microphone_->last.reset();
    if (!to || !to->muted || after.muted != to->muted || microphone_->before == microphone_->set) microphone_.reset();
}

namespace {

void LookAt(auto& role, const DeviceList& devices, double now) {
    if (!role) return;
    const Defaults is = DefaultsIn(devices);
    if (role->is.last) {
        Arrive(role->is, is, [](const Defaults& a, const Defaults& b) { return a.device == b.device; });
        role->keeper = DefaultKeeper(role->is.set.device);
    }
    role->keeper.Look(devices, now);
}

}  // namespace

void SceneDevices::LookAtOutputs(const audio::OutputList& devices, double now) { LookAt(output_, devices, now); }
void SceneDevices::LookAtInputs(const audio::InputList& devices, double now) { LookAt(input_, devices, now); }

// Nobody who mutes it and unmutes it, or the other way round, wants it to be the scene's again: least of all would they
// want it opened one day because a scene goes.
void SceneDevices::LookAtMicrophone(std::optional<bool> muted) {
    if (!microphone_ || !muted) return;
    // Opened by somebody, and then muted by somebody: nothing of it is the scene's any more.
    if (microphone_->theirs && *muted == microphone_->set) return microphone_.reset();
    Arrive(*microphone_, *muted, std::equal_to<bool>());
    if (*muted != microphone_->set) microphone_->theirs = true;
}

void SceneDevices::Renew(const SoundScene& old, const Present& now, ScenePart part) {
    // Where there is no record, the scene has found it as it wanted it.
    const auto renew = [](std::optional<Role>& role, const std::optional<SoundScene::Defaults>& was, const DeviceList& devices) {
        const Defaults is = DefaultsIn(devices);
        if (!was || is.device.empty()) return;
        if (!role) {
            const Defaults before{was->device.id, was->calls.empty() ? was->device.id : was->calls};
            if (!Find(devices, before.device) || before == is) return;
            role.emplace(Role{{before, is, {}}, was->device.name, DefaultKeeper()});
        }
        role->is.set = is;
        role->keeper = DefaultKeeper(is.device);
    };
    switch (part) {
    case ScenePart::Output: return renew(output_, old.output, now.outputs);
    case ScenePart::Input: return renew(input_, old.input, now.inputs);
    case ScenePart::Volume: {
        if (!old.volume) return;
        const std::wstring& id = old.volume->device.id;
        if (const DeviceSound* d = now.sounds.Find(id))
            volumes_.try_emplace(id, Level{{old.volume->volume, d->volume, {}}, false, 0, NameIn(now.outputs, id)}).first->second.is.set = d->volume;
        return;
    }
    case ScenePart::Microphone:
        if (!now.muted || !old.muted) return;
        if (!microphone_) microphone_ = Held<bool>{*old.muted, *now.muted};
        microphone_->set = *now.muted;
        microphone_->theirs = false;
        return;
    case ScenePart::Apps: return;  // SceneApps
    }
}

std::vector<SoundChange> SceneDevices::GiveBack(const DeviceSounds& now, bool on) {
    std::vector<SoundChange> changes;
    std::erase_if(volumes_, [&](auto& one) {
        const DeviceSound* d = now.Find(one.first);
        Level& level = one.second;
        if (!d) {
            level.tries = 0;
            return false;
        }
        const auto ask = [&](float volume) {
            if (level.tries++ < SceneApps::kTimes) changes.push_back({.device = one.first, .volume = volume});
        };
        if (level.low) {
            if (d->volume < kNothing && level.is.set > kNothing) return ask(level.is.set), false;
            level.low = false;
            level.tries = 0;
        }
        if (on) return false;
        if (!Ours(level, d->volume, 1) || SameLevel(d->volume, level.is.before)) return true;
        ask(level.is.before);
        return false;
    });
    return changes;
}

bool SceneDevices::Holds() const {
    return std::any_of(volumes_.begin(), volumes_.end(), [](const auto& one) { return one.second.low; });
}

std::vector<SoundChange> SceneDevices::ToRaise() const {
    std::vector<SoundChange> changes;
    for (const auto& [id, level] : volumes_)
        if (level.low) changes.push_back({.device = id, .volume = level.is.set});
    return changes;
}

void SceneDevices::Raised(const DeviceSounds& now) {
    for (auto& [id, level] : volumes_)
        if (const DeviceSound* d = now.Find(id); d && d->volume > kNothing) level.low = false;
}

// ---------------------------------------------------------------- the devices in state.json

namespace {

json::Value ToJson(const Defaults& d) {
    json::Value v = json::Value::Object();
    v.Set(L"device", d.device);
    if (d.calls != d.device) v.Set(L"calls", d.calls);
    return v;
}
json::Value ToJson(float v) { return v; }
json::Value ToJson(bool v) { return v; }

bool FromJson(const json::Value& v, Defaults* to) {
    to->device = v[L"device"].AsString();
    to->calls = v[L"calls"].AsString(to->device);
    return !to->device.empty();
}
bool FromJson(const json::Value& v, float* to) {
    *to = static_cast<float>(v.AsNumber(-1));
    return *to >= 0 && *to <= 1;
}
bool FromJson(const json::Value& v, bool* to) {
    *to = v.AsBool();
    return v.type() == json::Value::Type::Bool;
}

template <class T>
void Put(json::Value* to, const Held<T>& held) {
    to->Set(L"before", ToJson(held.before));
    to->Set(L"set", ToJson(held.set));
    if (held.last) to->Set(L"last", ToJson(*held.last));
    if (held.theirs) to->Set(L"changedByHand", true);
    if (held.wished) to->Set(L"updated", true);
}
template <class T>
std::optional<Held<T>> Get(const json::Value& from) {
    Held<T> held;
    if (!FromJson(from[L"before"], &held.before) || !FromJson(from[L"set"], &held.set)) return std::nullopt;
    if (T last; from.Find(L"last") && FromJson(from[L"last"], &last)) held.last = last;
    held.theirs = from[L"changedByHand"].AsBool();
    held.wished = from[L"updated"].AsBool();
    return held;
}

}  // namespace

void SceneDevices::Save(json::Value* to) const {
    const auto role = [&](const wchar_t* name, const std::optional<Role>& r) {
        if (!r) return;
        json::Value v = json::Value::Object();
        v.Set(L"name", r->name);
        Put(&v, r->is);
        if (r->keeper.ByHand()) v.Set(L"changedByHand", true);
        to->Set(name, std::move(v));
    };
    role(L"output", output_);
    role(L"input", input_);
    if (!volumes_.empty()) {
        json::Value list = json::Value::Array();
        for (const auto& [id, level] : volumes_) {
            json::Value v = json::Value::Object();
            v.Set(L"device", id);
            if (!level.name.empty()) v.Set(L"name", level.name);
            Put(&v, level.is);
            if (level.low) v.Set(L"low", true);
            list.Append(std::move(v));
        }
        to->Set(L"volumes", std::move(list));
    }
    if (microphone_) {
        json::Value v = json::Value::Object();
        Put(&v, *microphone_);
        to->Set(L"microphoneMuted", std::move(v));
    }
}

void SceneDevices::Load(const json::Value& from) {
    const auto role = [&](const wchar_t* name) -> std::optional<Role> {
        const std::optional<Held<Defaults>> is = Get<Defaults>(from[name]);
        if (!is) return std::nullopt;
        return Role{*is, from[name][L"name"].AsString(), DefaultKeeper(is->set.device, is->theirs)};
    };
    output_ = role(L"output");
    input_ = role(L"input");
    volumes_.clear();
    for (const json::Value& v : from[L"volumes"].Items())
        if (const std::optional<Held<float>> is = Get<float>(v); is && !v[L"device"].AsString().empty())
            volumes_[v[L"device"].AsString()] = {*is, v[L"low"].AsBool(), 0, v[L"name"].AsString()};
    microphone_ = Get<bool>(from[L"microphoneMuted"]);
}

// ---------------------------------------------------------------- the programs

void SceneApps::Want(const std::optional<std::vector<SoundScene::App>>& apps) {
    wanted_.clear();
    on_ = apps.has_value();
    if (apps)
        for (const SoundScene::App& app : *apps) wanted_[KeyOf(app)] = app;
    theirs_.clear();
    for (auto& [instance, there] : there_) there = {};
    // What somebody has changed under the scene before is theirs for good.
    for (Record& r : records_) {
        if (r.volume && r.volume->theirs) r.volume.reset();
        if (r.muted && r.muted->theirs) r.muted.reset();
    }
    // What the scene has left as it was is nothing to give back.
    if (!on_) std::erase_if(records_, [](const Record& r) { return !Owed(r.volume) && !Owed(r.muted); });
    first_ = true;
    loaded_ = false;
}

void SceneApps::Renew(const std::vector<SoundScene::App>& apps, const std::vector<Session>& sessions, const Silenced& silenced) {
    if (!on_) return;
    wanted_.clear();
    for (const SoundScene::App& app : apps) wanted_[KeyOf(app)] = app;
    theirs_.clear();
    for (const Session& s : sessions) {
        Record* r = RecordOf(s.instance);
        const auto t = there_.find(s.instance);
        if (!r || t == there_.end() || !wanted_.count(KeyOf(s))) continue;
        const bool muted = MutedBySomebody(s, silenced);
        if (r->volume) {
            const bool wished = r->volume->wished || r->volume->theirs || !Same(s.volume, r->volume->set);
            r->volume = Held<float>{r->volume->before, s.volume, {}, false, wished};
            t->second.volume = s.volume;
        }
        if (r->muted) r->muted = Held<bool>{r->muted->before, muted}, t->second.muted = muted;
    }
}

bool SceneApps::Owes() const {
    return std::any_of(records_.begin(), records_.end(), [](const Record& r) { return Owed(r.volume) || Owed(r.muted); });
}

void SceneApps::Known(const std::vector<Session>& sessions) {
    seen_.emplace();
    for (const Session& s : sessions) seen_->insert(s.instance);
}

bool SceneApps::Follow(const audio::OutputList& devices) {
    bool any = false;
    for (Record& r : records_) {
        const std::wstring before = r.identifier.substr(0, r.identifier.find(L'|'));
        std::wstring now = before;
        if (Moved(devices, r.device, &now)) {
            for (std::wstring* id : {&r.identifier, &r.instance})
                if (id->starts_with(before)) id->replace(0, before.size(), now);
            r.moved = any = true;
        }
        if (const std::wstring name = NameIn(devices, now); !name.empty()) r.device = name;
    }
    return any;
}

bool SceneApps::Expect(const std::vector<Session>& sessions, const Silenced& silenced, const std::wstring& from, const std::wstring& to) {
    bool any = false;
    for (const Session& s : sessions) {
        const Record* r = RecordOf(s.instance);
        if (!s.active || s.device != from || !r || (!Owed(r->volume) && !Owed(r->muted))) continue;
        Record there = *r;
        for (std::wstring* id : {&there.identifier, &there.instance}) id->replace(0, id->find(L'|'), to);
        // One that has been there keeps what it had there.
        if (std::any_of(sessions.begin(), sessions.end(), [&](const Session& other) { return other.identifier == there.identifier; })) continue;
        std::erase_if(records_, [&](const Record& other) { return other.comes && other.instance == there.instance; });
        TakeAlong(s, silenced, &there);
        there.device.clear();
        there.moved = false;
        there.comes = true;
        if (!Owed(there.volume) && !Owed(there.muted)) continue;
        records_.push_back(std::move(there));
        any = true;
    }
    return any;
}

bool SceneApps::Expects() const {
    return std::any_of(records_.begin(), records_.end(), [](const Record& r) { return r.comes; });
}

void SceneApps::ExpectNobody() {
    std::erase_if(records_, [](const Record& r) { return r.comes; });
}

// Makes a record of what `s` has on one device the record of the same program on another, where it has the same. The volume
// and the mute, whatever of it is the scene's: that is what the program is recognised by. But whether a mute that SoundHUD
// has made for a while comes along as one, or as somebody's, is not told here.
void SceneApps::TakeAlong(const Session& s, const Silenced& silenced, Record* r) {
    const auto before = [](const auto& held, auto is) { return held && !held->theirs && Same(is, held->set) ? held->before : is; };
    // The rules that keep volumes take what it comes with for somebody's wish, so what it had before has to be wanted anew.
    r->volume = Held<float>{before(r->volume, s.volume), s.volume, {}, false, true};
    if (s.muted && silenced(s)) r->muted.reset();
    else r->muted = Held<bool>{before(r->muted, s.muted), s.muted};
}

// Whether a session has on its device just what a scene has given to the same program on another one.
bool SceneApps::Along(const Record& other, const Session& s, bool muted) {
    const auto after = [](const std::wstring& id) { return std::wstring_view(id).substr(std::min(id.find(L'|'), id.size())); };
    const bool volume = other.volume && !other.volume->theirs, mute = other.muted && !other.muted->theirs;
    return (volume || mute) && other.identifier != s.identifier && after(other.identifier) == after(s.identifier) &&
           (!volume || Same(s.volume, other.volume->set)) && (!mute || muted == other.muted->set);
}

SceneApps::Record* SceneApps::RecordOf(const std::wstring& instance) {
    for (Record& r : records_)
        if (r.instance == instance) return &r;
    return nullptr;
}

SceneApps::Record& SceneApps::Keep(const Session& s) {
    if (Record* r = RecordOf(s.instance)) return *r;
    return records_.emplace_back(Record{s.identifier, s.instance, s.path, s.name, {}, {}, {}, false});
}

namespace {

// One thing about one session, its volume or its mute.
template <class T>
struct Thing {
    std::optional<Held<T>>& held;
    std::optional<T>& expected;  // what it is to be, as far as it has been seen to
    T is;
    std::optional<T> wanted;  // by the scene
    T start;                  // what it was without the scene, if there is no record of it
    std::optional<T> own;     // and what a rule of SoundHUD's holds it to as it starts
    bool& theirs;             // somebody has changed it for this program
    bool returned = false;    // a program that has started again, whose record this is
    bool unseen = false;      // nobody has been looking for a while: SoundHUD has started
    bool mayUndo = false;     // it has only just started
    bool tell = false;        // set it also where it is so already: whoever sets programs as they start is to know
    int &undone, &tries;
};

// What to set it to, if anything.
template <class T>
std::optional<T> Decide(Thing<T> t) {
    if (t.expected) {
        if (Same(t.is, *t.expected)) {
            if (t.held) t.held->last.reset();
            return std::nullopt;
        }
        if (t.held && t.held->last && Same(t.is, *t.held->last) && t.tries < SceneApps::kTimes) return ++t.tries, t.expected;  // not done yet
        if (t.mayUndo && !t.theirs && t.undone < SceneApps::kTimes) {
            // The program itself. Without the scene it would be this, unless a rule did the same as this.
            if (t.held && !t.returned) t.held->before = t.own.value_or(t.is);
            return ++t.undone, t.expected;
        }
        t.expected.reset();
        if (t.held) t.held->theirs = true;
        t.theirs = true;
        return std::nullopt;
    }
    if (t.held && t.held->theirs) return std::nullopt;
    const bool ours = t.held && (Same(t.is, t.held->set) || (t.held->last && Same(t.is, *t.held->last)));
    if (t.wanted) {
        if (t.held && !ours && t.unseen) {
            t.held->theirs = t.theirs = true;
            return std::nullopt;
        }
        if (t.theirs) {
            if (ours) t.expected = t.is;
            return std::nullopt;
        }
        const bool known = t.held && (ours || t.returned);
        t.held = Held<T>{known ? t.held->before : t.start, *t.wanted, {}, false, known && t.held->wished};
        t.expected = t.wanted;
        if (Same(t.is, *t.wanted) && !t.tell) return std::nullopt;
        t.held->last = t.is;
        return t.wanted;
    }
    if (!t.held) return std::nullopt;
    if (!ours || Same(t.is, t.held->before)) return t.held.reset(), std::nullopt;
    if (t.tries >= SceneApps::kTimes) return std::nullopt;  // the record stays, and the next start of SoundHUD tries again
    return ++t.tries, t.held->before;
}

// Whoever becomes quieter does so before anybody becomes louder; and one that does both, first becomes quieter.
int Turn(const Change& c, float now) { return c.volume ? (*c.volume < now ? 1 : 2) : *c.muted ? 0 : 3; }

}  // namespace

std::vector<Change> SceneApps::Look(const std::vector<Session>& sessions, const Silenced& silenced, const Around& around) {
    before_ = records_;
    thereBefore_ = there_;
    changing_.clear();
    forGood_.clear();

    std::set<std::wstring> live;
    for (const Session& s : sessions) live.insert(s.instance);
    const std::set<std::wstring> seen = seen_.value_or(live);
    seen_ = live;
    std::erase_if(there_, [&](const auto& t) { return !live.count(t.first); });

    // A program that has started again: what is on record for the one before is on record for it, since Windows has given
    // it the volume and the mute of that one.
    std::set<std::wstring> returned;
    for (const Session& s : sessions) {
        if (RecordOf(s.instance)) continue;
        for (Record& r : records_)
            if (r.identifier == s.identifier && !live.count(r.instance)) {
                r.instance = s.instance;
                if (!r.comes) returned.insert(s.instance);
                break;
            }
    }
    // One that was expected here has come. With anything else than it had it is not the scene's.
    for (const Session& s : sessions) {
        Record* r = RecordOf(s.instance);
        if (!r || !std::exchange(r->comes, false)) continue;
        const bool same = Same(s.volume, r->volume->set) && (!r->muted || MutedBySomebody(s, silenced) == r->muted->set);
        Log(L"scenes: %ls (%u) has come to %ls with %ls", s.name.c_str(), s.pid, s.device.c_str(), same ? L"what a scene has given it" : L"something else");
        if (!same) r->volume.reset(), r->muted.reset();
        else if (around.startsAt) r->volume->before = around.startsAt(s).value_or(r->volume->before);
    }
    std::erase_if(records_, [](const Record& r) { return !r.volume && !r.muted; });

    const std::set<std::wstring> onOutput = KeysOn(sessions, around.output);
    const auto wanted = [&](const Session& s) -> const SoundScene::App* {
        if (!on_) return nullptr;
        const auto app = wanted_.find(KeyOf(s));
        return app != wanted_.end() && Counts(s, around.output, onOutput) ? &app->second : nullptr;
    };
    // Several sessions of one program keep their volumes as they are among themselves; and it is muted when all are.
    std::map<std::pair<std::wstring, std::wstring>, float> loudest;
    std::map<std::wstring, bool> silent;
    for (const Session& s : sessions) {
        if (!wanted(s)) continue;
        const std::wstring key = KeyOf(s);
        if (const auto t = there_.find(s.instance); t == there_.end() || !t->second.volume) {
            float& most = loudest[{key, s.device}];
            most = std::max(most, s.volume);
        }
        const bool muted = MutedBySomebody(s, silenced);
        const auto [at, isNew] = silent.emplace(key, muted);
        if (!isNew) at->second = at->second && muted;
    }

    std::vector<std::pair<int, Change>> changes;
    for (const Session& s : sessions) {
        const std::wstring key = KeyOf(s);
        if (key.empty()) continue;
        const SoundScene::App* app = wanted(s);
        Record* r = RecordOf(s.instance);
        // It may come up with what a scene has given the program on another device.
        std::optional<Record> along;
        if (around.carries && !r && !seen.count(s.instance))
            for (const Record& other : records_)
                if (!along && Along(other, s, MutedBySomebody(s, silenced))) along = other;
        if (!app && !r && !along) continue;
        if (r && std::exchange(r->moved, false)) {
            // As if it had that before the scene had got to it.
            if (r->volume) r->volume->last = s.volume;
            if (r->muted) r->muted->last = MutedBySomebody(s, silenced);
        }
        const auto [at, isNew] = there_.try_emplace(s.instance);
        There& there = at->second;
        const bool appears = isNew && on_ && !seen.count(s.instance);
        if (isNew) there.since = around.now;
        if (appears) {
            there.young = !around.moving || !around.moving->count(s.pid);
            if (around.startsAt) there.own = around.startsAt(s);
        }
        // A second session that starts beside one that the scene has changed was given the same by Windows.
        float startVolume = s.volume;
        bool startMuted = MutedBySomebody(s, silenced);
        if (!r) {
            startVolume = there.own.value_or(s.volume);
            for (const Record& other : records_) {
                if (other.identifier != s.identifier) continue;
                if (other.volume && (Same(startVolume, other.volume->set) || Same(s.volume, other.volume->set))) startVolume = other.volume->before;
                if (other.muted && startMuted == other.muted->set) startMuted = other.muted->before;
            }
            r = &Keep(s);
            if (along) {
                TakeAlong(s, silenced, &*along);
                r->volume = along->volume, r->muted = along->muted;
                r->volume->before = there.own.value_or(r->volume->before);
            }
        }
        Theirs& theirs = theirs_[key];
        const bool mayUndo = there.young && around.now - there.since < kStarts;
        there.back |= returned.count(s.instance) != 0;
        const bool back = there.back;

        std::optional<float> volume;
        if (app && app->volume) {
            const float most = loudest[{key, s.device}];
            volume = most > kNothing ? *app->volume * s.volume / most : *app->volume;
        }
        if (const std::optional<float> to = Decide<float>({r->volume, there.volume, s.volume, volume, startVolume, there.own, theirs.volume,
                                                           back, loaded_, mayUndo, appears, there.undone, there.tries})) {
            if (!volume && r->volume && r->volume->wished) forGood_.insert(s.instance);
            changes.emplace_back(Turn({.volume = to}, s.volume), Change{s.instance, {}, to});
        }

        const bool forAWhile = s.muted && silenced(s);
        if (forAWhile) there.muted.reset();
        std::optional<bool> muted;
        if (app && app->muted) muted = *app->muted || (MutedBySomebody(s, silenced) && !silent[key]);
        if (const std::optional<bool> to = Decide<bool>({r->muted, there.muted, MutedBySomebody(s, silenced), muted, startMuted, {}, theirs.muted,
                                                         back, loaded_, mayUndo, false, there.undone, there.triesToMute})) {
            if (*to ? forAWhile : around.solo) {
                there.muted.reset();  // asked for again with each list, until it can be done
                there.triesToMute = 0;
            } else {
                changes.emplace_back(Turn({.muted = to}, 0), Change{s.instance, to, {}});
            }
        }
    }

    std::erase_if(theirs_, [](const auto& t) { return !t.second.volume && !t.second.muted; });
    // Once something else has been set under an identifier, that is what Windows gives the next process, and what was on
    // record for one that is gone is settled.
    std::set<std::wstring> settled;
    for (const Session& s : sessions)
        if (const Record* r = RecordOf(s.instance); !r || (!r->volume && !r->muted)) settled.insert(s.identifier);
    std::erase_if(records_, [&](const Record& r) {
        if (!r.volume && !r.muted) return true;
        if (live.count(r.instance)) return false;
        return settled.count(r.identifier) || (!on_ && !Owed(r.volume) && !Owed(r.muted));
    });
    first_ = loaded_ = false;

    std::stable_sort(changes.begin(), changes.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Change> out;
    for (auto& [turn, change] : changes) {
        changing_.insert(change.instance);
        out.push_back(std::move(change));
    }
    return out;
}

void SceneApps::TakeBack() {
    for (const std::wstring& instance : changing_) {
        std::erase_if(records_, [&](const Record& r) { return r.instance == instance; });
        for (const Record& r : before_)
            if (r.instance == instance) records_.push_back(r);
        there_.erase(instance);
        if (const auto t = thereBefore_.find(instance); t != thereBefore_.end()) there_.insert(*t);
    }
    changing_.clear();
}

void SceneApps::Save(json::Value* to) const {
    if (!records_.empty()) {
        json::Value list = json::Value::Array();
        for (const Record& r : records_) {
            json::Value v = json::Value::Object();
            v.Set(L"name", r.name);
            v.Set(L"path", r.path);
            v.Set(L"session", r.identifier);
            v.Set(L"instance", r.instance);
            if (!r.device.empty()) v.Set(L"device", r.device);
            if (r.moved) v.Set(L"moved", true);
            if (r.comes) v.Set(L"comes", true);
            if (r.volume) Put(&v.At(L"volume"), *r.volume);
            if (r.muted) Put(&v.At(L"muted"), *r.muted);
            list.Append(std::move(v));
        }
        to->Set(L"apps", std::move(list));
    }
    if (!theirs_.empty()) {
        json::Value list = json::Value::Array();
        for (const auto& [key, theirs] : theirs_) {
            json::Value v = json::Value::Object();
            v.Set(L"app", key);
            if (theirs.volume) v.Set(L"volume", true);
            if (theirs.muted) v.Set(L"muted", true);
            list.Append(std::move(v));
        }
        to->Set(L"changedByHand", std::move(list));
    }
}

void SceneApps::Load(const json::Value& from, const std::function<bool(const std::wstring&)>& exists) {
    records_.clear();
    for (const json::Value& v : from[L"apps"].Items()) {
        Record r{v[L"session"].AsString(), v[L"instance"].AsString(), v[L"path"].AsString(), v[L"name"].AsString(),
                 Get<float>(v[L"volume"]), Get<bool>(v[L"muted"]), v[L"device"].AsString(), v[L"moved"].AsBool(), v[L"comes"].AsBool()};
        r.comes = r.comes && r.volume;
        if (r.identifier.empty() || (!r.path.empty() && !exists(r.path)) || (!r.volume && !r.muted)) continue;
        records_.push_back(std::move(r));
    }
    for (const json::Value& v : from[L"changedByHand"].Items())
        if (const std::wstring key = v[L"app"].AsString(); !key.empty()) theirs_[key] = {v[L"volume"].AsBool(), v[L"muted"].AsBool()};
    loaded_ = true;
}

}  // namespace soundhud
