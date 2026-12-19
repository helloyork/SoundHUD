#include "core/as_user.h"

#include <atomic>
#include <utility>
#include <vector>

namespace soundhud::as_user {

namespace {

struct Handle {
    HANDLE h = nullptr;
    Handle() = default;
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() {
        const DWORD error = GetLastError();
        if (h) CloseHandle(h);
        SetLastError(error);
    }
};

struct Sid {
    BYTE bytes[SECURITY_MAX_SID_SIZE] = {};
    explicit Sid(WELL_KNOWN_SID_TYPE which) {
        DWORD size = sizeof(bytes);
        CreateWellKnownSid(which, nullptr, bytes, &size);
    }
    operator PSID() { return bytes; }
};

// What the token says about itself; empty when it does not answer.
class Answer {
public:
    Answer(HANDLE token, TOKEN_INFORMATION_CLASS what) {
        DWORD size = 0;
        GetTokenInformation(token, what, nullptr, 0, &size);
        bytes_.resize(size);
        if (size && !GetTokenInformation(token, what, bytes_.data(), size, &size)) bytes_.clear();
    }
    template <class T>
    const T* As() const {
        return bytes_.size() >= sizeof(T) ? reinterpret_cast<const T*>(bytes_.data()) : nullptr;
    }

private:
    std::vector<BYTE> bytes_;
};

const SID_AND_ATTRIBUTES* FindGroup(const TOKEN_GROUPS& groups, PSID sid) {
    for (DWORD i = 0; i < groups.GroupCount; ++i)
        if (EqualSid(groups.Groups[i].Sid, sid)) return &groups.Groups[i];
    return nullptr;
}

// The user, and the groups that give the token any rights.
std::vector<SID_AND_ATTRIBUTES> Counting(PSID user, const TOKEN_GROUPS& groups) {
    std::vector<SID_AND_ATTRIBUTES> sids{{user, 0}};
    for (DWORD i = 0; i < groups.GroupCount; ++i) {
        const DWORD is = groups.Groups[i].Attributes;
        if ((is & SE_GROUP_ENABLED) && !(is & (SE_GROUP_USE_FOR_DENY_ONLY | SE_GROUP_INTEGRITY))) sids.push_back({groups.Groups[i].Sid, 0});
    }
    return sids;
}

bool Denied() {
    SetLastError(ERROR_ACCESS_DENIED);
    return false;
}

// Whether the finished token is what MakeToken says. `lesser` are the groups of the user's other programs, if known.
bool IsAsPromised(HANDLE token, PSID user, const TOKEN_GROUPS* lesser) {
    const Answer type(token, TokenType), level(token, TokenImpersonationLevel), who(token, TokenUser), groups(token, TokenGroups),
        restricting(token, TokenRestrictedSids),
        privileges(token, TokenPrivileges), label(token, TokenIntegrityLevel), owner(token, TokenOwner), dacl(token, TokenDefaultDacl),
        virtualized(token, TokenVirtualizationEnabled), policy(token, TokenMandatoryPolicy);
    const auto* t = type.As<TOKEN_TYPE>();
    const auto* l = level.As<SECURITY_IMPERSONATION_LEVEL>();
    const auto* w = who.As<TOKEN_USER>();
    const auto* g = groups.As<TOKEN_GROUPS>();
    const auto* r = restricting.As<TOKEN_GROUPS>();
    const auto* p = privileges.As<DWORD>();  // the count: a token without any is shorter than TOKEN_PRIVILEGES
    const auto* i = label.As<TOKEN_MANDATORY_LABEL>();
    const auto* o = owner.As<TOKEN_OWNER>();
    const auto* d = dacl.As<TOKEN_DEFAULT_DACL>();
    const auto* v = virtualized.As<DWORD>();
    const auto* m = policy.As<TOKEN_MANDATORY_POLICY>();
    if (!t || !l || !w || !g || !r || !p || !i || !o || !d || !v || !m) return Denied();

    if (*t != TokenImpersonation || *l != SecurityImpersonation) return Denied();
    if (!EqualSid(w->User.Sid, user) || !EqualSid(o->Owner, user)) return Denied();

    // Groups: the administrators', and whatever else Windows has taken from the user's other programs.
    Sid administrators(WinBuiltinAdministratorsSid), system(WinLocalSystemSid), medium(WinMediumLabelSid);
    const auto onlyDenies = [&](PSID sid) {
        const SID_AND_ATTRIBUTES* group = FindGroup(*g, sid);
        return !group || ((group->Attributes & SE_GROUP_USE_FOR_DENY_ONLY) && !(group->Attributes & SE_GROUP_ENABLED));
    };
    if (!onlyDenies(administrators)) return Denied();
    for (DWORD n = 0; lesser && n < lesser->GroupCount; ++n)
        if ((lesser->Groups[n].Attributes & SE_GROUP_USE_FOR_DENY_ONLY) && !onlyDenies(lesser->Groups[n].Sid)) return Denied();

    // Without any the token would not be a restricted one, which is what keeps it off the network.
    const std::vector<SID_AND_ATTRIBUTES> counting = Counting(user, *g);
    if (!IsTokenRestricted(token) || r->GroupCount != counting.size()) return Denied();
    for (const SID_AND_ATTRIBUTES& one : counting)
        if (!FindGroup(*r, one.Sid)) return Denied();

    LUID passThrough{};
    if (!LookupPrivilegeValueW(nullptr, SE_CHANGE_NOTIFY_NAME, &passThrough)) return false;
    for (DWORD n = 0; n < *p; ++n) {
        const LUID& has = privileges.As<TOKEN_PRIVILEGES>()->Privileges[n].Luid;
        if (has.LowPart != passThrough.LowPart || has.HighPart != passThrough.HighPart) return Denied();
    }

    if (!EqualSid(i->Label.Sid, medium) || !(m->Policy & TOKEN_MANDATORY_POLICY_NO_WRITE_UP)) return Denied();
    // Or files in places for administrators would be written to a copy in the user's profile, and nobody told.
    if (*v) return Denied();

    if (!d->DefaultDacl || !d->DefaultDacl->AceCount) return Denied();
    for (DWORD n = 0; n < d->DefaultDacl->AceCount; ++n) {
        void* ace = nullptr;
        if (!GetAce(d->DefaultDacl, n, &ace)) return false;
        PSID sid = &static_cast<ACCESS_ALLOWED_ACE*>(ace)->SidStart;
        if (static_cast<ACE_HEADER*>(ace)->AceType != ACCESS_ALLOWED_ACE_TYPE || !(EqualSid(sid, user) || EqualSid(sid, system))) return Denied();
    }
    return true;
}

// What scopes of this process do.
struct Rights {
    bool enough = false;     // the process has no more than the user's other programs: nothing to do
    HANDLE token = nullptr;  // otherwise; null when it could not be made
};

Rights FindRights() {
    Rights rights;
    Handle process;
    TOKEN_ELEVATION_TYPE type{};
    DWORD size = 0;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE | TOKEN_ADJUST_DEFAULT, &process.h) &&
        GetTokenInformation(process.h, TokenElevationType, &type, sizeof(type), &size)) {
        rights.enough = type != TokenElevationTypeFull;
        if (!rights.enough) rights.token = MakeToken(process.h);
    }
    // To the debugger only: the log is one of the files that cannot be touched now.
    if (!rights.enough && !rights.token) OutputDebugStringW(L"SoundHUD: there is no token for the user's files; they are left alone\r\n");
    return rights;
}

