// The two groups of A/B: which apps are in A, and which in B. Pure.
//
// settings.json keeps them, so that they outlive everything: "ab": { "a": [ { "name": "Music", "path": "C:\\music.exe" } ],
// "b": [ ... ] }. The path is the one by which App volume lists a program. The system sounds have none, and say
// "system": true instead.
#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "audio/sessions.h"
#include "core/json.h"

namespace soundhud {

enum class AbGroup { A, B };

constexpr AbGroup Other(AbGroup group) { return group == AbGroup::A ? AbGroup::B : AbGroup::A; }
// The letter that stands for it wherever it is shown, in every language.
constexpr const wchar_t* LetterOf(AbGroup group) { return group == AbGroup::A ? L"A" : L"B"; }

struct AbApp {
    std::wstring name, path;
    bool system = false;  // the system sounds
    bool operator==(const AbApp&) const = default;
};

class AbGroups {
public:
    // From "ab". What makes no sense there is left out; an app that is in both is in A.
    static AbGroups Read(const json::Value& ab);
    // Sets "a" and "b" and leaves everything else there alone.
    void Write(json::Value* ab) const;

    const std::vector<AbApp>& Apps(AbGroup group) const { return apps_[static_cast<size_t>(group)]; }
    // The group that a program is in, by audio::Program::key. An update that has moved it into another folder for its
    // version does not change that.
    std::optional<AbGroup> Of(const std::wstring& program) const;
    // Into that group and out of the other one, or out of both. False when that is how it is already, and for one that
    // cannot be in a group.
    bool Put(const AbApp& app, std::optional<AbGroup> group);

    bool Complete() const { return !apps_[0].empty() && !apps_[1].empty(); }
    bool Empty() const { return apps_[0].empty() && apps_[1].empty(); }
    bool operator==(const AbGroups&) const = default;

private:
    std::vector<AbApp> apps_[2];
    std::map<std::wstring, AbGroup> by_;  // by what KeyOf says
};

// A program of a list as a member. It cannot be one if nobody may know its file: there is nothing to know it by again.
AbApp AppOf(const audio::Program& program);
bool CanBeInAGroup(const AbApp& app);

}  // namespace soundhud
