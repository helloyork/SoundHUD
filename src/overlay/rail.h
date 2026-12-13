// The bar at the left edge of the overlay: a button for each panel, with its icon and its name, those for the same purpose
// together, and the gear of the settings at the bottom. The button of an open panel is filled.
#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "overlay/panel.h"
#include "ui/layout.h"

namespace mixbar::overlay {

class Rail : public ui::Card {
public:
    explicit Rail(const Panels& panels);

    void SetOpen(const Panel& panel, bool open);
    // Makes it as high as it wants to be, but no higher than `room` while that can be done: the buttons come closer
    // together, then they lose their names, which are their tips from then on, and come closer together again.
    void FitIn(float room);
    std::function<void(Panel& panel)> onClick;

    // The middle of each button in the window, in DIPs, from the top, with the id of its panel. Once it is laid out.
    std::vector<std::pair<std::wstring, ui::Point>> Places() const;

private:
    class Button;

    void SetButtons(bool names, float height);

    std::vector<Button*> buttons_;
};

}  // namespace mixbar::overlay
