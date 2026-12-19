#include "rules/app_sounds.h"

#include <windows.h>

#include <shlobj.h>
#include <shlwapi.h>

#include <algorithm>
#include <map>
#include <mutex>

#include "audio/programs.h"
#include "core/as_user.h"
#include "core/log.h"
#include "core/reach.h"
#include "core/start.h"

namespace soundhud::rules {

namespace {

constexpr wchar_t kSettings[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Notifications\\Settings";
constexpr wchar_t kSound[] = L"SoundFile";

struct Key {
    HKEY key = nullptr;
    ~Key() {
        if (key) RegCloseKey(key);
    }
    HKEY* operator&() { return &key; }
    operator HKEY() const { return key; }
};

std::wstring TextIn(HKEY key, const std::wstring& path, const wchar_t* value) {
    wchar_t text[1024];
    DWORD size = sizeof(text);
    return RegGetValueW(key, path.c_str(), value, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr, text, &size) == ERROR_SUCCESS ? text : L"";
}

// "{6D809377-…}\Tailscale\tailscale-ipn.exe", as Windows writes paths below one of its folders.
std::wstring WholePath(std::wstring path) {
    std::ranges::replace(path, L'/', L'\\');
    GUID folder;
    const size_t end = path.find(L'}');
    if (path.empty() || path[0] != L'{' || end == std::wstring::npos || FAILED(CLSIDFromString(path.substr(0, end + 1).c_str(), &folder))) return path;
    PWSTR at = nullptr;
    const HRESULT result = SHGetKnownFolderPath(folder, KF_FLAG_DONT_VERIFY, nullptr, &at);
    std::wstring whole = SUCCEEDED(result) && at ? at + path.substr(end + 1) : L"";
    CoTaskMemFree(at);
    return whole;
}

bool IsProgram(const std::wstring& path) {
    if (path.size() < 8 || path[1] != L':' || _wcsicmp(path.c_str() + path.size() - 4, L".exe")) return false;
    const as_user::Scope user;
    return user && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool InWindows(const std::wstring& path) {
    wchar_t windows[MAX_PATH] = L"";
    const UINT length = GetSystemWindowsDirectoryW(windows, MAX_PATH);
    return length && !_wcsnicmp(path.c_str(), windows, length);
}

SenderFace OfFile(const std::wstring& path) {
    return IsProgram(path) ? SenderFace{audio::FriendlyName(path), path} : SenderFace{};
}

SenderFace Find(const std::wstring& id) {
    if (std::wstring name = start::NameOf(id); !name.empty()) return {std::move(name), start::kApps + id};
    // A web app of Edge's: <Edge>!https://example.com/.
    if (const size_t at = id.find(L"!https://"); at != std::wstring::npos) {
        const std::wstring site = id.substr(at + 9);
        return {site.substr(0, site.find(L'/')), std::wstring(start::kApps) + L"MSEdge"};
    }
    // What the app has registered for its notifications.
    for (HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) {
        const std::wstring name = TextIn(root, L"Software\\Classes\\AppUserModelId\\" + id, L"DisplayName");
        wchar_t text[256] = L"";
        if (name.starts_with(L"@") || name.starts_with(L"ms-resource:")) {
            // The texts of Windows itself. Those of the user's registry could name any DLL to look for them in.
            if (root != HKEY_LOCAL_MACHINE || FAILED(SHLoadIndirectString(name.c_str(), text, ARRAYSIZE(text), nullptr))) continue;
        } else if (!name.empty()) {
            return {name, {}};
        }
        if (*text) return {text, {}};
    }
    // A program that has no id has its path for one; and the icons in the notification area have a number.
    static constexpr std::wstring_view kTray = L"NotifyIconGeneratedAumid_";
    if (!id.starts_with(kTray)) return OfFile(WholePath(id));
    const std::wstring path = WholePath(TextIn(HKEY_CURRENT_USER, L"Control Panel\\NotifyIconSettings\\" + id.substr(kTray.size()), L"ExecutablePath"));
    // Of Windows' own, most have never had an icon that anybody knows: hosts of other things, and prompts.
    return InWindows(path) ? SenderFace{} : OfFile(path);
}

SenderFace FaceOf(const std::wstring& id) {
    static std::mutex lock;
    static std::map<std::wstring, SenderFace> known;
    {
        std::lock_guard<std::mutex> hold(lock);
        if (const auto it = known.find(id); it != known.end()) return it->second;
    }
    SenderFace face = Find(id);
    std::lock_guard<std::mutex> hold(lock);
    return known.emplace(id, std::move(face)).first->second;
}

// The senders below a key; `path` is how to get there from the first one, and ends in a backslash.
void AddSenders(HKEY key, const std::wstring& path, std::vector<Sender>& senders) {
    wchar_t name[256];
    for (DWORD i = 0;; ++i) {
        DWORD length = ARRAYSIZE(name);
        const LSTATUS result = RegEnumKeyExW(key, i, name, &length, nullptr, nullptr, nullptr, nullptr);
        if (result == ERROR_NO_MORE_ITEMS) break;
        Key one;
        DWORD below = 0, values = 0;
        if (result != ERROR_SUCCESS || RegOpenKeyExW(key, name, 0, KEY_READ, &one) != ERROR_SUCCESS ||
            RegQueryInfoKeyW(one, nullptr, nullptr, nullptr, &below, nullptr, nullptr, &values, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            continue;
        const std::wstring id = path + name;
        // One without values that has others below it is a folder of their path, and nobody's.
        if (values || !below) {
            DWORD on = 1, size = sizeof(on);
            wchar_t sound[2] = L"";
            if (RegGetValueW(one, nullptr, L"Enabled", RRF_RT_REG_DWORD, nullptr, &on, &size) != ERROR_SUCCESS || on) {
                size = sizeof(sound);
                const LSTATUS read = RegGetValueW(one, nullptr, kSound, RRF_RT_REG_SZ, nullptr, sound, &size);
                senders.push_back({id, read != ERROR_SUCCESS || *sound});  // one that does not fit is not empty
            }
        }
        if (below && id.size() < MAX_PATH) AddSenders(one, id + L"\\", senders);
    }
}

}  // namespace

std::vector<Sender> ReadSenders(HKEY user) {
    std::vector<Sender> senders;
    Key all;
    const as_user::Scope scope;
    if (scope && RegOpenKeyExW(user, kSettings, 0, KEY_READ, &all) == ERROR_SUCCESS) AddSenders(all, L"", senders);
    return senders;
}

bool WriteSound(HKEY user, const std::wstring& id, bool on) {
    if (id.empty() || id.front() == L'\\' || id.back() == L'\\') return false;
    Key key;
    {
        const as_user::Scope scope;
        if (!scope || RegOpenKeyExW(user, (std::wstring(kSettings) + L"\\" + id).c_str(), 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return false;
    }
    if (!on) return RegSetValueExW(key, kSound, 0, REG_SZ, reinterpret_cast<const BYTE*>(L""), sizeof(wchar_t)) == ERROR_SUCCESS;
    const LSTATUS result = RegDeleteValueW(key, kSound);
    return result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
}

std::vector<AppSound> ToShow(const std::vector<std::pair<Sender, SenderFace>>& senders) {
    const auto compare = [](const std::wstring& a, const std::wstring& b) {
        return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE | SORT_DIGITSASNUMBERS, a.c_str(), -1, b.c_str(), -1, nullptr, nullptr, 0);
    };
    std::vector<AppSound> apps;
    for (const auto& [sender, face] : senders) {
        if (face.name.empty()) continue;
        const auto same = std::ranges::find_if(apps, [&](const AppSound& a) { return compare(a.name, face.name) == CSTR_EQUAL; });
        if (same == apps.end()) {
            apps.push_back({{sender.id}, face.name, face.picture, sender.sound});
            continue;
        }
        same->ids.push_back(sender.id);
        same->on |= sender.sound;
        if (same->picture.empty()) same->picture = face.picture;
    }
    std::ranges::sort(apps, [&](const AppSound& a, const AppSound& b) { return compare(a.name, b.name) == CSTR_LESS_THAN; });
    return apps;
}

std::vector<AppSound> ReadAppSounds() {
    std::vector<std::pair<Sender, SenderFace>> senders;
    for (Sender& s : ReadSenders(HKEY_CURRENT_USER)) {
        SenderFace face = FaceOf(s.id);
        senders.emplace_back(std::move(s), std::move(face));
    }
    return ToShow(senders);
}

bool SwitchAppSound(const std::vector<std::wstring>& ids, bool on) {
    if (!MayChangeNotifications()) return false;
    bool all = !ids.empty();
    for (const std::wstring& id : ids) {
        const bool done = WriteSound(HKEY_CURRENT_USER, id, on);
        if (!done) Log(L"rules: could not switch the sound of %ls", id.c_str());
        all &= done;
    }
    return all;
}

}  // namespace soundhud::rules
