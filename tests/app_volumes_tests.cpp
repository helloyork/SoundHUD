// What programs are set to when they start: who wins in the first seconds, what is learnt later, and which programs are new.
#include <windows.h>

#include <cmath>
#include <string>

#include "check.h"
#include "fake_sessions.h"
#include "rules/app_volumes.h"
#include "rules/program_id.h"

using namespace soundhud;
using rules::AppVolumes;

namespace {

const std::wstring kPlayer = L"C:\\Programs\\Player\\player.exe", kGame = L"D:\\Games\\game.exe";

// The rules over sessions made up, as rules.cpp has them.
struct Bench {
    FakeSessions sessions;
    AppVolumes apps;
    double now = 100, again = 0;
    int news = 0, changes = 0;
    uint64_t tickets = 0;

    FakeSessions::Session& Start(const std::wstring& path, DWORD pid, const std::wstring& device = L"speakers") {
        FakeSessions::Session& s = sessions.Play(path, pid, device);
        // As Windows writes it.
        s.identifier = L"{" + device + L"}|\\Device\\HarddiskVolume3" + path.substr(2) + L"%b{00000000-0000-0000-0000-000000000000}";
        if (const auto v = sessions.volumes.find(s.identifier); v != sessions.volumes.end()) s.volume = v->second;
        s.instance = s.identifier + L"|1%b" + std::to_wstring(pid);
        Look();
        return sessions.world.back();
    }
    void Look() {
        FakeSessions::Listing list = sessions.List();
        list.applied = tickets;
        const AppVolumes::Step step = apps.Look(list, now);
        news += step.news;
        again = step.again > 0 ? now + step.again : 0;
        if (step.changes.empty()) return;
        apps.Asked(step, ++tickets);
        for (const audio::Change& c : step.changes) {
            ++changes;
            for (auto& s : sessions.world)
                if (s.instance == c.instance) sessions.volumes[s.identifier] = s.volume = *c.volume;
        }
        Look();
    }
    void Set(DWORD pid, float volume) {
        sessions.SetVolume(pid, volume);
        Look();
    }
    void Quit(DWORD pid) {
        sessions.Quit(pid);
        Look();
    }
    void Pass(double seconds) {
        const double end = now + seconds;
        while (again > 0 && again <= end) {
            now = again;
            Look();
        }
        now = end;
    }
    int Percent(DWORD pid) const { return static_cast<int>(std::lround(sessions.Volume(pid) * 100)); }
    // For Windows it is another program, as after an update that moved it.
    void ForgetInWindows() { sessions.volumes.clear(); }
};

}  // namespace

TEST(AProgramComesBackWithTheVolumeItWasSetTo) {
    Bench b;
    b.apps.Keep(true);
    b.Look();
    b.Start(kPlayer, 10);
    b.Pass(60);
    b.Set(10, 0.4f);
    b.Pass(3);
    CHECK(b.news == 1 && b.apps.kept.Size() == 1);
    b.Quit(10);
    b.ForgetInWindows();
    b.Start(kPlayer, 11);
    CHECK(b.Percent(11) == 40 && b.changes == 1);
}

TEST(WhatAProgramDoesInItsFirstSecondsIsUndone) {
    Bench b;
    b.apps.Keep(true);
    b.Look();
    b.Start(kPlayer, 10);
    b.Pass(60);
    b.Set(10, 0.4f);
    b.Pass(3);
    b.Quit(10);
    b.Start(kPlayer, 11);
    CHECK(b.Percent(11) == 40 && b.changes == 0);  // Windows knew it as well
    b.Pass(0.5);
    b.Set(11, 1.0f);  // and then the program has its own idea
    CHECK(b.Percent(11) == 40 && b.changes == 1);
    b.Pass(30);
    CHECK(b.Percent(11) == 40 && b.apps.kept.Size() == 1);
}

