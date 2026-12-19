// The level meter on the screen: two bars, with the peak as a mark on each, and a scale where there is room for one.
#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "ui/geometry.h"
#include "ui/view.h"
#include "widgets/meter.h"
#include "widgets/sound_view.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

// What is where. In a room that is higher than it is wide the bars stand.
struct MeterPlan {
    bool upright = false;
    ui::Rect bars[2];  // at full scale: the left channel above or at the left
    struct Mark {
        int decibels;
        float at;  // where it is along the bars, from their beginning
    };
    std::vector<Mark> marks;  // of the scale; none where it does not fit
    ui::Rect scale;
};
MeterPlan PlanOf(ui::Size room);

struct MeterLook {
    Shade ink;         // a gradient goes along the bars: what is loud has the second colour
    bool bare = true;  // there is no background
};

class MeterSound : public MomentFollower {
public:
    using MomentFollower::MomentFollower;
    Meter meter;

protected:
    void Forget() override { meter.Restart(); }
    void Take(int64_t end, double, double) override { meter.Follow(*ring, end); }
};

// The bars, which are painted again and again, with the scale beside them, which is not.
class MeterView : public ui::View {
public:
    explicit MeterView(std::shared_ptr<MeterSound> sound);
    SoundView& Sound();
    void SetLook(const Inks& inks, bool bare);

protected:
    void OnLayout() override;

private:
    class Bars;
    class Scale;
    Bars* bars_;
    Scale* scale_;
};

// The bars of a plan, whose place is `at`.
void PaintMeter(ui::Canvas& canvas, const Meter& meter, const MeterPlan& plan, const MeterLook& look);

}  // namespace soundhud::widgets
