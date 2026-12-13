// The volumes that programs have been set to, for when they start again. Holds them and decides nothing.
#pragma once

#include <list>
#include <optional>
#include <string>

#include "core/json.h"

namespace mixbar::rules {

class KeptVolumes {
public:
    static constexpr size_t kMost = 200;  // the ones that have not been seen for the longest time go

    // `id` as from VolumeId. Looking one up makes it the last that was seen.
    std::optional<float> Find(const std::wstring& id);
    // True when that is news.
    bool Keep(const std::wstring& id, float volume);
    bool Drop(const std::wstring& id);
    void Clear() { all_.clear(); }
    size_t Size() const { return all_.size(); }

    json::Value Save() const;
    void Load(const json::Value& saved);

private:
    struct Entry {
        std::wstring id;
        float volume = 1;
    };
    std::list<Entry> all_;  // the last one seen first
};

}  // namespace mixbar::rules