TEST(AProgramThatInsistsGetsItsWayAndTheWishIsKept) {
    Bench b;
    b.apps.Keep(true);
    b.Look();
    b.Start(kPlayer, 10);
    b.Pass(60);
    b.Set(10, 0.4f);
    b.Pass(3);
    b.Quit(10);
    b.Start(kPlayer, 11);
    for (int i = 0; i < 50; ++i) {
        b.Pass(0.02);
        b.Set(11, 1.0f);
    }
    CHECK(b.Percent(11) == 100 && b.changes == AppVolumes::kTimes);
    b.Pass(60);
    CHECK(b.again == 0);
    b.Quit(11);
    b.ForgetInWindows();
    b.Start(kPlayer, 12);
    CHECK(b.Percent(12) == 40);
}

TEST(WhatChangesLaterIsWantedOnceItHasStood) {
    Bench b;
    b.apps.Keep(true);
    b.Look();
    b.Start(kPlayer, 10);
    b.Pass(10);
    for (const float v : {0.9f, 0.7f, 0.5f, 0.3f}) {  // somebody is dragging it
        b.Set(10, v);
        b.Pass(0.1);
    }
    CHECK(b.news == 0);
    b.Pass(AppVolumes::kStands);
    CHECK(b.news == 1 && b.again == 0);
    // On its way out it goes back to 100 %.
    b.Set(10, 1.0f);
    b.Pass(0.5);
    b.Quit(10);
    b.ForgetInWindows();
    b.Start(kPlayer, 11);
    CHECK(b.Percent(11) == 30);
}

TEST(AHundredPercentIsAWishTooWhenSomebodySetIt) {
    Bench b;
    b.apps.Keep(true);
    b.sessions.volumes[L""] = 0;
    b.Look();
    b.Start(kPlayer, 10);
    b.Pass(10);
    CHECK(b.apps.kept.Size() == 0);  // nobody has asked for anything
    b.Set(10, 0.3f);
    b.Pass(3);
    b.Set(10, 1.0f);
    b.Pass(3);
    b.Quit(10);
    auto& s = b.Start(kPlayer, 11);
    b.Pass(1);
    b.Set(s.pid, 0.3f);  // the program turns itself down each time it starts
    CHECK(b.Percent(11) == 100);
}

TEST(WhatAProgramStartsWithAndKeepsIsWhatWindowsRemembersOfIt) {
    Bench b;
    b.apps.Keep(true);
    b.Look();
    const std::wstring id = L"{speakers}|\\Device\\HarddiskVolume3" + kPlayer.substr(2) + L"%b{00000000-0000-0000-0000-000000000000}";
    b.sessions.volumes[id] = 0.4f;  // somebody has set it to that long before there was this rule
    b.Start(kPlayer, 10);
    b.Pass(1);
    CHECK(b.apps.kept.Size() == 0);
    b.Pass(2);
    CHECK(b.news == 1 && b.apps.kept.Size() == 1 && b.changes == 0 && b.again == 0);
    b.Quit(10);
    b.ForgetInWindows();
    b.Start(kPlayer, 11);
    CHECK(b.Percent(11) == 40);
}

TEST(AProgramThatFadesInOrEndsAtOnceIsNotLearntFrom) {
    Bench b;
    b.apps.Keep(true);
    b.Look();
    const std::wstring id = L"{speakers}|\\Device\\HarddiskVolume3" + kPlayer.substr(2) + L"%b{00000000-0000-0000-0000-000000000000}";
    b.sessions.volumes[id] = 0.1f;
    b.Start(kPlayer, 10);
    for (int i = 2; i <= 10; ++i) {
        b.Pass(0.1);
        b.Set(10, static_cast<float>(i) / 10);
    }
    b.Pass(60);
    CHECK(b.Percent(10) == 100 && b.changes == 0);
    b.Quit(10);
    b.sessions.volumes[id] = 0.1f;
    b.Start(kPlayer, 11);
    b.Pass(1);
    b.Quit(11);
    b.Pass(60);
    CHECK(b.news == 0 && b.apps.kept.Size() == 0);
}

TEST(NothingIsEverBroughtBackToSilence) {
    Bench b;
    b.apps.Keep(true);
    b.Look();
    b.Start(kPlayer, 10);
    b.Pass(10);
    b.Set(10, 0.4f);
    b.Pass(3);
    b.Set(10, 0);  // faded out by the player itself, or turned down by somebody
    b.Pass(3);
    CHECK(b.apps.kept.Size() == 0);
    b.Quit(10);
    b.Start(kPlayer, 11);
    b.Pass(1);
    b.Set(11, 0.8f);
    CHECK(b.Percent(11) == 80 && b.changes == 0);
}

