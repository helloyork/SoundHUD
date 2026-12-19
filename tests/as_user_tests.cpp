// The user's files with the user's own rights: what the token is, that scopes leave threads as they were, and that no
// file is touched when there is no token.
//
// The tests make their token from that of the test program, elevated or not. What an elevated SoundHUD does with files that
// only administrators may touch is checked in a virtual machine, by tools\vm\check-user-rights.ps1.
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "audio/wav.h"
#include "check.h"
#include "core/as_user.h"
#include "core/log.h"
#include "core/store.h"
#include "core/ui_thread.h"
#include "posted.h"

using namespace soundhud;

namespace {

// A token like the one an elevated SoundHUD uses.
struct Made {
    HANDLE token = nullptr;
    Made() {
        HANDLE process = nullptr;
        OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE | TOKEN_ADJUST_DEFAULT, &process);
        token = as_user::MakeToken(process);
        CloseHandle(process);
    }
    ~Made() { CloseHandle(token); }
};

std::vector<BYTE> Ask(HANDLE token, TOKEN_INFORMATION_CLASS what) {
    DWORD size = 0;
    GetTokenInformation(token, what, nullptr, 0, &size);
    std::vector<BYTE> bytes(size ? size : 1);
    CHECK(GetTokenInformation(token, what, bytes.data(), size, &size) != FALSE);
    return bytes;
}

std::wstring Text(PSID sid) {
    PWSTR text = nullptr;
    std::wstring s;
    if (ConvertSidToStringSidW(sid, &text)) s = text;
    LocalFree(text);
    return s;
}

std::wstring Me() {
    HANDLE process = nullptr;
    OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &process);
    const std::vector<BYTE> user = Ask(process, TokenUser);
    CloseHandle(process);
    return Text(reinterpret_cast<const TOKEN_USER*>(user.data())->User.Sid);
}

// Which token is on this thread, by its number; 0 for none.
unsigned long long OnThread() {
    HANDLE token = nullptr;
    if (!OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &token)) return 0;
    const std::vector<BYTE> bytes = Ask(token, TokenStatistics);
    CloseHandle(token);
    const LUID id = reinterpret_cast<const TOKEN_STATISTICS*>(bytes.data())->TokenId;
    return static_cast<unsigned long long>(id.HighPart) << 32 | id.LowPart;
}

std::wstring OwnerOf(const std::wstring& path) {
    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR all = nullptr;
    if (GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr, &all) != ERROR_SUCCESS)
        return {};
    const std::wstring text = Text(owner);
    LocalFree(all);
    return text;
}

bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

// A folder of the test's own, which is gone afterwards with all that is in it.
struct Folder {
    std::wstring path;
    Folder() {
        wchar_t temp[MAX_PATH], name[MAX_PATH];
        GetTempPathW(MAX_PATH, temp);
        GetTempFileNameW(temp, L"mix", 0, name);
        DeleteFileW(name);
        CreateDirectoryW(name, nullptr);
        path = name;
    }
    ~Folder() { Empty(path); }
    std::wstring operator/(const wchar_t* name) const { return path + L"\\" + name; }

    static std::vector<std::wstring> In(const std::wstring& folder) {
        std::vector<std::wstring> names;
        WIN32_FIND_DATAW d;
        const HANDLE h = FindFirstFileW((folder + L"\\*").c_str(), &d);
        if (h == INVALID_HANDLE_VALUE) return names;
        do {
            if (wcscmp(d.cFileName, L".") != 0 && wcscmp(d.cFileName, L"..") != 0) names.push_back(d.cFileName);
        } while (FindNextFileW(h, &d));
        FindClose(h);
        return names;
    }
    static void Empty(const std::wstring& folder) {
        for (const std::wstring& name : In(folder))
            if (!DeleteFileW((folder + L"\\" + name).c_str())) Empty(folder + L"\\" + name);
        RemoveDirectoryW(folder.c_str());
    }
};

void Write(const std::wstring& path, const std::string& text) {
    const HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD n = 0;
    WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &n, nullptr);
    CloseHandle(f);
}

std::string Read(const std::wstring& path) {
    const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return "(cannot be read)";
    std::string text(GetFileSize(f, nullptr), '\0');
    DWORD n = 0;
    ReadFile(f, text.data(), static_cast<DWORD>(text.size()), &n, nullptr);
    CloseHandle(f);
    return text;
}

constexpr SYSTEMTIME kTime = {2026, 12, 1, 7, 14, 3, 22, 0};

}  // namespace

