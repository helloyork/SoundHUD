#include "rules/app_volumes.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "core/log.h"
#include "rules/program_id.h"

namespace soundhud::rules {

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

// Somebody wants this volume, so it is not for now any more.
bool AppVolumes::Want(const std::wstring& id, float volume) {
    if (id.empty()) return false;
    const bool over = forNow.Drop(id);
    if (!keep_) return over;
    return (volume < kNothing ? kept.Drop(id) : kept.Keep(id, volume)) || over;
}

bool AppVolumes::IsForNow(const std::wstring& id, float volume) const {
    const ForNowVolumes::Entry* lent = forNow.Find(id);
    return lent && Same(lent->volume, volume);
}

// `was` is its volume until now, and `followed` whether its changes have been followed. True when it has with this what it
// had before, and nothing is for now any more.
bool AppVolumes::Lend(const std::wstring& id, float volume, float was, bool followed) {
    if (id.empty()) return false;
    // Another session of the same program has just got back what it had, so this one does as well.
    if (given_.contains(id)) return true;
    float before = was;
    // A wish of somebody's in between would have ended the first one, so what it was before that still holds.
    if (const ForNowVolumes::Entry* lent = forNow.Find(id); lent && (followed || Same(was, lent->volume))) before = lent->before;
    // It has the volume already, and nobody here has seen it without.
    else if (Same(was, volume)) before = kept.Find(id).value_or(1.0f);
    if (Same(volume, before)) {
        forNow.Drop(id);
        given_.insert(id);
        return true;
    }
    forNow.Set({id, volume, before});
    return false;
}

bool AppVolumes::Lend(Session& s, const Told& told, float was, double now) {
    const bool back = Lend(s.id, told.volume, was, true);
    s.volume = told.volume;
    s.ticket = told.ticket;
    s.moved.reset();
    s.undone = 0;
    // A program that has started with what was for now, and gets its own volume back: it is held to that like any other.
    s.held = back && now - s.since < kFirst ? s.given : std::nullopt;
    return !s.id.empty();
}

AppVolumes::Step AppVolumes::Look(const audio::Listing& list, double now) {
    Step step;
    given_.clear();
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
            // Whoever sets volumes for now may have seen it first. If it is something else by now, that is over.
            std::optional<Told> told;
            if (const auto t = told_.find(s.instance); t != told_.end()) {
                if (list.applied < t->second.ticket || Same(s.volume, t->second.volume)) told = t->second;
                told_.erase(t);
            }
            if (first_) {
                n.since = now - kFirst;
                if (told) {
                    step.news |= Lend(n, *told, s.volume, now);
                } else if (!IsForNow(n.id, s.volume)) {
                    step.news |= forNow.Drop(n.id);  // somebody has changed it while nobody was looking
                    if (keep_ && s.volume >= kNothing && s.volume < kFull && !kept.Find(n.id)) step.news |= Want(n.id, s.volume);
                }
                continue;
            }
            if (keep_) n.given = kept.Find(n.id);
            // One that Windows gives another volume than 100 % has been set to it before.
            if (!n.given && start_ < kAsIs && unheard && s.volume >= kFull) {
                n.given = start_ / 100.0f;
                step.news |= Want(n.id, *n.given);
                Log(L"rules: %ls is new", s.name.c_str());
            }
            if (told) {
                step.news |= Lend(n, *told, n.given.value_or(s.volume), now);
                continue;
            }
            n.held = n.given;
            // It gets what it is to have, whatever was for now when it was last there.
            if (n.held) step.news |= forNow.Drop(n.id);
            // Windows has that from an earlier time, so it is somebody's wish: if the program leaves it at that.
            if (keep_ && !n.held && s.volume >= kNothing && s.volume < kFull && !IsForNow(n.id, s.volume)) {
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
    std::erase_if(told_, [&](const auto& t) { return t.second.ticket <= list.applied; });  // it has gone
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
        if (now - s.since < kFirst) s.given = s.held = s.volume, s.undone = 0;
        news |= Want(s.id, s.volume);
    }
    return news;
}

bool AppVolumes::ForNow(const std::vector<audio::Change>& changes, uint64_t ticket, double now) {
    bool news = false;
    given_.clear();
    for (const audio::Change& c : changes) {
        if (!c.volume) continue;
        const auto it = sessions_.find(c.instance);
        if (it == sessions_.end()) {
            told_[c.instance] = {*c.volume, ticket};
            continue;
        }
        Session& s = it->second;
        const bool young = now - s.since < kFirst;
        // Somebody has changed it a moment ago. That it did not stand for longer is not their doing.
        if (s.moved && !young) news |= Want(s.id, s.volume);
        news |= Lend(s, {*c.volume, ticket}, young && s.given ? *s.given : s.volume, now);
    }
    return news;
}

bool AppVolumes::ForNow(const std::vector<audio::Change>& changes, const audio::Listing& sessions) {
    // Of several sessions of one program, the one that is to be the loudest.
    struct Turned {
        float volume = -1, was = 0;
    };
    std::map<std::wstring, Turned> programs;
    for (const audio::Change& c : changes) {
        const auto s = std::ranges::find(sessions.sessions, c.instance, &audio::Session::instance);
        if (!c.volume || s == sessions.sessions.end() || s->system) continue;
        if (Turned& t = programs[VolumeId(*s)]; *c.volume > t.volume) t = {*c.volume, s->volume};
    }
    programs.erase(L"");
    given_.clear();
    for (const auto& [id, turned] : programs) Lend(id, turned.volume, turned.was, false);
    return !programs.empty();
}

std::optional<float> AppVolumes::AtStart(const audio::Session& s) {
    if (!On() || s.system) return std::nullopt;
    if (const auto it = sessions_.find(s.instance); it != sessions_.end()) return it->second.given;
    if (first_) return std::nullopt;  // it is there already
    if (keep_)
        if (const std::optional<float> volume = kept.Find(VolumeId(s))) return volume;
    if (start_ < kAsIs && s.volume >= kFull && !known.Knows(ProgramIn(s.identifier))) return start_ / 100.0f;
    return std::nullopt;
}

}  // namespace soundhud::rules
