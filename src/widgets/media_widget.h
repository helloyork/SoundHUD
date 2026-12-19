// Now playing: the cover, the title, the artist and how far it is, of the player that the wheel controls. It is read from
// the corner of the eye, so nothing in it moves but the progress; paused, all of it is dimmed. There are no buttons, as no
// widget takes the mouse: those are on the wheel and on the panel Media.
//
// It has no settings but the colours (inks.h) and "fade": whether it goes away when the player has been paused for a while.
// Without a player it is gone in any case.
#pragma once

#include <functional>
#include <memory>

#include "features/media.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

// Where things go in a room of this size, which is what the user has made of it: the cover at the left of the words, or
// above them in one that is not much wider than it is high. What there is no room for is empty: where it is low, the artist
// goes first and then the progress, and where it is narrow the cover; the title never.
struct MediaPlan {
    ui::Rect cover, title, artist, bar;
    float titleType = 0, artistType = 0;
    bool above = false;  // the cover is over the words, which are centred then
};
MediaPlan PlanMedia(ui::Size room, bool artist);  // `artist`: there is one to show

// Of a bar so many pixels long: how many are full, and in how many seconds one more will be. Negative: not by itself.
struct MediaProgress {
    int full = 0;
    double next = -1;
};
MediaProgress ProgressOf(const media::Player& player, media::Clock::time_point now, int pixels);

// `clock` is what positions are reckoned by.
std::unique_ptr<WidgetType> MakeMedia(std::shared_ptr<PlayerControl> players,
                                      std::function<media::Clock::time_point()> clock = media::Clock::now);

}  // namespace soundhud::widgets
