#include <windows.h>

#include <cmath>
#include <fstream>
#include <iterator>
#include <random>
#include <set>

#include "check.h"
#include "fake_sessions.h"
#include "features/ab.h"
#include "features/mute.h"
#include "features/silencer.h"
#include "features/solo.h"
#include "posted.h"
#include "rules_at.h"

using namespace soundhud;

namespace {

// A has the music and the player, B the chat and the call. The game and the mail are in neither.
constexpr wchar_t kMusic[] = L"C:\\music.exe", kPlayer[] = L"C:\\player.exe", kChat[] = L"C:\\chat.exe", kCall[] = L"C:\\call.exe",
                  kGame[] = L"C:\\game.exe", kMail[] = L"C:\\mail.exe";
enum : DWORD { Music = 1, Player, Chat, Call, Game, Mail };
const HWND kWindow = reinterpret_cast<HWND>(0x1234);

// A SoundHUD with Solo, A/B and Mute app in it, and files of its own. Kill and Restart are a crash and the next start;
// leaving the scope is an orderly exit.
struct AbBench {
    explicit AbBench(bool groups = true) {
        wchar_t dir[MAX_PATH], file[MAX_PATH];
        GetTempPathW(MAX_PATH, dir);
        GetTempFileNameW(dir, L"mxb", 0, file);
        path = file;
        DeleteFileW(file);
        if (groups) {
            AbGroups made;
            for (const wchar_t* app : {kMusic, kPlayer}) made.Put(App(app), AbGroup::A);
            for (const wchar_t* app : {kChat, kCall}) made.Put(App(app), AbGroup::B);
            made.Write(&settings.Section(L"ab"));
        }
        sessions->beforeApply = [this](const std::vector<audio::Change>& changes) { Check(changes); };
        Restart();
    }
    ~AbBench() {
        actions.reset();
        CannotWrite(false);
        DeleteFileW(path.c_str());
        DeleteFileW((path + L".bak").c_str());
    }
    static AbApp App(const std::wstring& app) { return {app.substr(app.find_last_of(L'\\') + 1), app}; }

    void Restart() {
        actions.reset();
        state = std::make_unique<Store>();
        state->Load(path);
        services = std::make_unique<Services>(Services{settings, *state, notices, shell});
        services->sectorsChanged = [this] { ++sectorsChanged; };
        actions = std::make_unique<Actions>();
        auto silencer = std::make_shared<Silencer>(*services, sessions, [](const std::wstring&) { return true; });
        solo = RegisterSolo(*actions, silencer);
        ab = RegisterAb(*services, *actions, sessions, silencer);
        RegisterMute(*services, *actions, sessions);
        sessions->Pump();
    }
    // The process is gone from one moment to the next: nothing it would do on exit happens.
    void Kill() {
        const bool was = sessions->dead;
        sessions->dead = true;
        const std::string file = File();
        actions.reset();
        std::ofstream(path, std::ios::binary) << file;
        sessions->dead = was;
    }
    void Everybody() {
        sessions->Play(kMusic, Music);
        sessions->Play(kPlayer, Player);
        sessions->Play(kChat, Chat);
        sessions->Play(kCall, Call);
        sessions->Play(kGame, Game);
        sessions->Play(kMail, Mail);
    }
    void Switch(AbGroup group) {
        ab->SwitchTo(group, kWindow);
        sessions->Pump();
    }
    void TurnOff() {
        ab->TurnOff(kWindow);
        sessions->Pump();
    }
    // The sector is run with this process in front, or with none.
    void Sector(const wchar_t* id, DWORD front = 0) {
        sessions->front = {};
        for (const audio::Session& s : sessions->world)
            if (front && s.pid == front) sessions->front = {s.pid, s.path, s.name};
        actions->Find(id)->Run(kWindow);
        sessions->Pump();
    }
    void Solo(DWORD front) { Sector(L"solo", front); }
    void ByHand(DWORD pid, bool muted) {
        sessions->MuteByHand(pid, muted);
        sessions->Pump();
    }
    void Quit(DWORD pid) {
        sessions->Quit(pid);
        sessions->Pump();
    }
    void Play(const wchar_t* app, DWORD pid) {
        sessions->Play(app, pid);
        sessions->Pump();
    }

    std::set<DWORD> Heard() const {
        std::set<DWORD> out;
        for (const audio::Session& s : sessions->world)
            if (!s.muted) out.insert(s.pid);
        return out;
    }
    const audio::Session& Of(DWORD pid) const {
        for (const audio::Session& s : sessions->world)
            if (s.pid == pid) return s;
        static const audio::Session none;
        return none;
    }

    // Before anything is changed: there is something in the file about whoever it is. And while the changes are carried
    // out, one after the other, nobody of the one group is heard together with the other.
    void Check(const std::vector<audio::Change>& changes) {
        ++applies;
        const std::optional<json::Value> saved = json::Parse(File());
        std::vector<audio::Session> world = sessions->world;
        for (const audio::Change& c : changes) {
            if (!c.muted) continue;  // a volume, of somebody else
            for (audio::Session& s : world) {
                if (s.instance != c.instance) continue;
                bool recorded = false;
                if (saved)
                    for (const wchar_t* list : {L"muted", L"unmuted"})
                        for (const json::Value& v : (*saved)[L"solo"][list].Items()) recorded |= v[L"session"].AsString() == s.identifier;
                CHECK(recorded);
                s.muted = *c.muted;
            }
            bool heard[2] = {};
            for (const audio::Session& s : world)
                if (const std::optional<AbGroup> g = ab->Groups().Of(s.program); g && !s.muted) heard[static_cast<size_t>(*g)] = true;
            if (heard[0] && heard[1]) ++bothHeard;
        }
    }
    std::string File() const {
        std::ifstream f(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(f), {}};
    }
    bool OwesNothing() const { return File().find("\"session\"") == std::string::npos; }
    bool Idle() const { return OwesNothing() && sessions->Subscribers() == 0 && sessions->ends.empty(); }
    const ui::Notice& Last() const { return notices.shown.back(); }
    // The store cannot write its temporary file.
    void CannotWrite(bool so) {
        if (so) CreateDirectoryW((path + L".tmp").c_str(), nullptr);
        else RemoveDirectoryW((path + L".tmp").c_str());
    }