TEST(ProgramsThatAreThereAlreadyAreLearntAndLeftAlone) {
    Bench b;
    b.Start(kPlayer, 10);
    b.Set(10, 0.4f);
    b.Start(kGame, 20);
    b.apps.Keep(true);
    b.Look();
    CHECK(b.changes == 0 && b.apps.kept.Size() == 1);  // the game at 100 % says nothing
    // What was known before wins over what is found, and neither the sound nor the knowledge is touched.
    Bench c;
    c.Start(kPlayer, 10);
    c.Set(10, 1.0f);
    c.apps.Keep(true);
    c.apps.kept.Load(b.apps.kept.Save());
    c.Look();
    CHECK(c.changes == 0 && c.Percent(10) == 100);
    c.Quit(10);
    c.Start(L"C:\\Programs\\Other.exe", 5);
    c.Quit(5);
    CHECK(c.apps.kept.Size() == 1);
}

TEST(WhatIsSetInSoundHUDIsWantedAtOnceAlsoInTheFirstSeconds) {
    Bench b;
    b.apps.Keep(true);
    b.Look();
    auto& s = b.Start(kPlayer, 10);
    b.Pass(0.5);
    const std::vector<audio::Change> change{{.instance = s.instance, .volume = 0.6f}};
    CHECK(b.apps.ByHand(change, ++b.tickets, b.now));
    b.Set(10, 0.6f);
    CHECK(b.apps.kept.Size() == 1 && b.changes == 0);
    b.Pass(0.5);
    b.Set(10, 1.0f);  // the program, a moment later
    CHECK(b.Percent(10) == 60);
    b.Quit(10);
    b.ForgetInWindows();
    b.Start(kPlayer, 11);
    CHECK(b.Percent(11) == 60);
}

TEST(EveryDeviceHasItsOwnVolumes) {
    Bench b;
    b.apps.Keep(true);
    b.Look();
    b.Start(kPlayer, 10);
    b.Pass(10);
    b.Set(10, 0.4f);
    b.Pass(3);
    b.Quit(10);
    b.ForgetInWindows();
    b.Start(kPlayer, 11, L"headphones");
    CHECK(b.Percent(11) == 100);
    b.Pass(10);
    b.Set(11, 0.7f);
    b.Pass(3);
    b.Quit(11);
    b.ForgetInWindows();
    b.Start(kPlayer, 12);
    CHECK(b.Percent(12) == 40);
    // It goes over to the other device while it plays, as when headphones are plugged in.
    b.Quit(12);
    b.Start(kPlayer, 12, L"headphones");
    CHECK(b.Percent(12) == 70);
}

TEST(AnUpdateInAnotherFolderIsTheSameProgram) {
    Bench b;
    b.apps.Keep(true);
    b.Look();
    b.Start(L"C:\\Local\\Chat\\app-1.0.9012\\Chat.exe", 10);
    b.Pass(10);
    b.Set(10, 0.25f);
    b.Pass(3);
    b.Quit(10);
    b.Start(L"C:\\Local\\Chat\\app-1.0.10013\\Chat.exe", 11);
    CHECK(b.Percent(11) == 25);
}

TEST(SwitchedOffNothingIsKept) {
    Bench b;
    b.apps.Keep(true);
    b.Look();
    b.Start(kPlayer, 10);
    b.Pass(10);
    b.Set(10, 0.4f);
    b.Pass(3);
    b.apps.Keep(false);
    CHECK(b.apps.kept.Size() == 0 && !b.apps.On());
    b.Look();
    b.Set(10, 0.5f);
    b.Quit(10);
    b.ForgetInWindows();
    b.Start(kPlayer, 11);
    CHECK(b.Percent(11) == 100 && b.apps.kept.Size() == 0);
    // On again in the middle of a start: this one is there already.
    b.apps.Keep(true);
    b.Look();
    b.Set(11, 0.2f);
    b.Pass(3);
    CHECK(b.changes == 0 && b.apps.kept.Size() == 1);
}

// ---- new programs

