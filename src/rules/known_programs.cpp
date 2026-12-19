#include "rules/known_programs.h"

#include <algorithm>

#include "core/log.h"
#include "rules/program_id.h"

namespace soundhud::rules {

namespace {

constexpr wchar_t kStore[] = L"Software\\Microsoft\\Internet Explorer\\LowRegistry\\Audio\\PolicyConfig\\PropertyStore";

}  // namespace

uint32_t KnownPrograms::HashFor(const std::wstring& program) { return HashOf(program); }

bool KnownPrograms::Put(uint32_t hash) {
    if (!set_.insert(hash).second) return false;
    order_.push_back(hash);
    if (order_.size() > kMost) {
        set_.erase(order_.front());
        order_.erase(order_.begin());
    }
    return true;
}

bool KnownPrograms::Add(const std::wstring& program) { return !program.empty() && Put(HashFor(program)); }

void KnownPrograms::Add(const std::vector<std::wstring>& programs) {
    for (const std::wstring& p : programs) Add(p);
}

json::Value KnownPrograms::Save() const {
    std::wstring all;
    all.reserve(order_.size() * 8);
    for (const uint32_t hash : order_) all += Fmt(L"%08x", hash);
    return all;
}

void KnownPrograms::Load(const json::Value& saved) {
    set_.clear();
    order_.clear();
    const std::wstring all = saved.AsString();
    for (size_t i = 0; i + 8 <= all.size(); i += 8) {
        wchar_t* end = nullptr;
        const std::wstring one = all.substr(i, 8);
        const unsigned long hash = wcstoul(one.c_str(), &end, 16);
        if (end == one.c_str() + 8) Put(static_cast<uint32_t>(hash));
    }
}

std::vector<std::wstring> ProgramsWindowsHasHeard(HKEY user) {
    std::vector<std::wstring> found;
    HKEY store = nullptr;
    if (RegOpenKeyExW(user, kStore, 0, KEY_READ, &store) != ERROR_SUCCESS) return found;
    wchar_t name[256];
    for (DWORD i = 0;; ++i) {
        DWORD length = ARRAYSIZE(name);
        const LSTATUS result = RegEnumKeyExW(store, i, name, &length, nullptr, nullptr, nullptr, nullptr);
        if (result == ERROR_NO_MORE_ITEMS) break;
        if (result != ERROR_SUCCESS) continue;
        wchar_t identifier[1024];
        DWORD size = sizeof(identifier);
        if (RegGetValueW(store, name, nullptr, RRF_RT_REG_SZ, nullptr, identifier, &size) != ERROR_SUCCESS) continue;
        if (std::wstring program = ProgramIn(identifier); !program.empty()) found.push_back(std::move(program));
    }
    RegCloseKey(store);
    std::ranges::sort(found);
    found.erase(std::ranges::unique(found).begin(), found.end());
    return found;
}

}  // namespace soundhud::rules
