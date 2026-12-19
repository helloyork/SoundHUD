// What Solo and A/B do to which session, decided over a list of sessions and nothing else.
//
// Solo mutes everybody's sound but one program's. A/B has two groups of programs, of which one is heard and the other one
// is silent. Both can be on:
//
//              | Solo off                                              | Solo on
//     A/B off  | everybody as they are                                 | the program that Solo is for, and nobody else
//     A/B on   | the group that is on and everybody who is in neither  | the group that is on, and nobody else
//
// The promise is that ending them puts back exactly what they took. The difficulty is that others touch the same switches
// meanwhile: the user in the volume mixer, programs that come and go, and Windows itself, which remembers a mute by device
// and executable and gives it to the next process that plays. So there is one set of records for both, of how a session was
// before: not muted, and silent because of us; or muted by its user, and heard because its group is on. A record goes away
// only when the session it is about has been seen as it was. While A/B is on there is one for every session of both groups,
// also of those that are as they were, so that going over to the other group has nothing to write down first.
//
// What somebody does by hand counts: whoever unmutes a program that is to be silent hears it, and whoever mutes one that is
// to be heard does not, up to the next time that Solo or A/B go over to others.
//
// Step is called with the sessions whenever something may have changed. It never assumes that a change
// it asked for has happened; it goes by the next list.
#pragma once

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "audio/sessions.h"
#include "core/json.h"
#include "features/ab_groups.h"

namespace soundhud {

// Can be copied, so that a step which turns out to be impossible can be taken back.
class SoloRules {
public:
    // ---- Solo

    // Everybody but `target` is muted from the next Step on; or, given a `program` (audio::Program::key), everybody but all
    // of that one, whichever of its processes play. While it is on, it goes over to the new one.
    void Start(const audio::Target& target, const std::wstring& program = {});
    // For the group that is on, while A/B is. `target` is who stands for it where Solo says whom it is for. It goes along
    // when A/B goes over to the other group. When A/B ends, Solo goes on for those who are in the group then: nothing
    // changes for whoever listens.
    void StartForGroup(const audio::Target& target);
    // What Solo muted is given back from the next Step on.
    void Stop();
    bool On() const { return on_; }
    bool ForGroup() const { return on_ && group_.has_value(); }
    const audio::Target& Target() const { return target_; }
    // Somebody else stands for the group: its programs come and go.
    void SetTarget(const audio::Target& target) { target_ = target; }
    // Whether Solo is on for this session.
    bool Heard(const audio::Session& s) const { return on_ && IsTarget(s); }

    // ---- A/B

    void SetGroups(AbGroups groups);
    const AbGroups& Groups() const { return groups_; }
    // This group is heard from the next Step on, and the other one silent; whether A/B was on or not. If Solo is on, start
    // it for the group after this.
    void SwitchTo(AbGroup group);
    void EndAb();
    // The group that is heard. None while A/B is off.
    std::optional<AbGroup> Active() const { return active_; }
    // Whether this session is of the group that is heard, or of the one that Solo has gone on with after A/B.
    bool OfTheGroup(const audio::Session& s) const;

    // ---- both

    // Whether a session is muted because of us, and by nobody else.
    bool Silenced(const audio::Session& s) const { return s.muted && OwedTo(s) == Owed::Unmute; }

    // Whether it is heard because of us, although it was muted: that comes back with the end of A/B.
    bool Raised(const audio::Session& s) const { return !s.muted && OwedTo(s) == Owed::Mute; }
    // Sessions that are to be muted again because a program with the same name on file was, which is gone by now: what is owed
    // to that one is owed to them, so that MuteUnderneath knows them.
    void TakeOver(const std::vector<audio::Session>& sessions);
    // Changes how a session was before, where A/B has its hands on it: it is heard or silent as ever, and gets this when A/B
    // ends. False if A/B has nothing to do with it.
    bool MuteUnderneath(const std::wstring& instance, bool muted);

    // What to change now, the mutes first. Records of what it changes exist before it returns: store them (Save) before
    // carrying the changes out, so that a crash in between loses nothing. `asked` are the instances that are in the list as
    // they will be, because a change that was asked for has not been carried out yet: nothing is settled by those.
    std::vector<audio::Change> Step(const std::vector<audio::Session>& sessions, const std::set<std::wstring>& asked = {});
    // The records could not be stored: takes out of what Step has just returned whatever has no record in the file, and
    // forgets that it ever decided on it. The next Step does so again.
    void TakeBack(std::vector<audio::Change>* changes);

