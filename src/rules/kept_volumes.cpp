#include "rules/kept_volumes.h"

#include <algorithm>
#include <cmath>

namespace mixbar::rules {

std::optional<float> KeptVolumes::Find(const std::wstring& id) {
    const auto it = std::ranges::find(all_, id, &Entry::id);
    if (it == all_.end()) return std::nullopt;
    all_.splice(all_.begin(), all_, it);
    return all_.front().volume;
}

bool KeptVolumes::Keep(const std::wstring& id, float volume) {
    if (id.empty()) return false;
    const std::optional<float> was = Find(id);
    if (!was) all_.push_front({id, volume});
    all_.front().volume = volume;
    while (all_.size() > kMost) all_.pop_back();
    return !was || *was != volume;
}

bool KeptVolumes::Drop(const std::wstring& id) {
    return std::erase_if(all_, [&](const Entry& e) { return e.id == id; }) > 0;
}

json::Value KeptVolumes::Save() const {
    json::Value list = json::Value::Array();
    for (const Entry& e : all_) {
        json::Value one = json::Value::Object();
        one.Set(L"app", e.id);
        one.Set(L"volume", std::round(e.volume * 1000.0) / 1000.0);
        list.Append(std::move(one));
    }
    return list;
}

void KeptVolumes::Load(const json::Value& saved) {
    all_.clear();
    for (const json::Value& one : saved.Items()) {
        const std::wstring id = one[L"app"].AsString();
        const double volume = one[L"volume"].AsNumber(-1);
        if (id.empty() || !(volume > 0 && volume <= 1) || all_.size() >= kMost) continue;
        if (std::ranges::find(all_, id, &Entry::id) == all_.end()) all_.push_back({id, static_cast<float>(volume)});
    }
}

}  // namespace mixbar::rules
