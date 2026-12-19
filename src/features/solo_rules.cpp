#include "features/solo_rules.h"

#include <algorithm>
#include <tuple>
#include <utility>

namespace soundhud {

using audio::Change;
using audio::Session;

namespace {

// A session that will not be changed must not keep us asking for ever. The record stays, and the next
// start of SoundHUD tries again.
constexpr int kTries = 3;

}  // namespace

// ---------------------------------------------------------------- what is on

// Whoever is on has changed: every session is looked at as if for the first time, by what the records say about it.
void SoloRules::Again() {
    seen_.clear();
    tries_.clear();
}

void SoloRules::Start(const audio::Target& target, const std::wstring& program) {
    on_ = true;
    target_ = target;
    program_ = program;
    group_.reset();
    handsOffSolo_.clear();
    unmutedByHand_.clear();
    Again();
}

void SoloRules::StartForGroup(const audio::Target& target) {
    Start(target);
    group_ = Group{groups_, active_.value_or(AbGroup::A)};
}

void SoloRules::Stop() {
    on_ = false;
    group_.reset();
    Again();
}

void SoloRules::SwitchTo(AbGroup group) {
    active_ = group;
    handsOffAb_.clear();
    changedByHand_.clear();
    // What somebody has muted by hand meanwhile is ours from here on: it is heard again with its group, and after A/B.
    for (Record& r : records_) r.byHand = false;
    Again();
}

void SoloRules::EndAb() {
    active_.reset();
    Forget([](const Record& r) { return r.byHand || !r.changed; });
    handsOffAb_.clear();
    changedByHand_.clear();
    Again();
}

void SoloRules::SetGroups(AbGroups groups) {
    const AbGroups before = std::exchange(groups_, std::move(groups));
    if (!active_) return;
    if (group_) group_->groups = groups_;
    // Who has left its group goes back to how it was, and who has come over to the other one starts there anew.
    Forget([&](const Record& r) { return !groups_.Of(r.program) && (r.byHand || !r.changed); });
    const auto moved = [&](const std::wstring& program) { return before.Of(program) != groups_.Of(program); };
    for (Record& r : records_)
        if (moved(r.program)) r.byHand = false;
    std::erase_if(handsOffAb_, [&](const auto& e) { return moved(e.second); });
    std::erase_if(changedByHand_, [&](const auto& e) { return moved(e.first); });
    Again();
}

bool SoloRules::IsTarget(const Session& s) const {
    if (group_) return group_->groups.Of(s.program) == group_->which;
    return program_.empty() ? audio::BelongsTo(target_, s) : s.program == program_;
}

bool SoloRules::OfTheGroup(const Session& s) const {
    return active_ ? groups_.Of(s.program) == *active_ : ForGroup() && IsTarget(s);
}

SoloRules::Wanted SoloRules::WantedOf(const Session& s) const {
    if (on_ && !IsTarget(s)) return handsOffSolo_.count(s.instance) ? Wanted::AsItIs : Wanted::Silent;
    const std::optional<AbGroup> group = active_ ? groups_.Of(s.program) : std::nullopt;
    if (!group) return Wanted::AsItWas;
    if (handsOffAb_.count(s.instance)) return Wanted::AsItIs;
    return group == *active_ ? Wanted::Heard : Wanted::Silent;
}

// ---------------------------------------------------------------- the records

const SoloRules::Record* SoloRules::RecordOf(const std::wstring& instance) const {
    const auto it = std::find_if(records_.begin(), records_.end(), [&](const Record& r) { return r.instance == instance; });
    return it == records_.end() ? nullptr : &*it;
}
SoloRules::Record* SoloRules::RecordOf(const std::wstring& instance) {
    return const_cast<Record*>(std::as_const(*this).RecordOf(instance));
}

bool SoloRules::RecordedSibling(const std::wstring& identifier) const {
    return std::any_of(records_.begin(), records_.end(), [&](const Record& r) { return r.identifier == identifier; });
}

// What has to be done to a session some day because of us. There is a record of it; or it started under an identifier that
// we have changed: Windows gave it that mute, or gave it none.
SoloRules::Owed SoloRules::OwedTo(const Session& s) const {
    const auto owed = [](const Record& r) { return r.byHand || !r.changed ? Owed::Nothing : r.wasMuted ? Owed::Mute : Owed::Unmute; };
    if (const Record* own = RecordOf(s.instance)) return owed(*own);
    if (theirs_.count(s.instance)) return Owed::Nothing;
    Owed out = Owed::Nothing;
    for (const Record& r : records_) {
        if (r.identifier != s.identifier) continue;
        // Two apps can play from one executable. One that was muted says nothing about the other, and of two windows of one
        // app the one that could be heard counts: rather a sound too much than silence that nobody can explain.
        if (owed(r) == Owed::Unmute) return Owed::Unmute;
        if (owed(r) == Owed::Mute && r.program == s.program) out = Owed::Mute;
    }
    return out;
}

SoloRules::Record& SoloRules::AddRecord(const Session& s) {
    theirs_.erase(s.instance);
    if (Record* own = RecordOf(s.instance)) return *own;
    added_.insert(s.instance);
    records_.push_back({.identifier = s.identifier, .instance = s.instance, .path = s.path, .name = s.name, .program = s.program});
    return records_.back();
}

// The sessions themselves are none of ours from here on, whatever is still recorded of others with their identifier.
void SoloRules::Forget(const std::function<bool(const Record&)>& which) {
    const auto gone = std::stable_partition(records_.begin(), records_.end(), [&](const Record& r) { return !which(r); });
    const std::vector<Record> forgotten(gone, records_.end());
    records_.erase(gone, records_.end());
    for (const Record& r : forgotten)
        if (RecordedSibling(r.identifier)) theirs_[r.instance] = r.identifier;
}

void SoloRules::TakeOver(const std::vector<Session>& sessions) {
    std::set<std::wstring> there;
    for (const Session& s : sessions) there.insert(s.instance);
    for (const Session& s : sessions) {
        if (RecordOf(s.instance) || !Raised(s)) continue;
        const auto of = std::find_if(records_.begin(), records_.end(), [&](const Record& r) {
            return r.wasMuted && !r.byHand && r.changed && r.identifier == s.identifier && r.program == s.program;
        });
        if (of == records_.end()) continue;
        Record own = *of;
        own.instance = s.instance;
        if (there.count(of->instance)) records_.push_back(std::move(own));
        else *of = std::move(own);
    }
}

bool SoloRules::MuteUnderneath(const std::wstring& instance, bool muted) {
    Record* own = RecordOf(instance);
    // Once A/B is over there is only what is still to be muted again.
    if (!own || !(own->wasMuted || (active_ && groups_.Of(own->program)))) return false;
    own->wasMuted = muted;
    own->byHand = false;
    own->changed = true;  // until the next list says otherwise
    return true;
}

// ---------------------------------------------------------------- one list

std::vector<Change> SoloRules::Step(const std::vector<Session>& sessions, const std::set<std::wstring>& asked) {
    added_.clear();
    std::vector<Change> changes;
    std::vector<const Session*> giveBack;
    std::set<std::wstring> there, muted;
    for (const Session& s : sessions) there.insert(s.instance);
    if (!on_ && !active_) {
        for (const Session& s : sessions) giveBack.push_back(&s);
    } else {
        // Judged by the records there were before this list, so that the order of the list does not matter:
        // of two windows of one player, the one muted before Solo must not look like ours because the other
        // has just been recorded.
        std::vector<Owed> owed;
        for (const Session& s : sessions) owed.push_back(OwedTo(s));
        for (size_t i = 0; i < sessions.size(); ++i) {
            const Session& s = sessions[i];
            if (const auto seen = seen_.find(s.instance); seen != seen_.end()) LookAgain(s, std::exchange(seen->second, s.muted), there, &changes, &giveBack);
            else FirstLook(s, owed[i], &changes, &giveBack);
        }
        for (const Session& s : sessions)
            if (const Record* own = RecordOf(s.instance); own && !own->wasMuted && WantedOf(s) == Wanted::Silent) muted.insert(s.identifier);
    }
    GiveBack(giveBack, std::move(muted), there, asked, &changes);
    if (active_) Tidy(there);
    if (records_.empty() && !on_ && !active_) theirs_.clear();

    // Nobody is heard before everybody is silent who is not to be heard at the same time.
    std::stable_partition(changes.begin(), changes.end(), [](const Change& c) { return *c.muted; });
    for (const Session& s : sessions) {
        Record* own = Grouped(s) ? RecordOf(s.instance) : nullptr;
        if (!own || own->byHand) continue;
        const auto change = std::find_if(changes.begin(), changes.end(), [&](const Change& c) { return c.instance == s.instance; });
        own->changed = s.muted != own->wasMuted || asked.count(s.instance) || (change != changes.end() && *change->muted != own->wasMuted);
    }
    return changes;
}

void SoloRules::FirstLook(const Session& s, Owed owed, std::vector<Change>* changes, std::vector<const Session*>* giveBack) {
    const bool grouped = Grouped(s);
    Wanted wanted = WantedOf(s);
    // A program that somebody has changed by hand opens another session, and Windows has given it what they chose.
    if (wanted == Wanted::Silent && on_ && !IsTarget(s)) {
        if (!s.muted && unmutedByHand_.count(s.program)) {
            handsOffSolo_.insert(s.instance);
            wanted = Wanted::AsItIs;
        }
    } else if (grouped && wanted != Wanted::AsItIs && owed == Owed::Nothing) {
        if (const auto it = changedByHand_.find(s.program); it != changedByHand_.end() && it->second == s.muted) {
            handsOffAb_[s.instance] = s.program;
            wanted = Wanted::AsItIs;
        }
    }

    if (grouped) {
        // How it was, whatever it is going to be.
        if (!RecordOf(s.instance)) {
            const bool byHand = s.muted && wanted == Wanted::AsItIs && std::any_of(records_.begin(), records_.end(), [&](const Record& r) {
                return r.byHand && r.identifier == s.identifier;
            });
            Record& own = AddRecord(s);
            own.wasMuted = owed == Owed::Nothing ? s.muted && !byHand : owed == Owed::Mute;
            own.byHand = byHand;
        }
        seen_[s.instance] = s.muted || wanted == Wanted::Silent;
        if (wanted == Wanted::Silent && !s.muted) changes->push_back({s.instance, true, {}});
        // Left as somebody has put it, a Solo that is over may have muted it since.
        const bool heard = wanted == Wanted::Heard || (wanted == Wanted::AsItIs && owed == Owed::Unmute);
        if (heard && s.muted && tries_[s.instance]++ < kTries) changes->push_back({s.instance, false, {}});
        return;
    }
    seen_[s.instance] = s.muted;
    if (wanted == Wanted::AsItWas) {
        // It may be muted by a Solo that ended while this program was not running, or a moment ago. Else it is the
        // user who does not want to hear it.
        giveBack->push_back(&s);
        if (s.muted && owed == Owed::Nothing) theirs_[s.instance] = s.identifier;
    } else if (wanted == Wanted::AsItIs || (s.muted && owed == Owed::Nothing)) {
        theirs_[s.instance] = s.identifier;
    } else if (owed == Owed::Mute) {
        // It is to be silent, and that is also how it was.
        seen_[s.instance] = true;
        giveBack->push_back(&s);
    } else {
        AddRecord(s);
        seen_[s.instance] = true;
        if (!s.muted) changes->push_back({s.instance, true, {}});
    }
}

// What we have asked for has been carried out by the next list, so whatever is otherwise there is somebody's doing. But for
// one thing: a session that stays muted although we have unmuted it is not told from one that cannot be unmuted, and is
// asked again.
void SoloRules::LookAgain(const Session& s, bool was, const std::set<std::wstring>& there, std::vector<Change>* changes,
                          std::vector<const Session*>* giveBack) {
    const Wanted wanted = WantedOf(s);
    const bool changed = s.muted != was;
    switch (wanted) {
        case Wanted::AsItWas: giveBack->push_back(&s); break;
        case Wanted::AsItIs:
            if (changed) ByHand(s, there);
            break;
        case Wanted::Silent:
            if (changed && !s.muted) ByHand(s, there);
            else if (!Grouped(s) && OwedTo(s) == Owed::Mute) giveBack->push_back(&s);
            break;
        case Wanted::Heard:
            if (changed && s.muted) ByHand(s, there);
            else if (s.muted && tries_[s.instance]++ < kTries) changes->push_back({s.instance, false, {}});
            break;
    }
}

// From here on the session is theirs. So is what Windows has on file when they have unmuted it: records of processes that
// ran before this one and are gone are settled with it.
void SoloRules::ByHand(const Session& s, const std::set<std::wstring>& there) {
    const bool grouped = Grouped(s);
    if (on_ && !IsTarget(s)) {
        handsOffSolo_.insert(s.instance);
        if (!s.muted) unmutedByHand_.insert(s.program);
    }
    if (!s.muted)
        std::erase_if(records_, [&](const Record& r) {
            return (r.instance == s.instance && !grouped) || (r.identifier == s.identifier && !there.count(r.instance));
        });
    if (!grouped) {
        theirs_[s.instance] = s.identifier;
        return;
    }
    handsOffAb_[s.instance] = s.program;
    changedByHand_[s.program] = s.muted;
    Record& own = AddRecord(s);
    if (!s.muted) own.wasMuted = false;  // also if it was muted long before A/B: they want to hear it
    own.byHand = s.muted && !own.wasMuted;
    own.changed |= own.byHand;
}

// Gives back what we have changed among these sessions, and forgets the records that are settled. Those are the
// ones whose identifier has a session that is as it was again and none that is still otherwise because of us; a
// record without any session stays, because Windows still has that on file. `muted` are the identifiers
// of other sessions that we keep muted: two apps can play from the same executable (a web runtime), and then
// they share one.
void SoloRules::GiveBack(const std::vector<const Session*>& sessions, std::set<std::wstring> muted,
                         const std::set<std::wstring>& there, const std::set<std::wstring>& asked, std::vector<Change>* changes) {
    std::set<std::wstring> heard, silent, raised;
    for (const Session* s : sessions) {
        const Owed owed = OwedTo(*s);
        if (owed == Owed::Nothing) continue;
        const bool done = s->muted == (owed == Owed::Mute), certain = done && !asked.count(s->instance);
        if (owed == Owed::Unmute) (certain ? heard : muted).insert(s->identifier);
        else (certain ? silent : raised).insert(s->identifier);
        if (done) continue;
        // Solo goes on for a group after A/B has ended. Who was muted before A/B and is heard now would be silent again,
        // with everybody else silent as well; that waits until Solo ends.
        if (owed == Owed::Mute && on_ && IsTarget(*s)) continue;
        if (tries_[s->instance]++ < kTries) changes->push_back({s->instance, owed == Owed::Mute, {}});
    }
    if (heard.empty() && silent.empty()) return;
    Forget([&](const Record& r) {
        if (active_ && there.count(r.instance) && groups_.Of(r.program)) return false;  // A/B needs it as long as it is on
        return r.wasMuted ? silent.count(r.identifier) && !raised.count(r.identifier) : heard.count(r.identifier) && !muted.count(r.identifier);
    });
}

// A/B can be on for days, with programs that come and go. What Windows has on file for one that has gone is as it was, or
// another session under the same identifier answers for it.
void SoloRules::Tidy(const std::set<std::wstring>& there) {
    std::set<std::tuple<std::wstring, std::wstring, bool, bool>> answered;
    for (const Record& r : records_)
        if (there.count(r.instance)) answered.insert({r.identifier, r.program, r.wasMuted, r.byHand});
    std::erase_if(records_, [&](const Record& r) {
        return !there.count(r.instance) && (!r.changed || answered.count({r.identifier, r.program, r.wasMuted, r.byHand}));
    });
}

void SoloRules::TakeBack(std::vector<Change>* changes) {
    std::erase_if(*changes, [this](const Change& c) {
        const Record* own = RecordOf(c.instance);
        if (!own || !added_.count(c.instance) || *c.muted == own->wasMuted) return false;
        std::erase_if(records_, [&](const Record& r) { return r.instance == c.instance; });
        seen_.erase(c.instance);
        return true;
    });
}

bool SoloRules::GoOnWithAnother(const std::vector<Session>& sessions) {
    for (const Session& s : sessions) {
        // The process to wait for is the one that answers for the sound, where Solo is for a program as it is listed.
        const DWORD pid = program_.empty() ? s.pid : s.owner;
        if (pid == target_.pid || !(program_.empty() ? audio::SamePath(s.path, target_.path) : s.program == program_)) continue;
        target_.pid = pid;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- the file

json::Value SoloRules::Save() const {
    json::Value out = json::Value::Object();
    json::Value muted = json::Value::Array(), unmuted = json::Value::Array(), left = json::Value::Array();
    const auto leave = [&](const std::wstring& instance, const std::wstring& identifier) {
        json::Value v = json::Value::Object();
        v.Set(L"session", identifier);
        v.Set(L"instance", instance);
        left.Append(std::move(v));
    };
    std::set<std::wstring> recorded;
    for (const Record& r : records_) {
        if (r.byHand) continue;
        recorded.insert(r.identifier);
        json::Value v = json::Value::Object();
        v.Set(L"name", r.name);
        v.Set(L"path", r.path);
        v.Set(L"session", r.identifier);
        v.Set(L"instance", r.instance);
        if (r.wasMuted) v.Set(L"program", r.program);
        (r.wasMuted ? unmuted : muted).Append(std::move(v));
    }
    if (recorded.empty()) return out;
    for (const auto& [instance, identifier] : theirs_)
        if (recorded.count(identifier)) leave(instance, identifier);
    for (const Record& r : records_)
        if (r.byHand && recorded.count(r.identifier)) leave(r.instance, r.identifier);
    // A SoundHUD from before A/B knows the first and the last one only.
    out.Set(L"muted", std::move(muted));
    if (!unmuted.Items().empty()) out.Set(L"unmuted", std::move(unmuted));
    if (!left.Items().empty()) out.Set(L"left", std::move(left));
    return out;
}

void SoloRules::Load(const json::Value& saved, const std::function<bool(const std::wstring&)>& exists) {
    records_.clear();
    theirs_.clear();
    for (const wchar_t* list : {L"muted", L"unmuted"})
        for (const json::Value& v : saved[list].Items()) {
            Record r{.identifier = v[L"session"].AsString(),
                     .instance = v[L"instance"].AsString(),
                     .path = v[L"path"].AsString(),
                     .name = v[L"name"].AsString(),
                     .program = v[L"program"].AsString(),
                     .wasMuted = list == std::wstring_view(L"unmuted")};
            if (r.identifier.empty() || (!r.path.empty() && !exists(r.path))) continue;
            records_.push_back(std::move(r));
        }
    for (const json::Value& v : saved[L"left"].Items()) theirs_[v[L"instance"].AsString()] = v[L"session"].AsString();
}

}  // namespace soundhud