TEST(TheTokenForTheUsersFilesIsTheUserWithoutAdministrators) {
    const Made made;
    CHECK(made.token != nullptr);
    if (!made.token) return;

    const std::vector<BYTE> type = Ask(made.token, TokenType), level = Ask(made.token, TokenImpersonationLevel);
    CHECK(*reinterpret_cast<const TOKEN_TYPE*>(type.data()) == TokenImpersonation);
    CHECK(*reinterpret_cast<const SECURITY_IMPERSONATION_LEVEL*>(level.data()) == SecurityImpersonation);

    const std::vector<BYTE> user = Ask(made.token, TokenUser);
    CHECK(Text(reinterpret_cast<const TOKEN_USER*>(user.data())->User.Sid) == Me());

    BYTE administrators[SECURITY_MAX_SID_SIZE];
    DWORD size = sizeof(administrators);
    CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, administrators, &size);
    BOOL member = TRUE;
    CHECK(CheckTokenMembership(made.token, administrators, &member) && !member);
    const std::vector<BYTE> groups = Ask(made.token, TokenGroups);
    const auto* g = reinterpret_cast<const TOKEN_GROUPS*>(groups.data());
    for (DWORD i = 0; i < g->GroupCount; ++i)
        if (EqualSid(g->Groups[i].Sid, administrators)) CHECK((g->Groups[i].Attributes & SE_GROUP_USE_FOR_DENY_ONLY) != 0);

    // Restricted to what it has: all the same on this computer, and nothing on the network.
    CHECK(IsTokenRestricted(made.token) != FALSE);
    const std::vector<BYTE> restricting = Ask(made.token, TokenRestrictedSids);
    const auto* r = reinterpret_cast<const TOKEN_GROUPS*>(restricting.data());
    const auto names = [&](PSID sid) {
        for (DWORD i = 0; i < r->GroupCount; ++i)
            if (EqualSid(r->Groups[i].Sid, sid)) return true;
        return false;
    };
    CHECK(names(reinterpret_cast<const TOKEN_USER*>(user.data())->User.Sid) && !names(administrators));
    for (DWORD i = 0; i < g->GroupCount; ++i)
        CHECK(names(g->Groups[i].Sid) == ((g->Groups[i].Attributes & (SE_GROUP_ENABLED | SE_GROUP_INTEGRITY)) == SE_GROUP_ENABLED));

    // Passing through folders, which everybody has, and nothing else.
    const std::vector<BYTE> privileges = Ask(made.token, TokenPrivileges);
    const auto* p = reinterpret_cast<const TOKEN_PRIVILEGES*>(privileges.data());
    LUID pass{};
    LookupPrivilegeValueW(nullptr, SE_CHANGE_NOTIFY_NAME, &pass);
    CHECK(p->PrivilegeCount == 1 && p->Privileges[0].Luid.LowPart == pass.LowPart && p->Privileges[0].Luid.HighPart == pass.HighPart);

    const std::vector<BYTE> label = Ask(made.token, TokenIntegrityLevel);
    CHECK(Text(reinterpret_cast<const TOKEN_MANDATORY_LABEL*>(label.data())->Label.Sid) == L"S-1-16-8192");  // medium

    const std::vector<BYTE> owner = Ask(made.token, TokenOwner), dacl = Ask(made.token, TokenDefaultDacl);
    CHECK(Text(reinterpret_cast<const TOKEN_OWNER*>(owner.data())->Owner) == Me());
    ACL* acl = reinterpret_cast<const TOKEN_DEFAULT_DACL*>(dacl.data())->DefaultDacl;
    CHECK(acl && acl->AceCount == 2);
    for (DWORD i = 0; acl && i < acl->AceCount; ++i) {
        void* ace = nullptr;
        GetAce(acl, i, &ace);
        const std::wstring who = Text(&static_cast<ACCESS_ALLOWED_ACE*>(ace)->SidStart);
        CHECK(who == Me() || who == L"S-1-5-18");
    }

    const std::vector<BYTE> policy = Ask(made.token, TokenMandatoryPolicy);
    CHECK((reinterpret_cast<const TOKEN_MANDATORY_POLICY*>(policy.data())->Policy & TOKEN_MANDATORY_POLICY_NO_WRITE_UP) != 0);

    const std::vector<BYTE> virtualized = Ask(made.token, TokenVirtualizationEnabled);
    CHECK(*reinterpret_cast<const DWORD*>(virtualized.data()) == 0);
}

