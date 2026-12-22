// The bar at the left edge of the overlay: a button for each panel the user has put there, with its icon and its name, and
// below a line All, which opens the list of every panel, and the gear of the settings. The button of an open panel has its
// icon in the accent colour, on a trace of a fill. A button can be dragged up and down to another place, while the others
// make way.
#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "overlay/panel.h"
#include "overlay/rail_plan.h"
#include "ui/layout.h"

namespace soundhud::overlay {

class Rail : public ui::Card {
public:
    // What All is called in Places.
    static constexpr wchar_t kAll[] = L"all";

    // `settings` is the panel behind the gear; without one there is no gear.
    explicit Rail(Panel* settings);

    int Fixed() const { return fixed_; }  // how many buttons are below the line
    // The panels on it from now on, in this order, as many as the plan has. Its layer gets these bounds. What was there
    // already goes to its new place in `seconds`.
    void Set(const std::vector<Panel*>& panels, const RailPlan& plan, const ui::Rect& bounds, float seconds);
    void SetOpen(const Panel& panel, bool open);
    void SetListOpen(bool open);  // the list that All opens

    std::function<void(Panel& panel)> onClick;
    std::function<void(ui::View& all)> onAll;         // pressed
    std::function<void(int from, int to)> onMoved;    // the hand has let go of a button at another place

    // The button that is being dragged goes back to where it was. False when none is.
    bool BreakOff();

    // The middle of each button in the window, in DIPs, from the top, with the id of its panel: where it is, or is on its
    // way to.
    std::vector<std::pair<std::wstring, ui::Point>> Places() const;

protected:
    void OnLayout() override;
    void Paint(ui::Canvas& canvas) override;
    void PaintOver(ui::Canvas& canvas) override;
    void OnFrame(double now) override;
    void OnReset() override;

private:
    class Button;

    void Put(Button& button, float top, float seconds);
    void Take(Button& button);
    void Carry(float top);
    void Drop();
    void GoTo(int place);  // the button in the hand, among the others
    void Released();       // it has arrived: it is one among the others again
    void InvalidateHeld();

    const int fixed_;
    std::vector<Button*> buttons_;  // from the top
    RailPlan plan_;

    Button* held_ = nullptr;  // in the hand, or on its way from there to its place
    bool inHand_ = false;
    int from_ = 0, place_ = 0;
    ui::Transition top_;  // where it is seen
    float drawn_ = 0;     // and was drawn last

    ui::Transition way_;  // of the whole rail to another size
    ui::Rect start_, end_;
};

}  // namespace soundhud::overlay