    std::wstring path;
    int applies = 0, bothHeard = 0, sectorsChanged = 0;
    Store settings;
    std::unique_ptr<Store> state;
    FakeNotices notices;
    FakeShell shell;
    std::unique_ptr<Services> services;
    std::shared_ptr<FakeSessions> sessions = std::make_shared<FakeSessions>();
    std::shared_ptr<SoloStatus> solo;
    std::shared_ptr<AbStatus> ab;
    std::unique_ptr<Actions> actions;
};

using Who = std::set<DWORD>;

}  // namespace

// ---------------------------------------------------------------- the groups

TEST(AbGroupsAreKeptInTheSettings) {
    AbGroups g;
    CHECK(g.Empty() && !g.Complete() && !g.Of(L"c:\\music.exe"));
    CHECK(g.Put({L"Music", L"C:\\Music.exe"}, AbGroup::A) && !g.Complete());
    CHECK(!g.Put({L"Music", L"C:\\Music.exe"}, AbGroup::A));  // it is there already
    CHECK(g.Put({L"System sounds", L"", true}, AbGroup::B) && g.Complete());
    CHECK(g.Of(L"c:\\music.exe") == AbGroup::A && g.Of(L"system") == AbGroup::B && !g.Of(L"c:\\chat.exe"));

    json::Value ab = json::Value::Object();
    ab.Set(L"hotkey", L"Win+Shift+X");
    g.Write(&ab);
    CHECK(ab[L"hotkey"].AsString() == L"Win+Shift+X");
    CHECK(ab[L"a"].Items().size() == 1 && ab[L"a"].Items()[0][L"name"].AsString() == L"Music" &&
          ab[L"a"].Items()[0][L"path"].AsString() == L"C:\\Music.exe");
    CHECK(ab[L"b"].Items()[0][L"system"].AsBool() && !ab[L"b"].Items()[0].Find(L"path"));
    CHECK(AbGroups::Read(ab) == g);

    CHECK(g.Put({L"Music", L"C:\\Music.exe"}, AbGroup::B) && g.Apps(AbGroup::A).empty() && g.Apps(AbGroup::B).size() == 2);
    CHECK(g.Put({L"Music", L"C:\\Music.exe"}, std::nullopt) && g.Apps(AbGroup::B).size() == 1);
    CHECK(!g.Put({L"Music", L"C:\\Music.exe"}, std::nullopt));
}

// Many programs update themselves into a folder named after the version.
TEST(AbKnowsAProgramAgainAfterAnUpdate) {
    AbGroups g;
    g.Put({L"Chat", L"C:\\Users\\x\\Chat\\app-1.0.9\\Chat.exe"}, AbGroup::B);
    CHECK(g.Of(L"c:\\users\\x\\chat\\app-1.0.10\\chat.exe") == AbGroup::B);
    CHECK(g.Put({L"Chat", L"C:\\Users\\x\\Chat\\app-1.0.10\\Chat.exe"}, std::nullopt) && g.Empty());
}

TEST(AbGroupsThatMakeNoSenseAreLeftOut) {
    const std::optional<json::Value> ab = json::Parse(
        R"({"a": [1, {"name": "x"}, {"path": "pid:12"}, {"name": "Music", "path": "C:\\music.exe"}, {"path": "C:\\MUSIC.exe"}],
            "b": [{"path": "c:\\music.exe"}, {"path": "C:\\chat.exe"}]})");
    const AbGroups g = AbGroups::Read(*ab);
    CHECK(g.Apps(AbGroup::A).size() == 1 && g.Apps(AbGroup::B).size() == 1);
    CHECK(g.Of(kMusic) == AbGroup::A && g.Of(kChat) == AbGroup::B);
    CHECK(AbGroups::Read(*json::Parse(R"({"a": "no", "b": {}})")).Empty() && AbGroups::Read(json::Value()).Empty());
    // A process whose file nobody may know cannot be known again.
    audio::Program p;
    p.key = p.path = L"pid:12";
    CHECK(!CanBeInAGroup(AppOf(p)));
}

// ---------------------------------------------------------------- what is heard

// The table at the top of solo_rules.h, and every way from one cell to the other. In both groups and outside there is
// somebody whom the user had muted: in the group that is on they are heard, and in the end they are silent again.
TEST(AbAndSoloEveryWayFromEachToEach) {
    enum Cell { Nothing, SoloOnly, AOnly, BOnly, AWithSolo, BWithSolo, Count };
    const Who asTheyAre{Music, Chat, Game};
    const Who heard[Count] = {asTheyAre, {Game}, {Music, Player, Game}, {Chat, Call, Game}, {Music, Player}, {Chat, Call}};
    for (int from = 0; from < Count; ++from) {
        for (int to = 0; to < Count; ++to) {
            AbBench b;
            b.Everybody();
            for (const DWORD pid : {Player, Call, Mail}) b.sessions->MuteByHand(pid, true);
            const auto go = [&](int cell) {
                const bool a = cell == AOnly || cell == AWithSolo, solo = cell == SoloOnly || cell == AWithSolo || cell == BWithSolo;
                const std::optional<AbGroup> group = cell <= SoloOnly ? std::nullopt : std::optional(a ? AbGroup::A : AbGroup::B);
                if (b.solo->On() && !solo) b.Solo(Game);
                if (group) b.Switch(*group);
                else b.TurnOff();
                // For the game where there is no A/B, and for the group where there is; whoever of it is in front.
                if (cell == SoloOnly) b.solo->Start(kGame, kWindow), b.sessions->Pump();
                else if (solo && !b.solo->On()) b.Solo(a ? Player : Chat);
                CHECK(b.solo->On() == solo && b.ab->Active() == group);
            };
            go(from);
            CHECK(b.Heard() == heard[from]);
            go(to);
            CHECK(b.Heard() == heard[to]);
            go(from);
            CHECK(b.Heard() == heard[from]);
            go(Nothing);
            CHECK(b.Heard() == asTheyAre && b.Idle());
        }
    }
}

