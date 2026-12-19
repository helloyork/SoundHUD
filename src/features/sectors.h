// The wheel's sectors: what one can do, which the wheel has at first, and which it has now.
//
// settings.json's "wheel.sectors" lists their ids, clockwise from the top, eight at most. It is only there while the wheel
// is not the one SoundHUD comes with. Ids that SoundHUD does not know and ids that are there twice stay as somebody has
// written them: the wheel shows them where they are, so that the other sectors stay where the hand expects them.
//
// UI thread only.
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/json.h"
#include "core/store.h"
#include "features/feature.h"

namespace soundhud {

// The ids of a wheel, clockwise from the top.
using WheelIds = std::vector<std::wstring>;

inline constexpr size_t kMostSectors = 8;    // beyond that a flick of the mouse no longer lands reliably
inline constexpr size_t kFewestSectors = 2;  // with one there is nothing to point at

// ---------------------------------------------------------------- what a sector can do

// The ids of every function in groups of what belongs together. Those for a single scene are in the first one, as many as
// there are scenes in settings.json.
std::vector<WheelIds> SectorGroups(const json::Value& settings);

// What a function is called and its symbol, whatever goes on at the moment. A sector for one scene has that scene's; one that
// there is not has its id and a question mark.
wheel::Item PlainSector(const std::wstring& id, const json::Value& settings);

// The sectors as the wheel shows them: as their actions say, and plain where there is none.
std::vector<wheel::Item> DescribeSectors(const WheelIds& ids, const json::Value& settings, const Actions& actions, HWND foreground);

// ---------------------------------------------------------------- what can be done to a wheel

const WheelIds& DefaultSectors();
WheelIds ReadSectors(const json::Value& settings);

WheelIds Swapped(WheelIds ids, size_t a, size_t b);
// The sector at this place does this from now on. Where another one does it already, the two swap.
WheelIds WithFunction(WheelIds ids, size_t at, const std::wstring& id);
// With one more, before the top. The same where there is no room for it, or where it is there already.
WheelIds WithOneMore(WheelIds ids, const std::wstring& id);
// Without this one, unless there would be too few.
WheelIds Without(WheelIds ids, size_t at);

// ---------------------------------------------------------------- what is on the wheel

class Sectors {
public:
    explicit Sectors(Store& settings) : settings_(settings), ids_(ReadSectors(settings.Root())) {}
    Sectors(const Sectors&) = delete;
    Sectors& operator=(const Sectors&) = delete;

    const WheelIds& Ids() const { return ids_; }
    bool AreDefault() const { return ids_ == DefaultSectors(); }

    // From the next time the wheel opens. settings.json has it in a moment.
    void Set(WheelIds ids) { Change(std::move(ids), {}); }

    // Back to the wheel SoundHUD comes with, and from there to what there was, as long as nothing else has been changed and
    // nobody has forgotten it.
    void Reset() { Change(DefaultSectors(), ids_); }
    bool CanUndo() const { return before_.has_value(); }
    void Undo();
    void Forget() { before_.reset(); }

    // Called after each change, for as long as what comes back is kept.
    [[nodiscard]] std::shared_ptr<void> Watch(std::function<void()> changed);

private:
    void Change(WheelIds ids, std::optional<WheelIds> before);

    Store& settings_;
    WheelIds ids_;
    std::optional<WheelIds> before_;  // the last Reset
    std::vector<std::weak_ptr<std::function<void()>>> watchers_;
};

// The ids one after the other, for the log.
std::wstring ListOf(const WheelIds& ids);

}  // namespace soundhud
