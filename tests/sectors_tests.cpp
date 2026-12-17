// What the sectors of the wheel can do, what can be done to a wheel, and what is written down of it.
#include "features/sectors.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>

#include "check.h"
#include "core/language.h"
#include "scenes_bench.h"

using namespace mixbar;

namespace {

// A settings.json of its own.
struct File {
    explicit File(const char* text = nullptr) {
        wchar_t folder[MAX_PATH] = L"", file[MAX_PATH] = L"";
        GetTempPathW(MAX_PATH, folder);
        GetTempFileNameW(folder, L"mxw", 0, file);
        path = file;
        if (text) std::ofstream(path, std::ios::binary) << text;
        else DeleteFileW(file);
        settings.Load(path);
    }
    ~File() {
        settings.Finish();
        DeleteFileW(path.c_str());
    }
    // In one line, as it is on the disk.
    std::string Text() {
        settings.Finish();
        std::ifstream in(path, std::ios::binary);
        std::stringstream all;
        all << in.rdbuf();
        const auto value = json::Parse(all.str());
        return value ? json::DumpLine(*value) : "";
    }
    std::wstring path;
    Store settings;
};

json::Value Read(const char* text) { return json::Parse(text).value_or(json::Value()); }

}  // namespace

// ---------------------------------------------------------------- what there is

TEST(SectorsEveryFunctionIsThereOnceWithANameAndASymbol) {
    const std::vector<WheelIds> expected{{L"output", L"input", L"mute.foreground", L"solo", L"ab", L"mute.timed", L"sleep.timer", L"scene"},
                                         {L"media.previous", L"media.play_pause", L"media.next"},
                                         {L"mic.mute", L"mic.test", L"memo"},
                                         {L"replay.save", L"record", L"who"},
                                         {L"overlay", L"widgets"}};
    CHECK(SectorGroups({}) == expected);
    for (const Language language : {Language::English, Language::Chinese}) {
        SpeakingIn speaking(language);
        std::map<std::wstring, int> names, signs;
        for (const WheelIds& group : SectorGroups({}))
            for (const std::wstring& id : group) {
                const wheel::Item item = PlainSector(id, {});
                CHECK(item.label != id && (item.glyph != 0) != !item.iconText.empty() && item.glyph != 0xE9CE && !item.on && item.detail.empty());
                ++names[item.label];
                ++signs[item.iconText.empty() ? std::wstring(1, item.glyph) : item.iconText];
            }
        // Mute app and Timed mute both have the crossed-out speaker.
        CHECK(names.size() == 19 && signs.size() == 18);
    }
    for (const std::wstring& id : DefaultSectors())
        CHECK(std::ranges::any_of(expected, [&](const WheelIds& g) { return std::ranges::find(g, id) != g.end(); }));
    CHECK(DefaultSectors().size() == kMostSectors);
}

TEST(SectorsOfSingleScenesHaveTheirNamesAndSymbols) {
    SpeakingIn english(Language::English);
    const json::Value settings = Read(R"({"scenes": [{"id": "night", "icon": "night"}, {"id": "x", "icon": "music", "name": "Party"}]})");
    const std::vector<WheelIds> groups = SectorGroups(settings);
    CHECK(groups.size() == 5 && groups[0].size() == 10 && groups[0][8] == L"scene.night" && groups[0][9] == L"scene.x");
    CHECK(PlainSector(L"scene.night", settings).label == L"Night" && PlainSector(L"scene.x", settings).label == L"Party");
    CHECK(PlainSector(L"scene.night", settings).glyph == Icon(L"night").glyph && PlainSector(L"scene.x", settings).glyph == Icon(L"music").glyph);
    // One that there is not, as any id that there is not.
    for (const wchar_t* id : {L"scene.gone", L"scene.", L"nonsense"})
        CHECK(PlainSector(id, settings).label == id && PlainSector(id, settings).glyph == 0xE9CE);
}

// ---------------------------------------------------------------- what can be done

TEST(SectorsTwoSwapAndTheOthersStay) {
    const WheelIds ids{L"a", L"b", L"c", L"d"};
    CHECK((Swapped(ids, 0, 2) == WheelIds{L"c", L"b", L"a", L"d"}));
    CHECK((Swapped(ids, 3, 1) == WheelIds{L"a", L"d", L"c", L"b"}));
    CHECK(Swapped(ids, 1, 1) == ids && Swapped(ids, 1, 4) == ids);
}

TEST(SectorsAnotherFunctionTakesThePlaceOrSwaps) {
    const WheelIds ids{L"a", L"b", L"c"};
    CHECK((WithFunction(ids, 1, L"x") == WheelIds{L"a", L"x", L"c"}));
    CHECK((WithFunction(ids, 0, L"c") == WheelIds{L"c", L"b", L"a"}));
    CHECK(WithFunction(ids, 1, L"b") == ids && WithFunction(ids, 3, L"x") == ids);
    // One that is there twice, because somebody has written it so, stays there twice until one of the two is changed.
    CHECK((WithFunction({L"a", L"b", L"a"}, 1, L"x") == WheelIds{L"a", L"x", L"a"}));
    CHECK((WithFunction({L"a", L"b", L"a"}, 2, L"x") == WheelIds{L"a", L"b", L"x"}));
}

