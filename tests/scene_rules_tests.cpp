#include "features/scene_rules.h"

#include "check.h"
#include "core/language.h"
#include "fake_sessions.h"

using namespace soundhud;
using audio::Device;
using audio::DeviceList;

namespace {

json::Value Read(const char* text) {
    json::Failure failure;
    const std::optional<json::Value> v = json::Parse(text, &failure);
    CHECK(v.has_value());
    return v.value_or(json::Value());
}

const Silenced kNobody = [](const audio::Session&) { return false; };

const SceneIcon& Icon(const wchar_t* id) {
    for (const SceneIcon& i : SceneIcons())
        if (i.id == std::wstring(id)) return i;
    return SceneIcons().front();
}

constexpr char kWhole[] = R"([
  {"id": "game", "icon": "game",
   "output": {"device": "h", "name": "WH-1000XM5", "calls": "s"},
   "volume": {"device": "h", "name": "WH-1000XM5", "percent": 42.5},
   "input": {"device": "m", "name": "Realtek(R) Audio"},
   "microphone": "open",
   "apps": [{"name": "Music", "path": "C:\\music.exe", "volume": 30, "muted": false}, {"name": "System sounds", "system": true, "muted": true}]}
])";

DeviceList Two(const std::wstring& main, const std::wstring& calls = {}) {
    DeviceList list{{L"s", L"Speakers", L"Realtek(R) Audio"}, {L"h", L"Headphones", L"WH-1000XM5"}};
    for (Device& d : list)
        d.roles = (d.id == main ? audio::kConsole | audio::kMultimedia : 0u) | (d.id == (calls.empty() ? main : calls) ? audio::kCommunications : 0u);
    return list;
}
DeviceList Only(const std::wstring& id) {
    DeviceList list = Two(id);
    std::erase_if(list, [&](const Device& d) { return d.id != id; });
    return list;
}

}  // namespace

TEST(ASceneIsReadFromSettings) {
    const SpeakingIn english(Language::English);
    const std::vector<SoundScene> all = ReadScenes(Read(kWhole));
    CHECK(all.size() == 1);
    const SoundScene& s = all[0];
    CHECK(s.id == L"game" && s.icon == &Icon(L"game") && s.Label() == L"Game" && s.Glyph() == 0xE7FC);
    CHECK(s.output && s.output->device.id == L"h" && s.output->device.name == L"WH-1000XM5" && s.output->calls == L"s");
    CHECK(s.volume && s.volume->device.id == L"h" && s.volume->volume == 0.425f);
    CHECK(s.input && s.input->device.id == L"m" && s.input->calls.empty());
    CHECK(s.muted == false);
    CHECK(s.apps && s.apps->size() == 2);
    CHECK((*s.apps)[0].path == L"C:\\music.exe" && (*s.apps)[0].volume == 0.3f && (*s.apps)[0].muted == false);
    CHECK((*s.apps)[1].system && !(*s.apps)[1].volume && (*s.apps)[1].muted == true);
}

// People write in settings.json. What makes no sense is as if it were not there, and nothing else is lost over it.
TEST(WhatMakesNoSenseInASceneIsLeftOut) {
    const SpeakingIn english(Language::English);
    const std::vector<SoundScene> all = ReadScenes(Read(R"([
      {"icon": "Game", "output": "headphones", "volume": 40, "input": 3, "microphone": "off", "apps": {"C:\\a.exe": 3}},
      {"icon": "game", "output": {"device": "h"}, "volume": 40},
      "night", 7, null, {}, {"icon": "party"},
      {"icon": "party", "name": "Friday", "volume": {"device": "h", "percent": 140}, "microphone": "muted",
       "apps": [{"path": "C:\\a.exe", "volume": -3}, {"path": "C:\\b.exe", "volume": "loud", "muted": true}, {"volume": 3}, 5, {"path": "C:\\c.exe", "volume": 0}]},
      {"id": "game", "name": "Second game"}
    ])"));
    CHECK(all.size() == 4);
    // The icon is found whatever its case. Nothing else of the first one makes sense; a volume is always that of a device.
    CHECK(all[0].id == L"game" && all[0].Label() == L"Game");
    for (const ScenePart part : kSceneParts) CHECK(!all[0].Has(part));
    // A bare number is of the output device of the scene. Two scenes do not share an id.
    CHECK(all[1].id == L"game-2" && all[1].place == 1 && all[1].volume && all[1].volume->device.id == L"h" && all[1].volume->volume == 0.4f);
    CHECK(all[1].volume->device.name == L"h");
    CHECK(all[2].id == L"scene" && all[2].place == 7 && !all[2].icon && all[2].Label() == L"Friday" && all[2].Glyph() == kScenesGlyph);
    CHECK(!all[2].volume && all[2].muted == true);
    CHECK(all[2].apps && all[2].apps->size() == 2);
    CHECK((*all[2].apps)[0].path == L"C:\\b.exe" && !(*all[2].apps)[0].volume && (*all[2].apps)[0].muted == true);
    CHECK((*all[2].apps)[1].volume == 0.0f);
    CHECK(all[3].id == L"game-3" && all[3].Label() == L"Second game");

    CHECK(ReadScenes(Read("{}")).empty() && ReadScenes(Read("3")).empty() && ReadScenes({}).empty());
    // One scene, and not in a list.
    const std::vector<SoundScene> one = ReadScenes(Read(R"({"icon": "music", "microphone": "muted"})"));
    CHECK(one.size() == 1 && one[0].id == L"music" && one[0].muted == true);
}

