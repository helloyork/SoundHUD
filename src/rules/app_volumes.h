// What happens to the volume of a program when it starts: rules "Keep app volumes" and "New app volume". Decides over lists
// of sessions and does nothing.
//
// Two things turn a program's volume up and down: people and the program itself, and Windows does not say which it was. What
// tells them apart is the time. A program sets its volume as it starts, within a moment of its session being there; a
// person has to find the slider first. So in the first seconds a program is held to the volume it should have, and what
// changes after that is what somebody wants, once it has stood for a moment. What is set in SoundHUD itself is wanted at
// once, at any time.
//
// - A program that insists is undone three times and then left alone, until it starts again.
// - Sessions that are there already, when the rule is switched on or SoundHUD starts, are not touched: nobody knows who has
//   set them to what. They are only learnt from where nothing is known yet.
// - So is a program that starts with another volume than 100 % and leaves it at that: Windows remembers it from before.
// - A volume that is set for now (ForNow: a scene sets it, and gives back what was there before) is nobody's wish for the
//   program. It is not learnt, it is not undone, and what is kept stays what it was. The program itself is not held to
//   anything meanwhile: whoever has set the volume for now sees to that. What somebody changes afterwards is learnt as ever.
// - A program starts while such a volume is meant for it: whoever sets it for now wins, against a volume that is kept, the
//   one for new apps, and one that Windows remembers; before these rules have seen the program or after. They need to be
//   told, though: a program that nobody sets for now gets what is kept, whatever it ended with.
// - Nothing is ever brought back to silence, and no program is turned up to 100 % that has not been set to it. A volume of
//   0 is taken for a wish to leave the matter to Windows, which remembers volumes too, by the path of the file.
// - Mute is not touched, nor learnt. It belongs to Mute app and Solo.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "audio/sessions.h"
#include "rules/kept_volumes.h"
#include "rules/known_programs.h"

namespace soundhud::rules {

class AppVolumes {
public:
    static constexpr int kAsIs = 100;    // no volume for new apps
    static constexpr double kFirst = 5;  // seconds that count as the start of a program
    static constexpr double kStands = 2;  // and those after which a change is wanted
    static constexpr int kTimes = 3;

    KeptVolumes kept;
    ForNowVolumes forNow;  // also while neither rule is on: one of them may be switched on before they are given back
    KnownPrograms known;

    // What is on. Switching off forgets the volumes that are kept; the programs that are known stay known.
    void Keep(bool on);
    void StartAt(int percent);
    bool Keeps() const { return keep_; }
    int StartsAt() const { return start_; }
    bool On() const { return keep_ || start_ < kAsIs; }

    struct Step {
        std::vector<audio::Change> changes;
        double again = 0;      // look again in so many seconds; 0: only when something changes
        bool news = false;     // `kept`, `forNow` or `known` has changed
    };
    // The sessions as they are. `now` is a clock in seconds.
    Step Look(const audio::Listing& list, double now);
    // What Look has asked for went out with this ticket. Lists from before it say nothing about what came of it.
    void Asked(const Step& step, uint64_t ticket);
    // Somebody has set volumes in SoundHUD, with this ticket.
    bool ByHand(const std::vector<audio::Change>& changes, uint64_t ticket, double now);
    // Somebody has set volumes for now, with this ticket, or given back what was there before.
    bool ForNow(const std::vector<audio::Change>& changes, uint64_t ticket, double now);
    // The same while no list comes here, over the sessions as they were just before; or just after, if that is all there is.
    bool ForNow(const std::vector<audio::Change>& changes, const audio::Listing& sessions);
    // What these rules set this program to as it starts, or have set it to; nothing when they leave it as it is.
    std::optional<float> AtStart(const audio::Session& session);
    // Nothing is followed any more: the next list is a first one.
    void Forget();

private:
    struct Session {
        std::wstring id, program;
        double since = 0;
        float volume = 1;           // as it was last, or will be
        uint64_t ticket = 0;        // of our last change
        std::optional<float> given;  // what it has been set to as it started
        std::optional<float> held;  // in its first seconds
        int undone = 0;
        std::optional<double> moved;  // since when it is set to what may be wanted
    };
    struct Told {  // what a session that is not known yet has been set to for now
        float volume = 1;
        uint64_t ticket = 0;
    };
    bool Want(const std::wstring& id, float volume);
    bool IsForNow(const std::wstring& id, float volume) const;
    bool Lend(const std::wstring& id, float volume, float was, bool followed);
    bool Lend(Session& session, const Told& told, float was, double now);

    bool keep_ = false;
    int start_ = kAsIs;
    bool first_ = true;
    std::map<std::wstring, Session> sessions_;  // by instance
    std::map<std::wstring, Told> told_;         // the same
    std::set<std::wstring> given_;  // the programs that have got back what they had, by the changes that are looked at
};

}  // namespace soundhud::rules