TEST(SectorsOneMoreAndOneLess) {
    WheelIds ids{L"a", L"b"};
    CHECK(Without(ids, 0) == ids);  // two are the fewest
    ids = WithOneMore(ids, L"c");
    CHECK((ids == WheelIds{L"a", L"b", L"c"}) && WithOneMore(ids, L"a") == ids);
    CHECK((Without(ids, 1) == WheelIds{L"a", L"c"}) && Without(ids, 3) == ids);
    while (ids.size() < kMostSectors) ids = WithOneMore(ids, std::to_wstring(ids.size()));
    CHECK(WithOneMore(ids, L"more") == ids);
}

// ---------------------------------------------------------------- what is written down

TEST(SectorsTheFileHasThemWhileTheyAreNotTheDefault) {
    File f(R"({"language": "en"})");
    Sectors sectors(f.settings);
    CHECK(sectors.Ids() == DefaultSectors() && sectors.AreDefault());
    CHECK(f.Text() == R"({"language":"en"})");
    sectors.Set(Swapped(sectors.Ids(), 0, 2));
    CHECK(!sectors.AreDefault());
    CHECK(f.Text() == R"({"language":"en","wheel":{"sectors":["solo","media.play_pause","output","mute.foreground","widgets","replay.save","mic.mute","who"]}})");
    CHECK(ReadSectors(f.settings.Root()) == sectors.Ids());
    // By hand back to what Mixbar comes with: that is not worth a word in the file.
    sectors.Set(Swapped(sectors.Ids(), 0, 2));
    CHECK(sectors.AreDefault() && f.Text() == R"({"language":"en"})");
}

TEST(SectorsWhatElseIsInTheFileStays) {
    File f(R"({"wheel": {"later": 1, "sectors": ["who", "later.too", "who", "scene.gone"]}})");
    Sectors sectors(f.settings);
    CHECK((sectors.Ids() == WheelIds{L"who", L"later.too", L"who", L"scene.gone"}));
    sectors.Set(WithFunction(sectors.Ids(), 0, L"solo"));
    CHECK(f.Text() == R"({"wheel":{"later":1,"sectors":["solo","later.too","who","scene.gone"]}})");
    sectors.Reset();
    CHECK(f.Text() == R"({"wheel":{"later":1}})");
}

TEST(SectorsAFileWithoutSenseIsTheDefault) {
    for (const char* text : {R"({"wheel": {"sectors": []}})", R"({"wheel": {"sectors": [1, ""]}})", R"({"wheel": {"sectors": "who"}})", R"({"wheel": 3})"})
        CHECK(ReadSectors(Read(text)) == DefaultSectors());
    const WheelIds nine = ReadSectors(Read(R"({"wheel": {"sectors": ["1", "2", "3", "4", "5", "6", "7", "8", "9"]}})"));
    CHECK(nine.size() == kMostSectors && nine.back() == L"8");
}

TEST(SectorsAResetCanBeUndoneUntilSomethingElseChanges) {
    File f(R"({"wheel": {"sectors": ["who", "solo", "later"]}})");
    Sectors sectors(f.settings);
    const WheelIds mine = sectors.Ids();
    int told = 0;
    bool undo = false;
    auto watch = sectors.Watch([&] { ++told, undo = sectors.CanUndo(); });
    CHECK(!sectors.CanUndo());
    sectors.Undo();
    CHECK(told == 0 && sectors.Ids() == mine);
    sectors.Reset();
    CHECK(sectors.AreDefault() && told == 1 && undo);  // whoever is told can ask at once
    sectors.Reset();
    CHECK(told == 1 && sectors.CanUndo());  // there was nothing to do
    sectors.Undo();
    CHECK(sectors.Ids() == mine && told == 2 && !undo);
    CHECK(f.Text() == R"({"wheel":{"sectors":["who","solo","later"]}})");
    sectors.Reset();
    sectors.Set(Swapped(sectors.Ids(), 0, 1));
    CHECK(!sectors.CanUndo());
    sectors.Reset();
    sectors.Forget();
    sectors.Undo();
    CHECK(sectors.AreDefault());
    watch.reset();
    const int before = told;
    sectors.Set(mine);
    CHECK(told == before);
}

// ---------------------------------------------------------------- scenes

TEST(SectorsASceneMadeAfterTheStartRunsFromItsSector) {
    Bench b;
    const std::vector<SoundScene> before = b.scenes().All();
    b.scenes().Add(Icon(L"game"));
    b.at.Run();
    CHECK(b.at.Until([&] { return b.scenes().All().size() == before.size() + 1; }));
    const std::wstring id = b.scenes().All().back().id, sector = L"scene." + id;
    CHECK(SectorGroups(b.settings.Root()).front().back() == sector);
    SectorAction* action = b.at.actions.Find(sector);
    CHECK(action && action->Describe(kWindow).label == L"Game" && !action->Describe(kWindow).on);
    if (!action) return;
    action->Run(kWindow);
    b.at.Run();
    CHECK(b.scenes().On() == id && action->Describe(kWindow).on && b.at.actions.Find(sector) == action);
    // With another picture it has that one's name, and once it is gone there is no such sector.
    b.scenes().SetIcon(id, Icon(L"movie"));
    CHECK(DescribeSectors({sector}, b.settings.Root(), b.at.actions, kWindow)[0].label == L"Movie");
    b.scenes().Remove(id, kWindow);
    b.at.Run();
    CHECK(!b.at.actions.Find(sector));
    CHECK(DescribeSectors({sector}, b.settings.Root(), b.at.actions, kWindow)[0].label == sector);
}