std::atomic<const Rights*> g_pretended = nullptr;

const Rights& Now() {
    if (const Rights* pretended = g_pretended) return *pretended;
    static const Rights own = FindRights();  // the token is kept until the process ends
    return own;
}

}  // namespace

Scope::Scope() {
    const DWORD error = GetLastError();
    const Rights& rights = Now();
    if (rights.enough) {
        ready_ = true;
    } else if (rights.token) {
        // What is on the thread is asked for with the rights of the process: in a scope the thread's own may not do.
        if (OpenThreadToken(GetCurrentThread(), TOKEN_QUERY | TOKEN_IMPERSONATE, TRUE, &before_) || GetLastError() == ERROR_NO_TOKEN)
            ready_ = taken_ = SetThreadToken(nullptr, rights.token) != FALSE;
    }
    SetLastError(ready_ ? error : ERROR_ACCESS_DENIED);
}

Scope::~Scope() {
    const DWORD error = GetLastError();
    // A thread that kept the lesser rights would go on to load DLLs and call COM with them. This cannot fail for a token
    // that was on the thread before, or for none.
    if (taken_ && !SetThreadToken(nullptr, before_)) __fastfail(FAST_FAIL_FATAL_APP_EXIT);
    if (before_) CloseHandle(before_);
    SetLastError(error);
}

DWORD MakeFolder(const std::wstring& path) {
    const Scope user;
    if (!user) return GetLastError();
    if (CreateDirectoryW(path.c_str(), nullptr)) return ERROR_SUCCESS;
    DWORD error = GetLastError();
    if (error == ERROR_PATH_NOT_FOUND) {
        const size_t name = path.find_last_not_of(L"\\/");
        const size_t slash = name == std::wstring::npos ? name : path.find_last_of(L"\\/", name);
        if (slash == std::wstring::npos || !slash) return error;
        if (const DWORD above = MakeFolder(path.substr(0, slash)); above != ERROR_SUCCESS) return above;
        if (CreateDirectoryW(path.c_str(), nullptr)) return ERROR_SUCCESS;
        error = GetLastError();
    }
    // The root of a drive says that access is denied, not that it is there.
    if (error == ERROR_ALREADY_EXISTS || GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return ERROR_SUCCESS;
    return error;
}

bool MayExist(const std::wstring& path) {
    const Scope user;
    if (!user) return true;
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
    const DWORD error = GetLastError();
    if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) return true;
    return GetFileAttributesW(path.substr(0, 3).c_str()) == INVALID_FILE_ATTRIBUTES;
}