TEST(ChangingASceneLeavesEverythingElseInSettingsAsItIs) {
    const SpeakingIn english(Language::English);
    const json::Value all = Read(R"([
      "a note of mine",
      {"icon": "game", "microphone": "silent", "why": "for Friday", "volume": {"device": "h", "name": "X", "percent": 10, "why": "ears"},
       "apps": [{"path": "C:\\gone.exe", "volume": 5}, {"path": "C:\\a.exe", "volume": 20, "why": "loud"}, {"volume": "?"}]},
      {"icon": "game"}
    ])");
    const SoundScene game = ReadScenes(all)[0];
    SoundScene now;
    now.volume = SoundScene::Volume{{L"s", L"Realtek(R) Audio"}, 0.333f};
    now.apps.emplace();
    now.apps->push_back({.name = L"A", .path = L"C:\\A.exe", .volume = 0.5f, .muted = true});
    now.apps->push_back({.name = L"B", .path = L"C:\\b.exe", .volume = 1.0f, .muted = false});

    json::Value after = SetScenePart(all, game, now, ScenePart::Volume);
    after = SetScenePart(after, game, now, ScenePart::Apps);
    CHECK(json::Dump(after.Items()[0]) == json::Dump(all.Items()[0]) && json::Dump(after.Items()[2]) == json::Dump(all.Items()[2]));
    const json::Value& item = after.Items()[1];
    CHECK(item[L"microphone"].AsString() == L"silent" && item[L"why"].AsString() == L"for Friday");
    CHECK(item[L"volume"][L"device"].AsString() == L"s" && item[L"volume"][L"percent"].AsNumber() == 33.3 && item[L"volume"][L"why"].AsString() == L"ears");
    // One that is not running has no volume to take: it keeps the one it has.
    const std::vector<json::Value>& apps = item[L"apps"].Items();
    CHECK(apps.size() == 4);
    CHECK(apps[0][L"path"].AsString() == L"C:\\gone.exe" && apps[0][L"volume"].AsNumber() == 5);
    CHECK(apps[1][L"volume"].AsNumber() == 50 && apps[1][L"muted"].AsBool() && apps[1][L"why"].AsString() == L"loud");
    CHECK(apps[2][L"volume"].AsString() == L"?" && apps[3][L"path"].AsString() == L"C:\\b.exe");

    // Without a part, that is gone and nothing else.
    after = SetScenePart(all, game, {}, ScenePart::Volume);
    CHECK(!after.Items()[1].Find(L"volume") && after.Items()[1][L"why"].AsString() == L"for Friday");

    // The icon. The id, which came from it, is written down now, for the wheel; two of one kind are told apart by a number.
    after = SetSceneIcon(all, game, Icon(L"night"));
    CHECK(after.Items()[1][L"icon"].AsString() == L"night" && after.Items()[1][L"id"].AsString() == L"game");
    const SoundScene second = ReadScenes(after)[1];
    after = SetSceneIcon(after, second, Icon(L"night"));
    CHECK(ReadScenes(after)[0].Label() == L"Night" && ReadScenes(after)[1].Label() == L"Night 2");

    CHECK(RemoveScene(all, 1).Items().size() == 2 && json::Dump(RemoveScene(all, 1).Items()[1]) == json::Dump(all.Items()[2]));
}

TEST(ANewSceneHasAnIdAndANameOfItsOwn) {
    const SpeakingIn english(Language::English);
    json::Value all = Read(kWhole);
    SoundScene s = NewScene(ReadScenes(all), Icon(L"music"));
    CHECK(s.id == L"music" && s.Label() == L"Music");
    s = NewScene(ReadScenes(all), Icon(L"game"));
    CHECK(s.id == L"game-2" && s.Label() == L"Game 2");
    s.output = ReadScenes(all)[0].output;
    s.volume = ReadScenes(all)[0].volume;
    s.input = ReadScenes(all)[0].input;
    s.muted = true;
    s.apps = ReadScenes(all)[0].apps;
    all = AddScene(all, s);
    s.place = 1;
    CHECK(ReadScenes(all).size() == 2 && ReadScenes(all)[1] == s);
    // As it is read, so it is written.
    CHECK(json::Dump(AddScene({}, ReadScenes(all)[0])) == json::Dump(Read(kWhole)));
    // The first that is free.
    all = RemoveScene(all, 0);
    CHECK(NewScene(ReadScenes(all), Icon(L"game")).Label() == L"Game" && NewScene(ReadScenes(all), Icon(L"game")).id == L"game");
}