TEST(AbSwitchesInOneGoAndNeverLetsBothBeHeard) {
    AbBench b;
    b.Everybody();
    b.sessions->MuteByHand(Player, true);
    b.sessions->MuteByHand(Call, true);
    b.Switch(AbGroup::A);
    b.bothHeard = 0;
    for (int i = 0; i < 20; ++i) {
        const int before = b.applies;
        b.Switch(i % 2 ? AbGroup::A : AbGroup::B);
        CHECK(b.applies == before + 1);
        CHECK(b.Heard() == (i % 2 ? Who{Music, Player, Game, Mail} : Who{Chat, Call, Game, Mail}));
    }
    CHECK(b.bothHeard == 0);
}

// Nothing has to be found out or written down first: everything is asked for before SwitchTo returns, and the file says
// already how everybody was.
TEST(AbSwitchesWithoutWaiting) {
    AbBench b;
    b.Everybody();
    b.sessions->MuteByHand(Call, true);
    b.Switch(AbGroup::A);
    const int reads = b.sessions->reads;
    const std::string file = b.File();
    b.CannotWrite(true);
    for (const AbGroup group : {AbGroup::B, AbGroup::A, AbGroup::B}) b.ab->SwitchTo(group, kWindow);  // faster than it is carried out
    b.sessions->Pump();
    CHECK(b.Heard() == (Who{Chat, Call, Game, Mail}) && b.sessions->reads == reads && b.File() == file);
    CHECK(b.ab->Active() == AbGroup::B && b.Last().title == L"chat.exe、call.exe");
    b.CannotWrite(false);
    b.TurnOff();
    CHECK(b.Heard() == (Who{Music, Player, Chat, Game, Mail}) && b.Idle());
}

// ---------------------------------------------------------------- what people do meanwhile

TEST(AbLeavesAloneWhatSomebodyUnmutesUntilTheNextSwitch) {
    AbBench b;
    b.Everybody();
    b.sessions->MuteByHand(Call, true);  // long before A/B
    b.Switch(AbGroup::A);
    b.ByHand(Chat, false);
    b.ByHand(Call, false);
    CHECK(b.Heard() == (Who{Music, Player, Chat, Call, Game, Mail}));
    CHECK(!b.solo->Silenced(b.Of(Chat)));
    // It opens another session, which is heard as well.
    b.sessions->Play(kChat, Chat, L"headset");
    b.sessions->Pump();
    CHECK(!b.sessions->world.back().muted);
    // Solo comes and goes: while it is on only the group is heard, and then it is as before.
    b.Solo(Music);
    CHECK(b.Heard() == (Who{Music, Player}));
    b.Solo(Music);
    CHECK(b.Heard() == (Who{Music, Player, Chat, Call, Game, Mail}));
    b.Switch(AbGroup::B);
    b.Switch(AbGroup::A);
    CHECK(b.Heard() == (Who{Music, Player, Game, Mail}));
    b.TurnOff();
    // They wanted to hear the call, so the old mute is over.
    CHECK(b.Heard() == (Who{Music, Player, Chat, Call, Game, Mail}) && b.Idle());
}

TEST(AbLeavesAloneWhatSomebodyMutesUntilTheNextSwitch) {
    for (const bool over : {false, true}) {
        AbBench b;
        b.Everybody();
        b.sessions->MuteByHand(Player, true);
        b.Switch(AbGroup::A);
        b.ByHand(Music, true);
        b.ByHand(Player, true);
        CHECK(b.Heard() == (Who{Game, Mail}));
        CHECK(!b.solo->Silenced(b.Of(Music)));  // that is not SoundHUD's doing
        // It starts again, and stays muted: Windows gives it what they chose.
        b.Quit(Music);
        b.Play(kMusic, 21);
        CHECK(b.sessions->Muted(21) && b.ab->Active());
        b.Solo(Player);
        b.Solo(Player);
        CHECK(b.Heard() == (Who{Game, Mail}));
        if (over) {
            b.Switch(AbGroup::B);
            b.Switch(AbGroup::A);
            CHECK(b.Heard() == (Who{21, Player, Game, Mail}));
        }
        b.TurnOff();
        // Once A/B has gone over, the mutes of the groups are A/B's again and go with it. Before that they are theirs.
        if (over) CHECK(b.Heard() == (Who{21, Chat, Call, Game, Mail}));
        else CHECK(b.Heard() == (Who{Chat, Call, Game, Mail}));
        CHECK(b.Idle());
    }
}

// Muted by hand, and then SoundHUD is killed: it is still their mute.
TEST(AbAfterACrashLeavesWhatSomebodyHasMutedMuted) {
    AbBench b;
    b.Everybody();
    b.sessions->Play(kMusic, 11);  // a second window
    b.Switch(AbGroup::A);
    b.ByHand(Music, true);
    b.Kill();
    b.Restart();
    CHECK(b.Heard() == (Who{11, Player, Chat, Call, Game, Mail}) && b.Idle());
}

TEST(MuteAppUnderAbIsForNow) {
    AbBench b;
    b.Everybody();
    b.Switch(AbGroup::A);
    // For an app of the silent group the sector says Unmute, and that is what it does.
    b.sessions->front = {Chat, kChat, L"Chat"};
    SectorAction& mute = *b.actions->Find(L"mute.foreground");
    mute.Describe(kWindow);
    b.sessions->Pump();
    CHECK(mute.Describe(kWindow).on);
    b.Sector(L"mute.foreground", Chat);
    CHECK(b.Heard() == (Who{Music, Player, Chat, Game, Mail}) && b.Last().text == L"已取消静音");
    b.Sector(L"mute.foreground", Music);
    CHECK(b.Heard() == (Who{Player, Chat, Game, Mail}));
    b.Switch(AbGroup::B);
    CHECK(b.Heard() == (Who{Chat, Call, Game, Mail}));
    b.Switch(AbGroup::A);
    CHECK(b.Heard() == (Who{Music, Player, Game, Mail}));
}

// ---------------------------------------------------------------- with Solo

