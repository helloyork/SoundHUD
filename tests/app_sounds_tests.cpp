// The switch that Windows has for the sound of each app's notifications. The registry here is a file of the test's own: the
// user's is never written.
#include <windows.h>

#include <string>
#include <vector>

#include "check.h"
#include "core/reach.h"
#include "rules/app_sounds.h"
#include "rules/known_programs.h"

using namespace soundhud;
using namespace soundhud::rules;

namespace {

// A registry that is loaded from a file and belongs to this process.
class Hive {
public:
    Hive() {
        wchar_t folder[MAX_PATH] = L"", file[MAX_PATH] = L"";
        GetTempPathW(MAX_PATH, folder);
        GetTempFileNameW(folder, L"mxh", 0, file);
        file_ = file;
        DeleteFileW(file);
        CHECK(RegLoadAppKeyW(file, &root, KEY_ALL_ACCESS, REG_PROCESS_APPKEY, 0) == ERROR_SUCCESS);
    }
    ~Hive() {
        RegCloseKey(root);
        for (const wchar_t* end : {L"", L".LOG1", L".LOG2"}) DeleteFileW((file_ + end).c_str());
    }
    HKEY Key(const std::wstring& path) {
        HKEY key = nullptr;
        RegCreateKeyExW(root, path.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, nullptr);
        return key;
    }
    void Text(const std::wstring& path, const wchar_t* name, const std::wstring& value) {
        HKEY key = Key(path);
        RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), static_cast<DWORD>((value.size() + 1) * 2));
        RegCloseKey(key);
    }
    void Number(const std::wstring& path, const wchar_t* name, DWORD value) {
        HKEY key = Key(path);
        RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
        RegCloseKey(key);
    }
    // Every value below a key, as "name=value": to see that nothing else is touched.
    std::wstring All(const std::wstring& path) {
        std::wstring all;
        HKEY key = nullptr;
        if (RegOpenKeyExW(root, path.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) return L"no key";
        for (DWORD i = 0;; ++i) {
            wchar_t name[256];
            BYTE data[512] = {};
            DWORD length = 256, size = sizeof(data) - 2, type = 0;
            if (RegEnumValueW(key, i, name, &length, nullptr, &type, data, &size) != ERROR_SUCCESS) break;
            all += std::wstring(name) + L"=" + (type == REG_SZ ? reinterpret_cast<wchar_t*>(data) : std::to_wstring(*reinterpret_cast<DWORD*>(data))) + L";";
        }
        RegCloseKey(key);
        return all;
    }
    HKEY root = nullptr;

private:
    std::wstring file_;
};

const std::wstring kSettings = L"Software\\Microsoft\\Windows\\CurrentVersion\\Notifications\\Settings\\";

}  // namespace

TEST(AnAppWithoutASoundFileMakesTheUsualSoundAndOneWithAnEmptyOneNone) {
    Hive h;
    CHECK(ReadSenders(h.root).empty());
    h.Number(kSettings + L"Mail", L"LastNotificationAddedTime", 1);
    h.Text(kSettings + L"Chat", L"SoundFile", L"");
    h.Text(kSettings + L"Clock", L"SoundFile", L"C:\\Windows\\Media\\Alarm01.wav");
    h.Number(kSettings + L"Game", L"Enabled", 0);
    h.Number(kSettings + L"Store", L"Enabled", 1);
    const std::vector<Sender> all = ReadSenders(h.root);
    CHECK(all.size() == 4);  // who may not notify at all is not there
    for (const Sender& s : all) CHECK(s.id != L"Game" && s.sound == (s.id != L"Chat"));
}

TEST(OnlyTheSoundIsWrittenAndOnlyWhereThereIsAKey) {
    Hive h;
    const std::wstring key = kSettings + L"App!https://example.com/";
    h.Number(key, L"PeriodicNotificationCount", 7);
    CHECK(WriteSound(h.root, L"App!https://example.com/", false));
    CHECK(h.All(key) == L"PeriodicNotificationCount=7;SoundFile=;");
    CHECK(!ReadSenders(h.root)[0].sound);
    CHECK(WriteSound(h.root, L"App!https://example.com/", true));
    CHECK(h.All(key) == L"PeriodicNotificationCount=7;");
    CHECK(WriteSound(h.root, L"App!https://example.com/", true));  // it is on already
    CHECK(!WriteSound(h.root, L"Nobody", false) && h.All(kSettings + L"Nobody") == L"no key");
    CHECK(!WriteSound(h.root, L"", false) && !WriteSound(h.root, L"..\\Settings", false));
}