TEST(ASceneIsWhatThereIsNow) {
    FakeSessions world;
    world.Play(L"C:\\Music\\music.exe", 1, L"h").volume = 0.3f;
    world.Play(L"C:\\Music\\music.exe", 1, L"s").volume = 0.9f;  // from another day
    world.Play(L"C:\\chat.exe", 2, L"h").muted = true;
    world.Play(L"C:\\chat.exe", 3, L"h").volume = 0.5f;
    world.Play(L"C:\\game.exe", 4, L"s").volume = 0.7f;  // sent to the speakers
    world.PlaySystemSounds(L"h").volume = 0.2f;
    Present now;
    now.outputs = Two(L"h", L"s");
    now.sounds.devices = {{L"s", 0.9f}, {L"h", 0.4f}};
    now.sessions.sessions = world.world;
    now.muted = false;
    SoundScene s = SceneOf(now, kNobody);
    CHECK(s.output && s.output->device.id == L"h" && s.output->device.name == L"WH-1000XM5" && s.output->calls == L"s");
    CHECK(s.volume && s.volume->device.id == L"h" && s.volume->volume == 0.4f);
    CHECK(!s.input);
    CHECK(s.apps && s.apps->size() == 4);
    CHECK((*s.apps)[0].volume == 0.3f && (*s.apps)[0].muted == false);
    CHECK((*s.apps)[1].volume == 1.0f && (*s.apps)[1].muted == false);  // one of two is not muted
    CHECK((*s.apps)[2].volume == 0.7f);
    CHECK((*s.apps)[3].system && (*s.apps)[3].path.empty() && (*s.apps)[3].volume == 0.2f);
    // A microphone that is open is nothing that a scene takes by itself.
    CHECK(!s.muted);
    AddMicrophone(now, &s);
    CHECK(s.muted == false);
    now.muted = true;
    CHECK(SceneOf(now, kNobody).muted == true);
}

// An update puts many programs into another folder.
TEST(AProgramIsKnownAcrossItsVersions) {
    const auto set = [](const wchar_t* inScene, const wchar_t* plays) {
        SceneApps apps;
        apps.Want(std::vector<SoundScene::App>{{.path = inScene, .volume = 0.3f}});
        FakeSessions fake;
        fake.Play(plays, 1);
        return apps.Look(fake.world, kNobody, {.output = L"speakers"}).size();
    };
    CHECK(set(L"C:\\Chat\\app-1.0.9163\\Chat.exe", L"C:\\chat\\app-1.0.9200\\chat.exe") == 1);
    CHECK(set(L"C:\\Game 2\\game.exe", L"C:\\Game 3\\game.exe") == 0);
    CHECK(set(L"C:\\a\\tool-1.2.exe", L"C:\\a\\tool-1.3.exe") == 0);
}

TEST(WhoHasChangedTheDefaultDevice) {
    {  // somebody has, and back
        DefaultKeeper k(L"h");
        k.Look(Two(L"h"), 0);
        CHECK(!k.ByHand());
        k.Look(Two(L"s"), 10);
        CHECK(k.ByHand());
        k.Look(Two(L"h"), 20);
        CHECK(!k.ByHand());
    }
    {  // it was pulled out
        DefaultKeeper k(L"h");
        k.Look(Only(L"s"), 10);
        CHECK(!k.ByHand());
        // And is back: whether Windows goes back to it or not is up to Windows.
        k.Look(Two(L"s"), 20);
        CHECK(!k.ByHand());
        // Now somebody chooses.
        DeviceList three = Two(L"s");
        for (Device& d : three) d.roles = 0;
        three.push_back({L"m", L"Display", L"Display", audio::DeviceForm::Display, audio::kAllRoles});
        k.Look(three, 30);
        CHECK(k.ByHand());
    }
    {  // the same, and Windows says first that another one is the default, and then that it has gone
        DefaultKeeper k(L"h");
        k.Look(Two(L"s"), 10);
        CHECK(k.ByHand());
        k.Look(Only(L"s"), 10.2);
        CHECK(!k.ByHand());
    }
    {  // somebody has chosen another, and pulls the first one out later
        DefaultKeeper k(L"h");
        k.Look(Two(L"s"), 10);
        k.Look(Only(L"s"), 60);
        CHECK(k.ByHand());
    }
    {  // none at all for a moment
        DefaultKeeper k(L"h");
        k.Look({}, 10);
        k.Look(Two(L"h"), 11);
        CHECK(!k.ByHand());
    }
}