TEST(SoloUnderAbIsForTheGroupAndGoesWithIt) {
    AbBench b;
    b.Everybody();
    b.Switch(AbGroup::A);
    b.Solo(Player);
    CHECK(b.Heard() == (Who{Music, Player}) && b.solo->On());
    CHECK(b.Last().title == L"music.exe、player.exe" && b.Last().text == L"Solo" && b.Last().iconText == kSoloIcon && b.Last().iconPath.empty());
    for (const DWORD pid : {Music, Player}) CHECK(b.solo->Heard(b.Of(pid)));
    for (const DWORD pid : {Chat, Call, Game, Mail}) CHECK(!b.solo->Heard(b.Of(pid)) && b.solo->Silenced(b.Of(pid)));
    b.Switch(AbGroup::B);
    CHECK(b.Heard() == (Who{Chat, Call}) && b.solo->On() && b.solo->Target().pid == Chat);
    CHECK(b.Last().iconText == L"B" && b.Last().text == L"Solo");
    b.Solo(Game);  // ends it from anywhere
    CHECK(!b.solo->On() && b.ab->Active() == AbGroup::B && b.Heard() == (Who{Chat, Call, Game, Mail}));
    b.TurnOff();
    CHECK(b.Idle());
}

TEST(SoloForSomebodyOutsideIsForThatOneUntilTheNextSwitch) {
    AbBench b;
    b.Everybody();
    b.Switch(AbGroup::A);
    b.Solo(Game);
    CHECK(b.Heard() == Who{Game} && b.solo->Target().pid == Game && b.ab->Active() == AbGroup::A);
    b.Switch(AbGroup::B);
    CHECK(b.Heard() == (Who{Chat, Call}) && b.solo->On());
    // Nobody waits for the game any more.
    b.Quit(Game);
    CHECK(b.solo->On() && b.ab->Active());
    b.Solo(Chat);
    b.Solo(Mail);
    b.Quit(Mail);
    CHECK(!b.solo->On() && b.ab->Active() == AbGroup::B && b.Heard() == (Who{Chat, Call}));
}

// Whoever presses Solo for an app that A/B keeps silent wants to hear that one.
TEST(SoloForSomebodyInTheSilentGroupGoesOverToIt) {
    for (const bool fromTheWheel : {true, false}) {
        AbBench b;
        b.Everybody();
        b.Switch(AbGroup::A);
        if (fromTheWheel) b.Solo(Call);
        else b.solo->Start(kCall, kWindow), b.sessions->Pump();
        CHECK(b.ab->Active() == AbGroup::B && b.solo->On() && b.Heard() == (Who{Chat, Call}));
        b.solo->End(kWindow);
        b.sessions->Pump();
        CHECK(b.ab->Active() == AbGroup::B && b.Heard() == (Who{Chat, Call, Game, Mail}));
    }
}

TEST(AbThatIsTurnedOnUnderSoloTakesItOver) {
    AbBench b;
    b.Everybody();
    b.Solo(Game);
    b.Switch(AbGroup::B);
    CHECK(b.solo->On() && b.Heard() == (Who{Chat, Call}) && b.solo->Heard(b.Of(Call)));
    b.Solo(Game);
    CHECK(!b.solo->On() && b.Heard() == (Who{Chat, Call, Game, Mail}));
}

// Solo stays on for whoever is heard, so that nothing changes for who listens: not for those outside, who stay silent, and
// not for an app that its user had muted before A/B either. Giving that mute back at once would leave nobody at all.
TEST(SoloForAGroupOutlastsAb) {
    AbBench b;
    b.Everybody();
    b.sessions->MuteByHand(Call, true);
    b.Switch(AbGroup::B);
    b.Solo(Chat);
    b.Quit(Chat);
    CHECK(b.Heard() == Who{Call});
    b.TurnOff();
    CHECK(!b.ab->Active() && b.solo->On() && b.Heard() == Who{Call} && !b.OwesNothing());
    // One of the group comes back, and somebody new: the one is heard.
    b.Play(kChat, 31);
    b.Play(L"C:\\new.exe", 32);
    CHECK(b.Heard() == (Who{Call, 31}));
    b.Solo(Game);
    CHECK(!b.solo->On() && b.Heard() == (Who{Music, Player, 31, 32, Game, Mail}) && b.Idle());
}

TEST(SoloThatOutlastsAbEndsWithTheLastOfTheGroup) {
    AbBench b;
    b.Everybody();
    b.Switch(AbGroup::B);
    b.Solo(Chat);
    b.TurnOff();
    b.Quit(Chat);
    CHECK(b.solo->On() && b.Heard() == Who{Call});
    b.Quit(Call);
    CHECK(!b.solo->On() && b.Heard() == (Who{Music, Player, Game, Mail}) && b.Last().text == L"已退出，Solo 已关闭");
}

// ---------------------------------------------------------------- who comes and goes

TEST(AbMutesWhoStartsInTheSilentGroup) {
    AbBench b;
    b.sessions->Play(kMusic, Music);
    b.Switch(AbGroup::A);
    b.Play(kChat, Chat);
    b.Play(kGame, Game);
    b.Play(kPlayer, Player);
    CHECK(b.Heard() == (Who{Music, Player, Game}) && b.solo->Silenced(b.Of(Chat)));
    // It plays again, with the mute that Windows remembers, and goes over with its group.
    b.Quit(Chat);
    b.Play(kChat, 13);
    CHECK(b.sessions->Muted(13) && b.solo->Silenced(b.Of(13)));
    b.Switch(AbGroup::B);
    CHECK(b.Heard() == (Who{13, Game}));
    b.TurnOff();
    CHECK(b.Heard() == (Who{Music, Player, 13, Game}) && b.Idle());
}

// Who is not running when A/B ends gets back how it was when it plays again, in both directions, also from the next SoundHUD.
TEST(AbPutsBackWhoIsNotRunningWhenTheyPlayAgain) {
    for (const bool killed : {false, true}) {
        AbBench b;
        b.Everybody();
        b.sessions->MuteByHand(Call, true);
        b.Switch(AbGroup::B);
        b.Quit(Call);   // heard, and was muted
        b.Quit(Music);  // silent, and was not
        if (killed) {
            b.Kill();
        } else {
            b.TurnOff();
            CHECK(b.Heard() == (Who{Player, Chat, Game, Mail}) && !b.OwesNothing() && b.sessions->Subscribers() == 1);
        }
        b.Restart();
        CHECK(b.Heard() == (Who{Player, Chat, Game, Mail}));
        b.Play(kCall, 14);
        b.Play(kMusic, 11);
        CHECK(b.sessions->Muted(14) && !b.sessions->Muted(11));
        CHECK(b.Idle());
    }
}

