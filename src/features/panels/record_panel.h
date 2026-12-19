// App recorder: records one app and nothing else into a file, from a press on the button until the next one.
//
// The recording is the one of app_recording.h, which goes on without the panel being seen. Closing the panel ends and saves
// it. While it cannot be seen, and while nothing is recorded, the panel does nothing.
#pragma once

#include <memory>
#include <string>

#include "audio/sessions.h"
#include "features/app_recording.h"
#include "features/panels/replay_panel.h"
#include "overlay/panel.h"

namespace soundhud {

std::unique_ptr<Panel> MakeRecordPanel(Services& services, std::shared_ptr<AppRecording> recording, std::shared_ptr<audio::Sessions> sessions,
                                       ReplayOutside outside = ReplayOutside::Real());

// Which app is meant as long as nobody has chosen one, by its key: the only one that plays, else the one in front if it
// plays, else the one that was heard last. Where nobody plays, the same among those that have played. Empty without any.
// `sure` is false where it had to be guessed, and the next one to be heard is a better answer. Pure.
struct AppGuess {
    std::wstring key;
    bool sure = false;
    bool operator==(const AppGuess&) const = default;
};
// `heard`: the key of the one heard last, if that is known. Without it the list itself is asked who is loudest now.
AppGuess GuessApp(const audio::Listing& list, const audio::Target& front, const std::wstring& heard);

}  // namespace soundhud
