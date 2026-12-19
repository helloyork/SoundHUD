#include "rules/program_id.h"

#include <windows.h>

#include <algorithm>

namespace soundhud::rules {

namespace {

bool IsDigit(wchar_t c) { return c >= L'0' && c <= L'9'; }

std::wstring FileName(const std::wstring& path) { return path.substr(path.find_last_of(L'\\') + 1); }

}  // namespace

std::wstring WithoutVersions(std::wstring path) {
    CharLowerBuffW(path.data(), static_cast<DWORD>(path.size()));
    const size_t file = path.find_last_of(L'\\');
    if (file == std::wstring::npos) return path;
    std::wstring out;
    for (size_t i = 0; i < file;) {
        if (!IsDigit(path[i])) {
            out += path[i++];
            continue;
        }
        size_t end = i;
        bool dot = false;
        while (end < file && (IsDigit(path[end]) || (path[end] == L'.' && end + 1 < file && IsDigit(path[end + 1])))) dot |= path[end++] == L'.';
        if (dot) out += L'#';
        else out.append(path, i, end - i);
        i = end;
    }
    return out + path.substr(file);
}

std::wstring ProgramIn(const std::wstring& identifier) {
    const size_t bar = identifier.find(L'|'), end = identifier.rfind(L"%b");
    if (bar == std::wstring::npos || end == std::wstring::npos || end <= bar + 1) return {};
    std::wstring path = WithoutVersions(identifier.substr(bar + 1, end - bar - 1));
    static constexpr std::wstring_view kVolume = L"\\device\\harddiskvolume";
    if (path.starts_with(kVolume)) {
        size_t rest = kVolume.size();
        while (rest < path.size() && IsDigit(path[rest])) ++rest;
        path.erase(0, rest);
    }
    return path;
}

std::wstring VolumeId(const audio::Session& s) {
    if (s.system || s.ownerPath.empty()) return {};
    std::wstring id = s.device + L"|" + WithoutVersions(s.ownerPath);
    // What plays for it, when that is another program: the runtime that many apps share.
    const std::wstring plays = WithoutVersions(s.path);
    if (const std::wstring file = FileName(plays); !file.empty() && file != FileName(id)) id += L"|" + file;
    // Programs may number their sessions. Nearly none does.
    const size_t number = s.identifier.rfind(L"%b{");
    if (number != std::wstring::npos) {
        const std::wstring guid = s.identifier.substr(number + 2);
        if (guid.find_first_not_of(L"{}0-") != std::wstring::npos) id += L"|" + guid;
    }
    return id;
}

uint32_t HashOf(const std::wstring& text) {
    uint32_t hash = 2166136261u;  // FNV-1a
    for (const wchar_t c : text)
        for (const uint32_t byte : {static_cast<uint32_t>(c) & 255, static_cast<uint32_t>(c) >> 8}) hash = (hash ^ byte) * 16777619u;
    return hash;
}

}  // namespace soundhud::rules