TEST(AbEndsWhenTheLastOfTheGroupThatIsHeardExits) {
    AbBench b;
    b.Everybody();
    b.Switch(AbGroup::A);
    b.Quit(Chat);
    b.Quit(Call);  // the silent ones may all go
    CHECK(b.ab->Active() == AbGroup::A);
    b.Play(kChat, 13);
    b.Quit(Music);
    CHECK(b.ab->Active() == AbGroup::A);
    b.Quit(Player);
    CHECK(!b.ab->Active() && b.Heard() == (Who{13, Game, Mail}));
    CHECK(b.Last().title == L"player.exe" && b.Last().text == L"已退出，A/B 已关闭");

    // With Solo for the group both end.
    b.Play(kMusic, 21);
    b.Switch(AbGroup::A);
    b.Solo(21);
    b.Quit(21);
    CHECK(!b.ab->Active() && !b.solo->On() && b.Heard() == (Who{13, Game, Mail}));
    // The call has not played since it was muted.
    b.Play(kCall, 14);
    CHECK(!b.sessions->Muted(14) && b.Idle());
}

// A player has no session between two songs, but it still runs.
TEST(AbStaysOnWhileTheGroupRunsWithoutASession) {
    AbBench b;
    b.Everybody();
    b.Quit(Player);
    b.Switch(AbGroup::A);
    std::erase_if(b.sessions->world, [](const audio::Session& s) { return s.pid == Music; });
    b.sessions->Pump();
    CHECK(b.ab->Active() == AbGroup::A && b.Heard() == (Who{Game, Mail}));
    b.sessions->Play(kMusic, Music, L"headset");
    b.sessions->Pump();
    CHECK(b.ab->Active() && b.Heard() == (Who{Music, Game, Mail}));
    b.Quit(Music);
    CHECK(!b.ab->Active());
}

TEST(AbDoesNotGoOverToAGroupOfWhichNobodyUsesAudio) {
    AbBench b;
    b.sessions->Play(kMusic, Music);
    b.sessions->Play(kGame, Game);
    b.Switch(AbGroup::B);
    CHECK(!b.ab->Active() && b.sessions->applies == 0 && b.Idle() && b.ab->Next() == AbGroup::B);
    CHECK(b.Last().title == L"chat.exe、call.exe" && b.Last().text == L"未使用音频" && b.Last().iconText == L"B" &&
          b.Last().tone == ui::Notice::Tone::Quiet);
    b.Switch(AbGroup::A);
    b.Switch(AbGroup::B);
    CHECK(b.ab->Active() == AbGroup::A && b.Heard() == (Who{Music, Game}) && b.Last().text == L"未使用音频");
}

// The system sounds never exit.
TEST(AbWithTheSystemSounds) {
    AbBench b;
    b.ab->Put({L"System sounds", L"", true}, AbGroup::B);
    b.sessions->Play(kMusic, Music);
    b.sessions->PlaySystemSounds();
    b.Switch(AbGroup::A);
    CHECK(b.Heard() == Who{Music});
    b.Switch(AbGroup::B);
    CHECK(b.Heard() == Who{0});
    b.TurnOff();
    CHECK(b.Heard() == (Who{0, Music}) && b.Idle());
}

// ---------------------------------------------------------------- the groups are changed

TEST(AbGroupsCanBeChangedWhileItIsOn) {
    AbBench b;
    b.Everybody();
    b.sessions->MuteByHand(Player, true);
    b.Switch(AbGroup::A);
    b.ab->Put(b.App(kGame), AbGroup::B);  // silent at once
    b.sessions->Pump();
    CHECK(b.Heard() == (Who{Music, Player, Mail}));
    b.ab->Put(b.App(kGame), std::nullopt);
    b.sessions->Pump();
    CHECK(b.Heard() == (Who{Music, Player, Game, Mail}));
    b.ab->Put(b.App(kChat), AbGroup::A);
    b.ab->Put(b.App(kPlayer), std::nullopt);  // muted by its user before A/B, and not in it any more
    b.sessions->Pump();
    CHECK(b.Heard() == (Who{Music, Chat, Game, Mail}));
    CHECK(AbGroups::Read(b.settings.Root()[L"ab"]) == b.ab->Groups());
    b.Solo(Chat);
    CHECK(b.Heard() == (Who{Music, Chat}));
    b.Solo(Chat);
    // The last one that is heard goes over to the other group: nobody is left.
    b.Quit(Chat);
    b.ab->Put(b.App(kMusic), AbGroup::B);
    b.sessions->Pump();
    CHECK(!b.ab->Active() && b.Heard() == (Who{Music, Call, Game, Mail}));
}

TEST(AbEndsWhenAGroupIsEmpty) {
    AbBench b;
    b.Everybody();
    b.Switch(AbGroup::A);
    b.ab->Put(b.App(kChat), std::nullopt);
    CHECK(b.ab->Active());
    b.ab->Put(b.App(kCall), std::nullopt);
    b.sessions->Pump();
    CHECK(!b.ab->Active() && b.Heard() == (Who{Music, Player, Chat, Call, Game, Mail}) && b.Idle());
    CHECK(b.Last().title == L"A/B" && b.Last().text == L"已关闭");
}

// ---------------------------------------------------------------- nothing is lost

TEST(AbDoesNotStartWhenItCannotBeRecorded) {
    AbBench b;
    b.Everybody();
    b.CannotWrite(true);
    b.Switch(AbGroup::A);
    CHECK(!b.ab->Active() && b.sessions->applies == 0 && b.Last().text == L"切换失败" && b.Last().tone == ui::Notice::Tone::Quiet);
    CHECK(b.ab->Next() == AbGroup::A);
    b.CannotWrite(false);
    b.Switch(AbGroup::A);
    CHECK(b.ab->Active() == AbGroup::A && b.Heard() == (Who{Music, Player, Game, Mail}));
}

