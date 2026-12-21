// The pages of a settings card: a line of their names, and under it the lines of the one that is chosen.
#pragma once

#include <array>
#include <functional>
#include <vector>

#include "ui/controls.h"
#include "ui/layout.h"
#include "ui/scroll.h"

namespace soundhud::widgets {

enum class Page { Style, Color, Background, Behavior };

// It asks for as much height as its highest page needs, whichever is to be seen, so that nothing round it moves when another
// one is chosen. A page with nothing on it is not there, and with a single one there is no line of names. With less room
// than a page needs, that page scrolls.
class Pages : public ui::Column {
public:
    static constexpr float kSide = 16;  // beside everything on them, up to the edge of the card

    Pages();

    // Where the lines of a page go. Afterwards, and whenever a page has got its first line or lost its last, call Fill.
    ui::Column& On(Page page) const { return pages_[static_cast<size_t>(page)]->Content(); }
    void Clear();
    // Shows the pages there are, and of them the one that was asked for last. Where that is not there it is the first one, and
    // the wish stays.
    void Fill();
    void Show(Page page);
    Page Shown() const { return shown_; }
    bool Has(Page page) const { return !On(page).Children().empty(); }

    std::function<void(Page page)> onShow;  // the user has chosen another one

private:
    class Body;

    ui::Segmented* names_;
    std::array<ui::ScrollView*, 4> pages_{};
    std::vector<Page> there_;
    Page wanted_ = Page::Style, shown_ = Page::Style;
};

}  // namespace soundhud::widgets