TEST(ScopesLeaveTheThreadAsItWas) {
    const Made made;
    const as_user::Pretend pretend(made.token);
    CHECK(OnThread() == 0);
    {
        const as_user::Scope outer;
        CHECK(outer && OnThread() != 0);
        {
            const as_user::Scope inner;
            CHECK(inner && OnThread() != 0);
        }
        CHECK(OnThread() != 0);  // the inner one ended, the outer one has not
        // Other threads are not in it.
        unsigned long long other = 1;
        std::thread([&] { other = OnThread(); }).join();
        CHECK(other == 0);
    }
    CHECK(OnThread() == 0);

    // Also when the work in it throws.
    try {
        const as_user::Scope scope;
        throw std::runtime_error("no memory");
    } catch (const std::exception&) {
    }
    CHECK(OnThread() == 0);

    // And what somebody else had put on the thread.
    CHECK(ImpersonateSelf(SecurityImpersonation) != FALSE);
    const unsigned long long theirs = OnThread();
    {
        const as_user::Scope scope;
        CHECK(scope && OnThread() != 0 && OnThread() != theirs);
    }
    CHECK(theirs != 0 && OnThread() == theirs);
    RevertToSelf();
}

TEST(ScopesKeepTheLastError) {
    const Made made;
    const as_user::Pretend pretend(made.token);
    SetLastError(1234);
    {
        const as_user::Scope scope;
        CHECK(GetLastError() == 1234);
        SetLastError(5678);
    }
    CHECK(GetLastError() == 5678);
}

TEST(ScopesWithoutATokenFailAndChangeNothing) {
    const Made made;
    {
        const as_user::Pretend none(nullptr);
        SetLastError(ERROR_SUCCESS);
        const as_user::Scope scope;
        CHECK(!scope && GetLastError() == ERROR_ACCESS_DENIED);
        CHECK(OnThread() == 0);
    }
    CHECK(OnThread() == 0);
    // One that cannot be put on a thread: opened for reading only.
    HANDLE readOnly = nullptr;
    CHECK(DuplicateHandle(GetCurrentProcess(), made.token, GetCurrentProcess(), &readOnly, TOKEN_QUERY, FALSE, 0) != FALSE);
    ImpersonateSelf(SecurityImpersonation);
    const unsigned long long before = OnThread();
    {
        const as_user::Pretend unusable(readOnly);
        const as_user::Scope scope;
        CHECK(!scope && GetLastError() == ERROR_ACCESS_DENIED);
        CHECK(OnThread() == before);
    }
    CHECK(OnThread() == before);
    RevertToSelf();
    CloseHandle(readOnly);
}

// A process that is not elevated has nothing to leave behind.
TEST(ScopesDoNothingWithoutFullRights) {
    HANDLE process = nullptr;
    OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &process);
    const std::vector<BYTE> type = Ask(process, TokenElevationType);
    CloseHandle(process);
    const bool full = *reinterpret_cast<const TOKEN_ELEVATION_TYPE*>(type.data()) == TokenElevationTypeFull;
    const as_user::Scope scope;
    CHECK(scope && (OnThread() != 0) == full);
}

TEST(FilesMadeInAScopeBelongToTheUser) {
    const Made made;
    const as_user::Pretend pretend(made.token);
    const Folder folder;
    Store store;
    store.Load(folder / L"state.json");
    store.Section(L"a").Set(L"x", 1);
    store.SaveSoon();  // on a thread of the pool
    store.Finish();
    CHECK(Read(folder / L"state.json").find("\"x\": 1") != std::string::npos);
    CHECK(OwnerOf(folder / L"state.json") == Me());
    Write(folder / L"settings.json", "{\"a\": ");  // makes no sense, so it is kept under another name
    CHECK(!store.Load(folder / L"settings.json"));
    store.Section(L"a").Set(L"x", 1);
    CHECK(store.Save() && Read(folder / L"settings.json.bak") == "{\"a\": " && OwnerOf(folder / L"settings.json.bak") == Me());
    const audio::WavFile wav = audio::WriteWav(folder / L"new\\below", L"x", kTime, std::vector<uint8_t>(6));
    CHECK(!wav.path.empty() && OwnerOf(wav.path) == Me() && OwnerOf(folder / L"new") == Me());
    LogInit(folder / L"soundhud.log");
    Log(L"one");
    CHECK(OwnerOf(folder / L"soundhud.log") == Me());
    LogInit(L"");
    CHECK(OnThread() == 0);
}

