// The volumes that programs have been set to, for when they start again. Holds them and decides nothing.
#pragma once

#include <list>
#include <optional>
#include <string>

#include "core/json.h"

namespace soundhud::rules {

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

// The programs that have been set to a volume for now, and what each had before: until that is given back, or somebody
// wants something else. They outlive SoundHUD as whoever has set them does.
class ForNowVolumes {
public:
    static constexpr size_t kMost = KeptVolumes::kMost;
    struct Entry {
        std::wstring id;
        float volume = 1, before = 1;
    };

    const Entry* Find(const std::wstring& id) const;
    void Set(Entry entry);
    bool Drop(const std::wstring& id);
    size_t Size() const { return all_.size(); }

    json::Value Save() const;
    void Load(const json::Value& saved);

private:
    std::list<Entry> all_;  // the last one set first
};

}  // namespace soundhud::rules