TEST(ANewProgramStartsAtTheVolumeForNewOnes) {
    Bench b;
    b.Start(kPlayer, 10);
    b.apps.StartAt(30);
    b.Look();
    CHECK(b.Percent(10) == 100);  // it was there before
    b.Start(kGame, 20);
    CHECK(b.Percent(20) == 30 && b.changes == 1);
    b.Pass(0.2);
    b.Set(20, 1.0f);
    CHECK(b.Percent(20) == 30);
    // From then on it is like any other.
    b.Pass(60);
    b.Set(20, 1.0f);
    b.Pass(60);
    b.Quit(20);
    b.Start(kGame, 21);
    CHECK(b.Percent(21) == 100);
    b.Quit(10);
    b.Start(kPlayer, 11);
    CHECK(b.Percent(11) == 100);
}

TEST(AProgramThatWindowsHasAVolumeForIsNotNew) {
    Bench b;
    b.apps.StartAt(30);
    b.Look();
    b.sessions.volumes[L"{speakers}|\\Device\\HarddiskVolume3" + kGame.substr(2) + L"%b{00000000-0000-0000-0000-000000000000}"] = 0.8f;
    b.Start(kGame, 20);
    CHECK(b.Percent(20) == 80 && b.changes == 0);
}

TEST(AProgramThatWasHeardOnAnotherDeviceOrBeforeAnUpdateIsNotNew) {
    Bench b;
    b.apps.StartAt(30);
    b.Look();
    b.Start(L"C:\\Chat\\app-1.0.1\\Chat.exe", 10);
    CHECK(b.Percent(10) == 30);
    b.Quit(10);
    b.Start(L"C:\\Chat\\app-1.0.2\\Chat.exe", 11, L"headphones");
    CHECK(b.Percent(11) == 100);
}

TEST(BothRulesTogetherKeepWhatANewProgramWasGiven) {
    Bench b;
    b.apps.Keep(true);
    b.apps.StartAt(30);
    b.Look();
    b.Start(kGame, 20);
    b.Pass(10);
    b.Quit(20);
    b.Start(kGame, 21);
    b.Pass(1);
    b.Set(21, 1.0f);
    CHECK(b.Percent(21) == 30);
}

TEST(SystemSoundsAndProcessesWithoutAFileAreLeftAlone) {
    Bench b;
    b.apps.Keep(true);
    b.apps.StartAt(30);
    b.Look();
    b.sessions.PlaySystemSounds();
    b.sessions.Play(L"", 30);
    b.Look();
    b.Pass(10);
    b.Set(0, 0.5f);
    b.Set(30, 0.5f);
    b.Pass(10);
    CHECK(b.changes == 0 && b.news == 0);
}

// ---- what is remembered

TEST(TheLastTwoHundredVolumesAreKept) {
    rules::KeptVolumes kept;
    for (int i = 0; i < 250; ++i) CHECK(kept.Keep(L"app" + std::to_wstring(i), 0.5f));
    CHECK(kept.Size() == 200 && !kept.Find(L"app49") && kept.Find(L"app50") == 0.5f);
    kept.Keep(L"one more", 0.25f);  // app50 was asked for last, so app51 goes
    CHECK(kept.Find(L"app50") && !kept.Find(L"app51"));
    CHECK(!kept.Keep(L"one more", 0.25f) && kept.Keep(L"one more", 0.3f));
    rules::KeptVolumes again;
    again.Load(kept.Save());
    CHECK(again.Size() == 200 && again.Find(L"one more") == 0.3f);
    CHECK(again.Drop(L"one more") && !again.Drop(L"one more") && again.Size() == 199);
}

