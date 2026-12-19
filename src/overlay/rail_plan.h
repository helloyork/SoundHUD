// What is on the rail and where, before there is anything to see. Pure: lists of ids, and lengths in DIPs.
//
// The rail has the panels that the user has chosen, in the user's order, then a line, and below it what is always there:
// All, which opens the list of every panel, and the gear of the settings. Every button has its name, on every screen. On a
// lower one the buttons come closer together, and then the last of the panels stay out. They are still chosen: a higher
// screen has them.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace soundhud::overlay {

using PanelIds = std::vector<std::wstring>;

struct RailPlan {
    int panels = 0;     // above the line
    int fixed = 0;      // below it
    float button = 0;   // how high a button is
    float gap = 0;      // between two of them
    float around = 0;   // between the first one and the edge
    float line = 0;     // how thick the line is, or 0 when there is none because nothing is above it
    float lineRoom = 0;  // on either side of it
    float height = 0;   // of the rail

    int Buttons() const { return panels + fixed; }
    float Top(int index) const;  // of the button with this number, from the top; those below the line come last
    float LineTop() const { return Top(panels) - gap - lineRoom - line; }
};

// For so many chosen panels, with `room` for the rail. Everything is in whole pixels at this scale.
RailPlan PlanRail(int chosen, int fixed, float room, float scale);

// Over which button of `count` one is that the hand holds: `at` is how far it is from the first place, in places, and
// `now` the one it has. It has to be clearly nearer to another place to get that one, so that a hand that rests between
// two does not have them change to and fro.
int PlaceInHand(float at, int now, int count);

// The list in state.json, changed. It may have ids of panels that this SoundHUD does not know: they keep their places in it
// and count for nothing. `known` says which are on the rail.
using Known = std::function<bool(const std::wstring& id)>;

// The known one with the number `from` goes where the one with the number `to` is, and those in between make way.
PanelIds Reordered(PanelIds ids, const Known& known, int from, int to);
// With this one more. `before` is an order it once had a place in: it goes in front of the first that came after it there,
// so that what has just been taken off by mistake comes back where it was. At the end when there is nothing to go by.
PanelIds With(PanelIds ids, const std::wstring& id, const PanelIds& before);
PanelIds Without(PanelIds ids, const std::wstring& id);

}  // namespace soundhud::overlay