// Who comes while the disk is full is as Windows has them: heard in the silent group, and silent in the other one if their
// user had muted them. Going over is refused, because they could not be put back.
TEST(AbLeavesAloneWhoCannotBeRecorded) {
    AbBench b;
    b.Everybody();
    b.Quit(Player);
    b.Quit(Call);
    b.sessions->remembered[L"speakers|" + std::wstring(kPlayer)] = true;
    b.Switch(AbGroup::A);
    b.CannotWrite(true);
    b.Play(kPlayer, 12);
    b.Play(kCall, 14);
    CHECK(b.Heard() == (Who{Music, 14, Game, Mail}));
    b.Switch(AbGroup::B);
    CHECK(b.ab->Active() == AbGroup::A && b.Last().text == L"切换失败" && b.Heard() == (Who{Music, 14, Game, Mail}));
    b.Kill();
    b.Restart();
    CHECK(b.Heard() == (Who{Music, Chat, 14, Game, Mail}));
    b.CannotWrite(false);
    b.Switch(AbGroup::A);
    CHECK(b.Heard() == (Who{Music, 12, Game, Mail}));
    b.TurnOff();
    CHECK(b.Heard() == (Who{Music, Chat, 14, Game, Mail}) && b.Idle());
}

// Killed after each step there is, also between the file and the sound.
TEST(AbIsPutBackAfterACrashAtAnyMoment) {
    for (const bool beforeTheSound : {false, true}) {
        for (int steps = 1; steps <= 7; ++steps) {
            AbBench b;
            b.Everybody();
            for (const DWORD pid : {Player, Call, Mail}) b.sessions->MuteByHand(pid, true);
            const std::function<void()> all[] = {
                [&] { b.ab->SwitchTo(AbGroup::A, kWindow); }, [&] { b.ab->SwitchTo(AbGroup::B, kWindow); },
                [&] { b.solo->Start(kChat, kWindow); },       [&] { b.ab->SwitchTo(AbGroup::A, kWindow); },
                [&] { b.solo->Start(kGame, kWindow); },       [&] { b.solo->End(kWindow); },
                [&] { b.ab->TurnOff(kWindow); },
            };
            for (int i = 0; i < steps; ++i) {
                all[i]();
                if (!beforeTheSound || i + 1 < steps) b.sessions->Pump();
            }
            b.Kill();
            b.Restart();
            CHECK(b.Heard() == (Who{Music, Chat, Game}) && b.OwesNothing() && !b.ab->Active() && !b.solo->On());
            CHECK(b.sessions->Subscribers() == 0);
        }
    }
}

TEST(ExitingSoundHUDEndsAb) {
    const auto level = [] {
        DWORD now = 0, flags = 0;
        return GetProcessShutdownParameters(&now, &flags) ? now : 0;
    };
    AbBench b;
    b.Everybody();
    for (const DWORD pid : {Player, Call}) b.sessions->MuteByHand(pid, true);
    const DWORD others = level();
    b.Switch(AbGroup::B);
    CHECK(level() > others);  // when Windows logs off, SoundHUD comes before whom it has changed
    b.Solo(Chat);
    b.Solo(Chat);
    CHECK(level() > others);
    b.actions.reset();  // without another Pump: nothing comes back to the UI thread any more
    CHECK(b.Heard() == (Who{Music, Chat, Game, Mail}) && b.OwesNothing() && level() == others && !b.ab->Active());
}

TEST(ExitingUnderAbWhileTheAudioServiceHangsLeavesTheRecord) {
    AbBench b;
    b.Everybody();
    b.sessions->MuteByHand(Call, true);
    b.Switch(AbGroup::B);
    b.sessions->dead = true;
    b.actions.reset();
    CHECK(b.Heard() == (Who{Chat, Call, Game, Mail}) && !b.OwesNothing());
    b.sessions->dead = false;
    b.Restart();
    CHECK(b.Heard() == (Who{Music, Player, Chat, Game, Mail}) && b.OwesNothing());
}

// What SoundHUD has written before there was A/B, word for word.
TEST(AbReadsTheRecordsOfAnOlderVersion) {
    AbBench b;
    b.Everybody();
    b.sessions->Play(kMusic, 11);
    for (const DWORD pid : {static_cast<DWORD>(Music), 11ul, static_cast<DWORD>(Chat)}) b.sessions->MuteByHand(pid, true);
    b.Kill();
    std::ofstream(b.path, std::ios::binary)
        << R"({"solo": {"muted": [{"name": "music.exe", "path": "C:\\music.exe", "session": "speakers|C:\\music.exe", "instance": "speakers|C:\\music.exe|1"},
                                  {"name": "chat.exe", "path": "C:\\chat.exe", "session": "speakers|C:\\chat.exe", "instance": "speakers|C:\\chat.exe|9"}],
                        "left": [{"session": "speakers|C:\\music.exe", "instance": "speakers|C:\\music.exe|11"}]}})";
    b.Restart();
    CHECK(b.Heard() == (Who{Music, Player, Chat, Call, Game, Mail}) && b.sessions->world.back().muted && b.OwesNothing());
}

// Two windows of one app, of which its user had muted one.
TEST(AbTellsTwoWindowsOfOneAppApart) {
    for (const bool mutedFirst : {true, false}) {
        AbBench b;
        b.Everybody();
        b.sessions->Play(kMusic, 11);
        b.sessions->MuteByHand(mutedFirst ? Music : 11, true);
        const Who before = b.Heard();
        for (const AbGroup group : {AbGroup::A, AbGroup::B, AbGroup::A, AbGroup::B}) {
            b.Switch(group);
            CHECK(b.sessions->Muted(Music) == (group == AbGroup::B) && b.sessions->Muted(11) == (group == AbGroup::B));
        }
        b.TurnOff();
        CHECK(b.Heard() == before && b.Idle());
        b.Switch(AbGroup::A);
        b.TurnOff();
        CHECK(b.Heard() == before && b.Idle());
    }
}

