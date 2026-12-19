// Which programs have been heard before. A new one is set to the volume for new apps once, the first time it is there.
//
// Windows keeps a list of its own: in the user's registry there is an entry for every program that ever had a session, under
// its identifier, since that is where the volumes of sessions are. It is not documented, so it only helps: what has been
// seen here is kept as well, as a hash for each program, which is enough to recognise it.
#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

#include "core/json.h"

namespace soundhud::rules {

class KnownPrograms {
public:
    static constexpr size_t kMost = 4000;

    // By ProgramIn(identifier). What has no name is never new.
    bool Knows(const std::wstring& program) const { return program.empty() || set_.contains(HashFor(program)); }
    // True when it was not known.
    bool Add(const std::wstring& program);
    void Add(const std::vector<std::wstring>& programs);
    size_t Size() const { return order_.size(); }

    // One text, eight digits for each.
    json::Value Save() const;
    void Load(const json::Value& saved);

private:
    static uint32_t HashFor(const std::wstring& program);
    bool Put(uint32_t hash);

    std::unordered_set<uint32_t> set_;
    std::vector<uint32_t> order_;  // as they came
};

// The programs in Windows' list, below this key of the registry (HKEY_CURRENT_USER). Takes some milliseconds. Empty where
// Windows has no such list.
std::vector<std::wstring> ProgramsWindowsHasHeard(HKEY user);

}  // namespace soundhud::rules