TEST(AStateFileThatMakesNoSenseIsReadAsFarAsItDoes) {
    rules::KeptVolumes kept;
    const auto saved = json::Parse(R"([{"app":"a","volume":0.5},{"app":"","volume":0.5},{"volume":1},{"app":"b","volume":7},3,{"app":"a","volume":0.6}])");
    kept.Load(*saved);
    CHECK(kept.Size() == 1 && kept.Find(L"a") == 0.5f);
    kept.Load(json::Value(3));
    CHECK(kept.Size() == 0);
    rules::ForNowVolumes now;
    now.Load(*json::Parse(R"([{"app":"a","volume":0.5,"before":1},{"app":"b","volume":0.5},{"app":"a","volume":0.1,"before":0.2},{"app":"c","volume":0,"before":0.25}])"));
    CHECK(now.Size() == 2 && now.Find(L"a")->volume == 0.5f && now.Find(L"a")->before == 1 && now.Find(L"c")->volume == 0 && !now.Find(L"b"));
    rules::ForNowVolumes again;
    again.Load(now.Save());
    CHECK(again.Size() == 2 && again.Find(L"c")->before == 0.25f && again.Drop(L"c") && !again.Drop(L"c"));
    for (int i = 0; i < 250; ++i) again.Set({std::to_wstring(i), 0.5f, 1});
    CHECK(again.Size() == 200 && !again.Find(L"a") && again.Find(L"249"));
    rules::KnownPrograms known;
    known.Load(json::Value(L"0000000fxxxxxxxx00000010abc"));
    CHECK(known.Size() == 2);
}

TEST(ProgramsAreKnownByAShortNumber) {
    rules::KnownPrograms known;
    CHECK(known.Knows(L"") && !known.Add(L""));
    CHECK(!known.Knows(L"\\a.exe") && known.Add(L"\\a.exe") && !known.Add(L"\\a.exe") && known.Knows(L"\\a.exe"));
    known.Add(std::vector<std::wstring>{L"\\b.exe", L"\\a.exe"});
    rules::KnownPrograms again;
    again.Load(known.Save());
    CHECK(again.Size() == 2 && again.Knows(L"\\b.exe"));
    for (int i = 0; i < 5000; ++i) again.Add(L"p" + std::to_wstring(i));
    CHECK(again.Size() == rules::KnownPrograms::kMost && !again.Knows(L"\\a.exe") && again.Knows(L"p4999"));
}

TEST(VersionsInTheNamesOfFoldersDoNotCount) {
    using rules::WithoutVersions;
    CHECK(WithoutVersions(L"C:\\Users\\A\\Discord\\app-1.0.9235\\Discord.exe") == L"c:\\users\\a\\discord\\app-#\\discord.exe");
    CHECK(WithoutVersions(L"C:\\WindowsApps\\Music_11.2310.8.0_x64__8wekyb3d8bbwe\\Player.exe") == L"c:\\windowsapps\\music_#_x64__8wekyb3d8bbwe\\player.exe");
    CHECK(WithoutVersions(L"D:\\7-Zip 24\\tool1.2.exe") == L"d:\\7-zip 24\\tool1.2.exe");
    CHECK(WithoutVersions(L"D:\\v1.\\x.exe") == L"d:\\v1.\\x.exe");
    CHECK(WithoutVersions(L"x.exe") == L"x.exe");
    CHECK(WithoutVersions(L"") == L"");
}

TEST(AnIdentifierOfWindowsNamesTheProgram) {
    using rules::ProgramIn;
    CHECK(ProgramIn(L"{0.0.0.00000000}.{a}|\\Device\\HarddiskVolume12\\Apps\\x.exe%b{00000000-0000-0000-0000-000000000000}") == L"\\apps\\x.exe");
    CHECK(ProgramIn(L"{0.0.0.00000000}.{a}|#%b{0}") == L"#");
    CHECK(ProgramIn(L"no bar%b{0}").empty() && ProgramIn(L"a|b").empty() && ProgramIn(L"").empty());
}

TEST(AProgramsSessionsAreToldApartByWhatPlaysAndByTheNumberItGivesThem) {
    audio::Session s;
    s.device = L"speakers";
    s.path = s.ownerPath = L"C:\\App\\App.exe";
    s.identifier = L"x|y%b{00000000-0000-0000-0000-000000000000}";
    const std::wstring plain = rules::VolumeId(s);
    CHECK(plain == L"speakers|c:\\app\\app.exe");
    s.identifier = L"x|y%b{4533F59D-59EE-00C6-ADB2-C68B501A6655}";
    CHECK(rules::VolumeId(s) != plain);
    s.identifier.clear();
    s.path = L"C:\\WebView\\120.0.1\\msedgewebview2.exe";
    CHECK(rules::VolumeId(s) == plain + L"|msedgewebview2.exe");
    s.system = true;
    CHECK(rules::VolumeId(s).empty());
}