// A runtime plays for several apps, so Windows has their mutes under one name. One is in a group, and the others are
// nobody's business.
TEST(AbLeavesAloneAnAppThatSharesItsExecutable) {
    constexpr wchar_t kRuntime[] = L"C:\\webview.exe";
    AbBench b;
    b.Everybody();
    const auto helper = [&](DWORD pid, DWORD owner, const wchar_t* app) {
        audio::Session& s = b.sessions->Play(kRuntime, pid);
        s.owner = owner;
        s.helperOf = {owner};
        s.ownerPath = s.program = app;
    };
    helper(41, Music, kMusic);
    helper(42, Game, kGame);
    helper(43, Mail, kMail);
    b.sessions->MuteByHand(41, true);
    b.sessions->MuteByHand(43, true);
    const Who before = b.Heard();
    for (const AbGroup group : {AbGroup::A, AbGroup::B, AbGroup::A}) {
        b.Switch(group);
        CHECK(b.sessions->Muted(41) == (group == AbGroup::B) && !b.sessions->Muted(42) && b.sessions->Muted(43));
    }
    b.TurnOff();
    CHECK(b.Heard() == before && b.Idle());
}

// Programs come and go for days: what is kept of them does not grow.
TEST(AbKeepsNoRecordsOfThoseWhoAreGone) {
    AbBench b;
    b.Everybody();
    b.sessions->MuteByHand(Call, true);
    b.Switch(AbGroup::A);
    const size_t before = b.File().size();
    for (DWORD i = 0; i < 40; ++i) {
        b.Quit(i ? 1000 + i - 1 : Chat);
        b.Play(kChat, 1000 + i);
        b.Quit(i ? 2000 + i - 1 : Player);
        b.Play(kPlayer, 2000 + i);
    }
    CHECK(b.File().size() < before + 100);
    b.TurnOff();
    CHECK(b.Heard() == (Who{Music, 2039, 1039, Game, Mail}) && b.Idle());
}

// Anything in any order. Beside it is a world without SoundHUD, in which the same programs come and go: whenever both Solo
// and A/B are over, the two are the same, and nothing is owed any more but to those who are not running.
TEST(AbLeavesNoTraceWhateverHappens) {
    for (unsigned seed = 1; seed <= 60; ++seed) {
        std::mt19937 random(seed);
        AbBench b;
        FakeSessions without;
        const wchar_t* const apps[] = {kMusic, kPlayer, kChat, kCall, kGame, kMail};
        const int failures = check::Failures();
        DWORD pid = 100;
        std::map<std::wstring, DWORD> running;
        const auto play = [&](const std::wstring& app) {
            const wchar_t* device = random() % 3 ? L"speakers" : L"headset";
            running[app] = ++pid;
            b.sessions->Play(app, pid, device);
            without.Play(app, pid, device);
        };
        const auto quit = [&](const std::wstring& app) {
            without.Quit(running[app]);
            b.sessions->Quit(running[app]);
            running.erase(app);
        };
        const auto same = [&] {
            for (size_t i = 0; i < without.world.size(); ++i) CHECK(b.sessions->world[i].muted == without.world[i].muted);
        };
        for (const wchar_t* app : apps) play(app);
        for (const wchar_t* app : apps)
            if (random() % 3 == 0) b.sessions->MuteByHand(running[app], true), without.MuteByHand(running[app], true);
        for (int step = 0; step < 60; ++step) {
            const std::wstring app = apps[random() % std::size(apps)];
            switch (random() % 9) {
                case 0:
                case 1: b.ab->SwitchTo(b.ab->Next(), kWindow); break;
                case 2: b.ab->TurnOff(kWindow); break;
                case 3: b.solo->Start(app, kWindow); break;
                case 4: b.solo->End(kWindow); break;
                case 5:
                    if (running.count(app)) quit(app);
                    break;
                case 6:
                    if (!running.count(app)) play(app);
                    break;
                case 7:
                    b.ab->Put(b.App(app), random() % 3 == 0 ? std::nullopt : std::optional(random() % 2 ? AbGroup::A : AbGroup::B));
                    break;
                case 8:
                    if (random() % 3 == 0) {
                        b.Kill();
                        b.Restart();
                    }
                    break;
            }
            if (random() % 4 == 0) continue;  // the next one comes before this one has been carried out
            b.sessions->Pump();
            // The table.
            const std::optional<AbGroup> active = b.ab->Active();
            for (const audio::Session& s : b.sessions->world) {
                const std::optional<AbGroup> group = b.ab->Groups().Of(s.program);
                if (b.solo->On()) CHECK(b.solo->Heard(s) ? !(active && group == active) || !s.muted : s.muted);
                else if (active && group) CHECK(s.muted == (group != active));
            }
        }
        b.sessions->Pump();
        b.solo->End(kWindow);
        b.ab->TurnOff(kWindow);
        b.sessions->Pump();
        same();
        // And who is not running: they play again.
        for (const wchar_t* app : apps)
            for (const wchar_t* device : {L"speakers", L"headset"}) {
                ++pid;
                b.sessions->Play(app, pid, device);
                without.Play(app, pid, device);
            }
        b.sessions->Pump();
        same();
        CHECK(b.Idle());
        if (check::Failures() != failures) {
            std::printf("    with seed %u\n", seed);
            break;
        }
    }
}

// ---------------------------------------------------------------- the sector

