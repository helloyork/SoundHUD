#include "rules/kept_volumes.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace soundhud::rules {

namespace {

double Rounded(float volume) { return std::round(volume * 1000.0) / 1000.0; }
bool IsVolume(double v) { return v >= 0 && v <= 1; }

}  // namespace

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
        one.Set(L"volume", Rounded(e.volume));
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

const ForNowVolumes::Entry* ForNowVolumes::Find(const std::wstring& id) const {
    const auto it = std::ranges::find(all_, id, &Entry::id);
    return it == all_.end() ? nullptr : &*it;
}

void ForNowVolumes::Set(Entry entry) {
    Drop(entry.id);
    all_.push_front(std::move(entry));
    while (all_.size() > kMost) all_.pop_back();
}

bool ForNowVolumes::Drop(const std::wstring& id) {
    return std::erase_if(all_, [&](const Entry& e) { return e.id == id; }) > 0;
}

json::Value ForNowVolumes::Save() const {
    json::Value list = json::Value::Array();
    for (const Entry& e : all_) {
        json::Value one = json::Value::Object();
        one.Set(L"app", e.id);
        one.Set(L"volume", Rounded(e.volume));
        one.Set(L"before", Rounded(e.before));
        list.Append(std::move(one));
    }
    return list;
}

void ForNowVolumes::Load(const json::Value& saved) {
    all_.clear();
    for (const json::Value& one : saved.Items()) {
        const std::wstring id = one[L"app"].AsString();
        const double volume = one[L"volume"].AsNumber(-1), before = one[L"before"].AsNumber(-1);
        if (id.empty() || !IsVolume(volume) || !IsVolume(before) || all_.size() >= kMost || Find(id)) continue;
        all_.push_back({id, static_cast<float>(volume), static_cast<float>(before)});
    }
}

}  // namespace soundhud::rules