// A program without an id of its own is known by its path: in the name of one key, with slashes, or in keys below each other.
TEST(AProgramThatIsKnownByItsPathIsThereTooAndCanBeSwitched) {
    Hive h;
    const std::wstring shell = L"{1AC14E77-02E7-4E5D-B744-2EB1AE5198B7}\\WindowsPowerShell\\v1.0\\powershell.exe", notes = L"D:\\Notes\\notes.exe";
    h.Text(kSettings + shell, L"SoundFile", L"");
    RegCloseKey(h.Key(kSettings + notes));  // one that nothing has been changed for
    h.Number(kSettings + L"D:\\Notes\\old.exe", L"Enabled", 0);
    h.Number(kSettings + L"C:/Apps/chat.exe", L"Enabled", 1);
    h.Number(kSettings + L"Suite", L"Enabled", 1);  // one that is both: a sender, and a part of the path of another
    h.Number(kSettings + L"Suite\\mail.exe", L"Enabled", 1);
    std::wstring all;
    for (const Sender& s : ReadSenders(h.root)) all += s.id + (s.sound ? L" on;" : L" off;");
    CHECK(all == L"C:/Apps/chat.exe on;" + notes + L" on;Suite on;Suite\\mail.exe on;" + shell + L" off;");
    CHECK(WriteSound(h.root, shell, true) && h.All(kSettings + shell) == L"");
    CHECK(WriteSound(h.root, notes, false) && h.All(kSettings + notes) == L"SoundFile=;");
    CHECK(!WriteSound(h.root, L"D:\\Notes\\nobody.exe", false) && h.All(kSettings + L"D:\\Notes\\nobody.exe") == L"no key");
    CHECK(!WriteSound(h.root, L"\\" + notes, false) && !WriteSound(h.root, notes + L"\\", false));
}

TEST(AnAppThatIsThereTwiceIsOneLineAndOneWithoutANameIsNone) {
    const std::vector<AppSound> apps = ToShow({
        {{L"zoom", true}, {L"Zoom", L"z.exe"}},
        {{L"1234", false}, {L"", L""}},
        {{L"chat.tray", false}, {L"Chat", L""}},
        {{L"chat", true}, {L"chat", L"c.exe"}},
        {{L"app 10", true}, {L"App 10", L""}},
        {{L"app 9", false}, {L"App 9", L""}},
    });
    CHECK(apps.size() == 4);
    if (apps.size() != 4) return;
    CHECK(apps[0].name == L"App 9" && !apps[0].on && apps[1].name == L"App 10");
    CHECK(apps[2].name == L"Chat" && apps[2].ids == (std::vector<std::wstring>{L"chat.tray", L"chat"}));
    CHECK(apps[2].on && apps[2].picture == L"c.exe");
    CHECK(apps[3].name == L"Zoom");
}

TEST(ASoundHUDThatRunsForACheckDoesNotSwitchTheSoundOfNotifications) {
    SetReach(Reach::OwnOnly);
    CHECK(!MayChangeNotifications());
    CHECK(!SwitchAppSound({L"SoundHUD.Test.Nobody"}, false));
    SetReach(Reach::Everything);
    CHECK(MayChangeNotifications());
}

TEST(WindowsListOfProgramsIsReadFromItsIdentifiers) {
    Hive h;
    CHECK(ProgramsWindowsHasHeard(h.root).empty());
    const std::wstring store = L"Software\\Microsoft\\Internet Explorer\\LowRegistry\\Audio\\PolicyConfig\\PropertyStore\\";
    h.Text(store + L"1_0", nullptr, L"{0.0.0.00000000}.{a}|\\Device\\HarddiskVolume3\\Apps\\Chat\\app-1.0.1\\Chat.exe%b{00000000-0000-0000-0000-000000000000}");
    h.Text(store + L"2_0", nullptr, L"{0.0.0.00000000}.{b}|\\Device\\HarddiskVolume4\\Apps\\Chat\\app-1.0.2\\Chat.exe%b{00000000-0000-0000-0000-000000000000}");
    h.Text(store + L"3_0", nullptr, L"nonsense");
    h.Number(store + L"4_0", L"x", 1);
    CHECK(ProgramsWindowsHasHeard(h.root) == std::vector<std::wstring>{L"\\apps\\chat\\app-#\\chat.exe"});
}