TEST(AbSectorMakesTheGroupsAndThenSwitches) {
    AbBench b(false);
    b.Everybody();
    SectorAction& sector = *b.actions->Find(L"ab");
    b.sessions->front = {Music, kMusic, L"Music"};
    wheel::Item item = sector.Describe(kWindow);
    CHECK(item.label == L"加入 A" && item.detail.empty() && item.iconText == L"A/B" && !item.on);
    b.sessions->Pump();
    CHECK(b.sectorsChanged == 1 && sector.Describe(kWindow).detail == L"Music");
    sector.Run(kWindow);
    b.sessions->Pump();
    CHECK(b.Last().title == L"music.exe" && b.Last().text == L"已加入 A" && b.Last().iconPath == kMusic);
    CHECK(b.ab->Groups().Of(kMusic) == AbGroup::A && sector.Describe(nullptr).label == L"加入 B");
    sector.Run(kWindow);  // it is in A
    b.sessions->Pump();
    CHECK(b.Last().text == L"已在 A 中" && b.Last().tone == ui::Notice::Tone::Quiet && !b.ab->Groups().Complete());
    b.sessions->front = {};
    sector.Run(kWindow);
    b.sessions->Pump();
    CHECK(b.Last().text.empty() && b.Last().tone == ui::Notice::Tone::Quiet);
    b.sessions->front = {77, L"C:\\silent.exe", L"Silent"};
    sector.Run(kWindow);
    b.sessions->Pump();
    CHECK(b.Last().title == L"Silent" && b.Last().text == L"未使用音频" && !b.ab->Groups().Complete());
    b.Sector(L"ab", Chat);
    CHECK(b.ab->Groups().Complete() && !b.ab->Active());

    item = sector.Describe(kWindow);
    CHECK(item.label == L"切换到 B" && item.detail == L"chat.exe" && item.iconText == L"A/B" && !item.on);
    b.Sector(L"ab", Game);
    CHECK(b.ab->Active() == AbGroup::B && b.Last().title == L"chat.exe" && b.Last().iconText == L"B" && b.Last().text.empty());
    item = sector.Describe(kWindow);
    CHECK(item.label == L"切换到 A" && item.detail == L"music.exe" && item.iconText == L"B" && item.on);
    b.Sector(L"ab", Game);
    CHECK(b.ab->Active() == AbGroup::A);
    CHECK(b.sessions->Subscribers() == 1);
}

TEST(AbSectorIsTurnedOffWithTheMouseWheel) {
    AbBench b;
    b.Everybody();
    SectorAction& sector = *b.actions->Find(L"ab");
    wheel::Center center;
    CHECK(!sector.Scroll(1, &center));  // the notches are the volume's as long as A/B is off
    b.Switch(AbGroup::A);
    CHECK(!sector.Scroll(0, &center));
    for (const int way : {1, -1}) {
        CHECK(sector.Scroll(way, &center) && center.value == L"已关闭" && center.caption == L"A/B");
        CHECK(sector.Describe(kWindow).label == L"关闭 A/B");
        CHECK(sector.Scroll(-way, &center) && center.value == L"B" && center.caption == L"chat.exe +1");
        CHECK(sector.Describe(kWindow).label == L"切换到 B");
        sector.Dismiss();
        CHECK(!sector.Scroll(0, &center));
    }
    sector.Scroll(1, &center);
    b.Sector(L"ab");
    CHECK(!b.ab->Active() && b.Heard().size() == 6 && b.Idle() && b.Last().title == L"A/B" && b.Last().text == L"已关闭");
    // It goes on with the other one.
    CHECK(sector.Describe(kWindow).label == L"切换到 B");
}

TEST(AbPressedTwiceInAHurryIsBackWithTheFirst) {
    AbBench b;
    b.Everybody();
    SectorAction& sector = *b.actions->Find(L"ab");
    sector.Run(kWindow);
    sector.Run(kWindow);  // before there is a list
    b.sessions->Pump();
    CHECK(b.ab->Active() == AbGroup::A && b.Heard() == (Who{Music, Player, Game, Mail}));
    sector.Run(kWindow);
    sector.Run(kWindow);
    sector.Run(kWindow);
    b.sessions->Pump();
    CHECK(b.ab->Active() == AbGroup::B && b.Heard() == (Who{Chat, Call, Game, Mail}));
}

TEST(AbTellsWhoeverWatches) {
    AbBench b;
    b.Everybody();
    int told = 0;
    const auto watch = b.ab->Watch([&] { ++told; });
    b.Switch(AbGroup::A);
    const int once = told;
    CHECK(once >= 1);
    b.sessions->Tell();
    b.sessions->Pump();
    CHECK(told == once);
    b.ab->Put(b.App(kGame), AbGroup::A);
    CHECK(told == once + 1);
    const std::shared_ptr<AbStatus> status = b.ab;
    b.actions.reset();
    CHECK(!status->Active() && told == once + 2);
    status->SwitchTo(AbGroup::B, kWindow);  // nobody is there any more
    status->TurnOff(kWindow);
}

// Off, it is not there: nothing listens, waits or reads.
TEST(AbThatIsOffDoesNothing) {
    AbBench b;
    b.Everybody();
    b.sessions->Pump();
    CHECK(b.sessions->reads == 0 && b.Idle());
    b.ab->Put(b.App(kGame), AbGroup::A);
    CHECK(b.sessions->reads == 0 && b.Idle());
}

// The rules set volumes and no mutes: whoever comes into the silent group has the volume that is kept for it and is not
// heard, and has that volume when its group is.
TEST(AVolumeThatIsKeptComesToANewcomerOfTheSilentGroup) {
    UiThread ui;
    AbBench b;
    b.sessions->Play(kMusic, Music);
    b.sessions->Play(kChat, Chat);
    RulesAt rules(*b.services);
    rules.sessions = b.sessions;
    rules.Start().KeepAppVolumes(true);
    const auto run = [&](double seconds) {
        for (; seconds > 0; seconds -= 0.05) {
            HandlePosted();
            rules.system->Pass(0.05);
            b.sessions->Pump();
        }
    };
    run(10);
    rules.rules->ByHand()->Apply({{b.Of(Chat).instance, {}, 0.3f}});
    run(10);
    b.Switch(AbGroup::A);
    CHECK(b.Of(Chat).muted);
    const std::wstring chat = b.Of(Chat).identifier;
    b.Quit(Chat);
    run(10);
    b.sessions->volumes[chat] = 1.0f;  // what Windows would start it with
    b.Play(kChat, 20);
    CHECK(b.Of(20).muted);  // at once, whatever the rules are still waiting for
    run(10);
    CHECK(b.Of(20).muted && std::fabs(b.Of(20).volume - 0.3f) < 0.01f);
    b.Switch(AbGroup::B);
    CHECK(!b.Of(20).muted && std::fabs(b.Of(20).volume - 0.3f) < 0.01f);
    b.TurnOff();
    CHECK(b.Heard() == (Who{Music, 20}) && b.OwesNothing());
}