    // Whether there is something still to undo: always while one of the two is on and somebody plays, and afterwards what is
    // owed to programs that are not running or whose device is gone.
    bool Owes() const { return !records_.empty(); }
    size_t Records() const { return records_.size(); }

    // After the target's process has ended: goes on with another process of the same program that has
    // sound, if there is one.
    bool GoOnWithAnother(const std::vector<audio::Session>& sessions);

    json::Value Save() const;
    // Takes over what an earlier run still owes. Records about an executable for which `exists` says no
    // are dropped: that program will not play again (updates put many into a new folder).
    void Load(const json::Value& saved, const std::function<bool(const std::wstring& path)>& exists);

private:
    struct Record {  // how a session was before
        std::wstring identifier, instance;
        std::wstring path;  // the executable that plays, to tell whether it still exists
        std::wstring name;  // for people reading the file
        std::wstring program;  // audio::Session::program; empty for a mute of ours that an earlier run has left
        bool wasMuted = false;
        // Whether it may be otherwise now because of us. Not for a session of a group that is as it was.
        bool changed = true;
        // Somebody has muted it by hand while A/B was on: that is left as it is, and stays when A/B ends, unless A/B goes
        // over to the other group before that and takes the matter into its own hands again.
        bool byHand = false;
    };
    enum class Owed { Nothing, Unmute, Mute };
    enum class Wanted {
        AsItWas,
        AsItIs,  // somebody has changed it by hand
        Silent,
        Heard,   // whether or not its user had muted it
    };
    // The group that Solo is for, with who is in it.
    struct Group {
        AbGroups groups;
        AbGroup which;
    };

    bool IsTarget(const audio::Session& s) const;
    bool Grouped(const audio::Session& s) const { return active_ && groups_.Of(s.program); }
    Wanted WantedOf(const audio::Session& s) const;
    Owed OwedTo(const audio::Session& s) const;
    const Record* RecordOf(const std::wstring& instance) const;
    Record* RecordOf(const std::wstring& instance);
    bool RecordedSibling(const std::wstring& identifier) const;
    Record& AddRecord(const audio::Session& s);
    void Forget(const std::function<bool(const Record&)>& which);
    void Again();

    void FirstLook(const audio::Session& s, Owed owed, std::vector<audio::Change>* changes, std::vector<const audio::Session*>* giveBack);
    void LookAgain(const audio::Session& s, bool was, const std::set<std::wstring>& there, std::vector<audio::Change>* changes,
                   std::vector<const audio::Session*>* giveBack);
    void ByHand(const audio::Session& s, const std::set<std::wstring>& there);
    void GiveBack(const std::vector<const audio::Session*>& sessions, std::set<std::wstring> muted,
                  const std::set<std::wstring>& there, const std::set<std::wstring>& asked, std::vector<audio::Change>* changes);
    void Tidy(const std::set<std::wstring>& there);

    bool on_ = false;
    audio::Target target_;
    std::wstring program_;  // empty when it is for `target_`, and for whoever works for that
    std::optional<Group> group_;

    AbGroups groups_;
    std::optional<AbGroup> active_;

    std::vector<Record> records_;
    // Sessions that share an identifier with a record and yet are none of ours: the second window of a
    // player, muted by its user before Solo. Instance to identifier; empty when there are no records.
    std::map<std::wstring, std::wstring> theirs_;

    // From here on: since Solo or A/B last went over to somebody.
    std::map<std::wstring, bool> seen_;  // by instance: whether it is muted, or will be in the next list
    std::map<std::wstring, int> tries_;  // by instance: how often we asked for the change that is due
    std::set<std::wstring> added_;       // the instances that have got a record in the last Step
    // What somebody has changed by hand under Solo: the sessions, and the programs, because what they open next is left
    // alone too.
    std::set<std::wstring> handsOffSolo_, unmutedByHand_;
    // The same under A/B, which outlasts a Solo that comes and goes meanwhile: sessions with their program, and programs
    // with whether they were muted.
    std::map<std::wstring, std::wstring> handsOffAb_;
    std::map<std::wstring, bool> changedByHand_;
};

}  // namespace soundhud