HANDLE MakeToken(HANDLE elevated) {
    const Answer who(elevated, TokenUser), type(elevated, TokenElevationType);
    if (!who.As<TOKEN_USER>() || !type.As<TOKEN_ELEVATION_TYPE>()) return nullptr;
    const PSID user = who.As<TOKEN_USER>()->User.Sid;

    // The token of the user's other programs is there to be read, though not to be used: it says which groups Windows has
    // taken from them. LUA_TOKEN below takes those it knows of, the administrators first; these are named as well.
    Handle linked;
    std::vector<SID_AND_ATTRIBUTES> taken;
    const bool full = *type.As<TOKEN_ELEVATION_TYPE>() == TokenElevationTypeFull;
    if (DWORD size = 0; full && !GetTokenInformation(elevated, TokenLinkedToken, &linked.h, sizeof(linked.h), &size)) return nullptr;
    const Answer lesser(linked.h, TokenGroups);
    const TOKEN_GROUPS* groups = full ? lesser.As<TOKEN_GROUPS>() : nullptr;
    if (full && !groups) return nullptr;
    for (DWORD i = 0; groups && i < groups->GroupCount; ++i)
        if (groups->Groups[i].Attributes & SE_GROUP_USE_FOR_DENY_ONLY) taken.push_back({groups->Groups[i].Sid, 0});

    Handle lesserRights, restricted;
    if (!CreateRestrictedToken(elevated, LUA_TOKEN | DISABLE_MAX_PRIVILEGE, static_cast<DWORD>(taken.size()), taken.data(), 0, nullptr, 0,
                               nullptr, &lesserRights.h))
        return nullptr;

    // The token is still of the logon session that has the administrator's rights, and on the network only the session
    // counts: \\localhost\C$ signs in to this very computer anew, and there the session has them all. Windows' network file
    // systems serve no restricted token, which is one that names the SIDs it may use. It names all it has, so that for
    // files on this computer nothing changes.
    const Answer left(lesserRights.h, TokenGroups);
    if (!left.As<TOKEN_GROUPS>()) return nullptr;
    std::vector<SID_AND_ATTRIBUTES> counting = Counting(user, *left.As<TOKEN_GROUPS>());
    if (!CreateRestrictedToken(lesserRights.h, 0, 0, nullptr, 0, nullptr, static_cast<DWORD>(counting.size()), counting.data(), &restricted.h))
        return nullptr;

    Sid medium(WinMediumLabelSid);
    TOKEN_MANDATORY_LABEL label{{medium, SE_GROUP_INTEGRITY}};
    if (!SetTokenInformation(restricted.h, TokenIntegrityLevel, &label, sizeof(label) + GetLengthSid(medium))) return nullptr;

    // What an elevated program makes belongs to the administrators as a group.
    TOKEN_OWNER owner{user};
    if (!SetTokenInformation(restricted.h, TokenOwner, &owner, sizeof(owner))) return nullptr;

    Sid system(WinLocalSystemSid);
    alignas(ACL) BYTE room[sizeof(ACL) + 2 * (sizeof(ACCESS_ALLOWED_ACE) + SECURITY_MAX_SID_SIZE)];
    ACL* acl = reinterpret_cast<ACL*>(room);
    TOKEN_DEFAULT_DACL dacl{acl};
    if (!InitializeAcl(acl, sizeof(room), ACL_REVISION) || !AddAccessAllowedAce(acl, ACL_REVISION, GENERIC_ALL, user) ||
        !AddAccessAllowedAce(acl, ACL_REVISION, GENERIC_ALL, system) ||
        !SetTokenInformation(restricted.h, TokenDefaultDacl, &dacl, sizeof(dacl)))
        return nullptr;

    Handle finished;
    if (!DuplicateTokenEx(restricted.h, TOKEN_QUERY | TOKEN_IMPERSONATE, nullptr, SecurityImpersonation, TokenImpersonation, &finished.h) ||
        !IsAsPromised(finished.h, user, groups))
        return nullptr;
    return std::exchange(finished.h, nullptr);
}

Pretend::Pretend(HANDLE token) {
    g_pretended = new Rights{false, token};
}

Pretend::~Pretend() {
    delete g_pretended.exchange(nullptr);
}

}  // namespace soundhud::as_user
