#include "rules/volume_limit.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "core/log.h"

namespace soundhud::rules {

namespace {

constexpr double kBudget = 100, kRegain = 2;        // turns, and how many come back in a second
constexpr double kSmallTurn = 1 / 16.0;             // what it costs to undo a step of the keyboard
constexpr float kSmall = 0.031f;                    // how far above the limit that is
constexpr double kBetween = 0.02;                   // seconds between two turns at least
constexpr double kFirstQuiet = 0.3, kMostQuiet = 10;  // seconds
constexpr double kTellAt = 2;     // a moment this long is not a hand on a slider any more
constexpr double kCalm = 30;      // a limit that has held this long holds
constexpr float kSame = 0.0015f;  // volumes that are the same, as devices round them

int PercentOf(float volume) { return static_cast<int>(std::lround(volume * 100)); }
bool Same(float a, float b) { return std::fabs(a - b) < kSame; }

// The earlier of two; 0 is never.
void Sooner(double* again, double in) {
    in = std::max(in, 0.001);
    *again = *again > 0 ? std::min(*again, in) : in;
}

}  // namespace

void VolumeLimit::Set(const std::wstring& device, int percent, const std::wstring& name) {
    if (percent >= kNone) {
        limits_.erase(device);
    } else {
        Limit& limit = limits_[device];
        limit.percent = std::max(percent, kLeast);
        if (!name.empty()) limit.name = name;
    }
    if (trying_) devices_[device].lowered = true;
    if (const auto d = devices_.find(device); d != devices_.end()) {
        d->second.nearest.reset();
        d->second.refused.reset();
        d->second.counted = -1;  // another limit, another try
    }
}

void VolumeLimit::Choose(const std::wstring& device, int percent, const audio::OutputList& all) {
    const auto there = [&all](const std::wstring& id) { return std::ranges::find(all, id, &audio::OutputDevice::id); };
    const auto found = there(device);
    const std::wstring name = found == all.end() ? std::wstring() : audio::OutputName(*found, all);
    const auto own = limits_.find(device);
    const std::wstring before = own == limits_.end() ? std::wstring() : own->second.name;
    Set(device, percent, name);
    if (all.empty()) return;  // who is there is not known yet
    for (auto it = limits_.begin(); it != limits_.end();) {
        auto& [id, limit] = *it;
        if (id == device || limit.name.empty() || (limit.name != name && limit.name != before) || there(id) != all.end()) {
            ++it;
        } else if (percent >= kNone) {
            it = limits_.erase(it);
        } else {
            limit.percent = std::max(percent, kLeast);
            ++it;
        }
    }
}

int VolumeLimit::Of(const std::wstring& device) const {
    const auto it = limits_.find(device);
    return it == limits_.end() ? kNone : it->second.percent;
}

bool VolumeLimit::Recognise(const audio::OutputList& all) {
    // Should several on record be taken for the same device, the strictest is the one that counts.
    std::vector<std::pair<int, std::wstring>> strictest;
    for (const auto& [id, limit] : limits_) strictest.emplace_back(limit.percent, id);
    std::ranges::sort(strictest);
    bool changed = false;
    for (const auto& [percent, id] : strictest) {
        std::wstring& name = limits_[id].name;
        const audio::Device* device = audio::Meant(id, name, all);
        if (!device) continue;
        if (device->id == id) {
            if (!name.empty()) continue;
            name = audio::OutputName(*device, all);
            changed |= !name.empty();
        } else if (!limits_.contains(device->id)) {
            // This may be the device that the limit was set for, or another of its kind while that one is away.
            Log(L"rules: the limit of %ls holds for %ls as well as for %ls", name.c_str(), device->id.c_str(), id.c_str());
            limits_[device->id] = limits_[id];
            changed = true;
        }
    }
    return changed;
}

void VolumeLimit::SetTrying(bool trying) {
    trying_ = trying;
    if (!trying)
        for (auto& [id, d] : devices_) d.before.reset(), d.lowered = false;
}

void VolumeLimit::Refill(Device& d, double awake) const {
    if (d.counted < 0 || awake - d.put >= kCalm) {
        d.left = kBudget;
        d.quiet = 0;
        d.told = false;
    } else {
        d.left = std::min(kBudget, d.left + (awake - d.counted) * kRegain);
    }
    d.counted = awake;
}

VolumeLimit::Step VolumeLimit::Look(const DeviceSounds& now, double awake) {
    Step step;
    for (const DeviceSound& sound : now.devices) {
        const int limit = Of(sound.id);
        const auto known = devices_.find(sound.id);
        if (limit >= kNone && known == devices_.end()) continue;
        Device& d = known == devices_.end() ? devices_[sound.id] : known->second;
        if (now.applied < d.ticket) continue;

        const float most = limit / 100.0f;
        if (!d.answered) {
            d.answered = true;
            if (now.failed) d.refused = sound.volume;
            else d.set = sound.volume;
            // Read right after it was set, so this is what the device takes for it.
            if (!now.failed && PercentOf(sound.volume) > limit && sound.volume <= most + kSmall) d.nearest = sound.volume;
        }
        if (!Same(sound.volume, d.seen)) {
            d.moved = awake;
            d.seen = sound.volume;
            if (d.before && !Same(sound.volume, d.set)) d.before.reset();  // somebody has another wish now
            d.refused.reset();
        }
        const bool lowered = std::exchange(d.lowered, false);
        if (d.refused) continue;

        const bool fits = PercentOf(sound.volume) <= limit || (d.nearest && sound.volume <= *d.nearest + kSame);
        if (fits) {
            if (!d.before) continue;
            // The limit has gone up again: so does what it had taken.
            const float back = std::min(*d.before, most);
            if (back > sound.volume + kSame) step.changes.push_back({.device = sound.id, .volume = back, .from = sound.volume});
            else if (Same(sound.volume, *d.before)) d.before.reset();
            continue;
        }

        if (lowered && !d.before) d.before = sound.volume;
        Refill(d, awake);
        const double cost = sound.volume <= most + kSmall ? kSmallTurn : 1;
        if (d.quiet > 0) {
            if (const double wait = d.quiet - (awake - d.moved); wait > 0) {
                Sooner(&step.again, wait);
                continue;
            }
            // It may not last this time either.
            d.quiet = std::min(d.quiet * 2, kMostQuiet);
            if (d.quiet > kTellAt && !std::exchange(d.told, true)) step.overridden = sound.id;
        } else if (d.left < cost) {
            d.quiet = kFirstQuiet;
            Sooner(&step.again, d.quiet - (awake - d.moved));
            continue;
        } else if (const double wait = kBetween - (awake - d.put); wait > 0) {
            Sooner(&step.again, wait);
            continue;
        } else {
            d.left -= cost;
        }
        d.put = awake;
        step.changes.push_back({.device = sound.id, .volume = most, .from = sound.volume});
    }
    // What is neither limited nor waiting for something back is forgotten.
    std::erase_if(devices_, [this](const auto& entry) { return !entry.second.before && !limits_.contains(entry.first); });
    return step;
}

void VolumeLimit::Asked(const Step& step, uint64_t ticket) {
    for (const SoundChange& c : step.changes) {
        Device& d = devices_[c.device];
        d.ticket = ticket;
        d.answered = false;
        d.set = c.volume.value_or(-1.0f);
    }
}

int FirstLimit(int percent) {
    return std::clamp(percent, 50, 80);
}

}  // namespace soundhud::rules