// In a scope Windows' own checks decide: what only administrators may open stays closed, whoever runs this.
TEST(FilesOfAdministratorsStayClosedInAScope) {
    const Made made;
    const as_user::Pretend pretend(made.token);
    const Folder folder;
    const std::wstring path = folder / L"settings.json";
    Write(path, "not json: secret");
    PSECURITY_DESCRIPTOR only = nullptr;
    CHECK(ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;FA;;;BA)(A;;FA;;;SY)", SDDL_REVISION_1, &only, nullptr) != FALSE);
    CHECK(SetFileSecurityW(path.c_str(), DACL_SECURITY_INFORMATION, only) != FALSE);
    LocalFree(only);
    Store store;
    CHECK(!store.Load(path, 0) && store.Found() == Store::Trouble::Locked);
    store.Section(L"a").Set(L"x", 1);
    CHECK(!store.Save());
    CHECK(Folder::In(folder.path).size() == 1);  // no copy of it, nothing half done
}

TEST(FoldersAreMadeWithThoseAbove) {
    const Made made;
    const as_user::Pretend pretend(made.token);
    const Folder folder;
    CHECK(as_user::MakeFolder(folder / L"a\\b\\c") == ERROR_SUCCESS && Exists(folder / L"a\\b\\c"));
    CHECK(as_user::MakeFolder(folder / L"a\\b\\c") == ERROR_SUCCESS);  // there already
    CHECK(as_user::MakeFolder(folder / L"d\\e\\") == ERROR_SUCCESS && Exists(folder / L"d\\e"));
    CHECK(as_user::MakeFolder(folder / L"f/g") == ERROR_SUCCESS && Exists(folder / L"f\\g"));
    CHECK(as_user::MakeFolder(folder.path.substr(0, 3)) == ERROR_SUCCESS);  // the root of a drive
    Write(folder / L"file", "");
    CHECK(as_user::MakeFolder(folder / L"file\\below") != ERROR_SUCCESS);
    CHECK(as_user::MakeFolder(folder / L"a|b\\c") != ERROR_SUCCESS);
    CHECK(as_user::MakeFolder(L"") != ERROR_SUCCESS);
    CHECK(as_user::MakeFolder(L"\\\\?\\no such drive:\\x\\y") != ERROR_SUCCESS);
    CHECK(OnThread() == 0);
}

// ---- Without a token, files are left alone rather than touched with full rights.

TEST(StoreTouchesNothingWithoutAToken) {
    const Folder folder;
    const std::wstring path = folder / L"settings.json";
    const UiThread ui;
    {
        Write(path, "{\"a\": 1}");
        const as_user::Pretend none(nullptr);
        Store store;
        CHECK(!store.Load(path) && store.Found() == Store::Trouble::Locked);
        CHECK(!store.Root().Find(L"a"));
        store.Section(L"a").Set(L"x", 1);
        store.SaveSoon();
        store.Finish();
        CHECK(!store.Save());
    }
    CHECK(Read(path) == "{\"a\": 1}" && Folder::In(folder.path).size() == 1);

    // Gone after the start: what was to be saved is reported as lost, as in a folder that cannot be written.
    Store store;
    CHECK(store.Load(path));
    unsigned long error = 0;
    store.OnLost([&](unsigned long e) { error = e; });
    store.Section(L"b").Set(L"x", 2);
    {
        const as_user::Pretend none(nullptr);
        store.SaveSoon();
        store.Finish();
        CHECK(!store.Save());
        HandlePosted();
        CHECK(error == ERROR_ACCESS_DENIED);
        CHECK(Read(path) == "{\"a\": 1}" && Folder::In(folder.path).size() == 1);
    }
    CHECK(store.Save());
}

TEST(LogTouchesNothingWithoutAToken) {
    const Folder folder;
    const std::wstring path = folder / L"soundhud.log";
    Write(path, "longer than ten bytes");
    {
        const as_user::Pretend none(nullptr);
        LogInit(path, 10);  // it would become soundhud.log.old
        Log(L"nowhere");
    }
    CHECK(Folder::In(folder.path).size() == 1 && Read(path) == "longer than ten bytes");
    Log(L"again");  // as soon as it can be written
    CHECK(Read(path).find("again") != std::string::npos && Read(path).find("nowhere") == std::string::npos);
    LogInit(L"");
}

TEST(WavFilesAreNotWrittenWithoutAToken) {
    const Folder folder;
    const as_user::Pretend none(nullptr);
    for (const std::wstring& where : {folder.path, folder / L"new"}) {
        const audio::WavFile file = audio::WriteWav(where, L"x", kTime, std::vector<uint8_t>(6));
        CHECK(file.path.empty() && file.error == ERROR_ACCESS_DENIED);
    }
    CHECK(Folder::In(folder.path).empty());
}
