// The list of every panel, which All on the rail opens: a line for each, those for the same purpose together, with its icon
// and its whole title, and at the right a star that says whether it is on the rail and puts it there or takes it off. A
// click anywhere else on the line opens or closes the panel. The settings are not in it: their gear is always on the rail.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "overlay/panel.h"
#include "ui/layout.h"

namespace soundhud::ui {
class ScrollView;
}

namespace soundhud::overlay {

class AllPanels : public ui::Card {
public:
    enum class Star {
        Off,
        On,      // on the rail
        NoRoom,  // the same, but this screen is too low for it to be seen there
        Full,    // off, and cannot be put on: the rail has no room
    };
    struct Line {
        Panel* panel = nullptr;
        bool open = false;
        Star star = Star::Off;
    };
    explicit AllPanels(const std::vector<Line>& lines);

    // Of the same panels, in the same order.
    void Set(const std::vector<Line>& lines);

    std::function<void(Panel& panel)> onClick;
    std::function<void(Panel& panel, bool on)> onStar;

    // In the window, in DIPs: the middle of the part of each line that opens the panel, and that of its star. Once it is laid
    // out, and only of the lines that can be seen.
    struct Place {
        std::wstring id;
        ui::Point line, star;
    };
    std::vector<Place> Places() const;

private:
    class StarButton;
    class Row;

    ui::ScrollView* list_;
    std::vector<Row*> rows_;
};

}  // namespace soundhud::overlay
