#include "rules/app_volumes.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "core/log.h"
#include "rules/program_id.h"

namespace mixbar::rules {

namespace {

constexpr float kSame = 0.002f, kFull = 0.995f, kNothing = 0.005f;

bool Same(float a, float b) { return std::fabs(a - b) < kSame; }

void Sooner(double* again, double in) {
    in = std::max(in, 0.001);
    *again = *again > 0 ? std::min(*again, in) : in;
}

}  // namespace

void AppVolumes::Keep(bool on) {
    if (on == keep_) return;
    keep_ = on;
    if (!on) kept.Clear();
    Forget();
}

void AppVolumes::StartAt(int percent) {
    const bool was = start_ < kAsIs;
    start_ = std::clamp(percent, 1, kAsIs);
    if (was != (start_ < kAsIs)) Forget();
}

void AppVolumes::Forget() {
    sessions_.clear();
    first_ = true;
}

bool AppVolumes::Want(const std::wstring& id, float volume) {
    if (!keep_ || id.empty()) return false;
    return volume < kNothing ? kept.Drop(id) : kept.Keep(id, volume);
}

AppVolumes::Step AppVolumes::Look(const audio::Listing& list, double now) {
    Step step;
    if (!On()) return step;
    std::set<std::wstring> there;
    for (const audio::Session& s : list.sessions) {
        if (s.system) continue;
        there.insert(s.instance);
        const auto it = sessions_.find(s.instance);
        if (it == sessions_.end()) {
            Session& n = sessions_[s.instance];
            n = {.id = VolumeId(s), .program = ProgramIn(s.identifier), .since = now, .volume = s.volume};
            const bool unheard = !known.Knows(n.program);
            if (start_ < kAsIs) step.news |= known.Add(n.program);
            if (first_) {
                n.since = now - kFirst;
                if (keep_ && s.volume >= kNothing && s.volume < kFull && !kept.Find(n.id)) step.news |= Want(n.id, s.volume);
                continue;
            }
            if (keep_) n.held = kept.Find(n.id);
            // One that Windows gives another volume than 100 % has been set to it before.
            if (!n.held && start_ < kAsIs && unheard && s.volume >= kFull) {
                n.held = start_ / 100.0f;
                step.news |= Want(n.id, *n.held);
                Log(L"rules: %ls is new", s.name.c_str());
            }
            // Windows has that from an earlier time, so it is somebody's wish: if the program leaves it at that.
            if (keep_ && !n.held && s.volume >= kNothing && s.volume < kFull) {
                n.moved = now;
                Sooner(&step.again, kStands);
            }
            if (!n.held || Same(*n.held, s.volume)) continue;
            Log(L"rules: %ls starts at %.0f %%, set to %.0f %%", s.name.c_str(), s.volume * 100, *n.held * 100);
            n.volume = *n.held;
            step.changes.push_back({.instance = s.instance, .volume = n.held});
            continue;
        }

        Session& k = it->second;
        if (list.applied < k.ticket) continue;
        if (!Same(s.volume, k.volume)) {
            if (now - k.since < kFirst) {
                if (k.held && k.undone < kTimes) {
                    ++k.undone;
                    Log(L"rules: %ls sets itself to %.0f %%, back to %.0f %%", s.name.c_str(), s.volume * 100, *k.held * 100);
                    k.volume = *k.held;
                    step.changes.push_back({.instance = s.instance, .volume = k.held});
                    continue;
                }
                if (k.held) Log(L"rules: %ls insists on %.0f %%", s.name.c_str(), s.volume * 100);
                k.held.reset();
                k.moved.reset();
            } else {
                k.moved = now;
            }
            k.volume = s.volume;
        }
        if (!k.moved) continue;
        if (const double wait = kStands - (now - *k.moved); wait > 0) {
            Sooner(&step.again, wait);
            continue;
        }
        k.moved.reset();
        step.news |= Want(k.id, k.volume);
    }
    std::erase_if(sessions_, [&](const auto& s) { return !there.contains(s.first); });
    first_ = false;
    return step;
}

void AppVolumes::Asked(const Step& step, uint64_t ticket) {
    for (const audio::Change& c : step.changes)
        if (const auto it = sessions_.find(c.instance); it != sessions_.end()) it->second.ticket = ticket;
}

bool AppVolumes::ByHand(const std::vector<audio::Change>& changes, uint64_t ticket, double now) {
    bool news = false;
    for (const audio::Change& c : changes) {
        const auto it = sessions_.find(c.instance);
        if (!c.volume || it == sessions_.end()) continue;
        Session& s = it->second;
        s.volume = *c.volume;
        s.ticket = ticket;
        s.moved.reset();
        if (now - s.since < kFirst) s.held = s.volume, s.undone = 0;
        news |= Want(s.id, s.volume);
    }
    return news;
}

}  // namespace mixbar::rules
