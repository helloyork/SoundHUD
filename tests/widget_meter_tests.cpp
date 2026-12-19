// The level meter: that it shows the level there is, how it gets there and how it falls, and what there is room for.
#include <algorithm>
#include <cmath>

#include "check.h"
#include "sound_player.h"
#include "ui_stage.h"
#include "widgets/level.h"
#include "widgets/meter.h"
#include "widgets/meter_view.h"

using namespace soundhud;
using namespace soundhud::widgets;
using audio::Frame;
using audio::kRate;
using audio::kSecond;

namespace {

float Amplitude(float db) { return std::pow(10.0f, db / 20); }

void Watch(SoundPlayer& player, Meter& meter, double seconds, int rate = 60) {
    const audio::Ticks from = player.now;
    for (int i = 1; i <= static_cast<int>(std::lround(seconds * rate)); ++i) {
        player.Until(from + i * kSecond / rate);
        meter.Follow(player.ring, player.ring.End());
    }
}

}  // namespace

TEST(MeterShowsTheLevelThereIs) {
    for (const float db : {-6.0f, -20.0f, -50.0f}) {
        SoundPlayer player([db](int64_t i) { return Frame{Amplitude(db) * SineAt(i, 997), Amplitude(db - 12) * SineAt(i, 997)}; });
        Meter meter;
        Watch(player, meter, 1.5);
        CHECK(std::fabs(meter.Level(0) - db) < 0.2f && std::fabs(meter.Peak(0) - db) < 0.2f);
        CHECK(std::fabs(meter.Level(1) - std::max(kSilenceDb, db - 12)) < 0.2f && std::fabs(meter.Peak(1) - std::max(kSilenceDb, db - 12)) < 0.2f);
        CHECK(!meter.Flat());
    }
    // A square wave has three decibels more in it than a sine that goes as far.
    SoundPlayer square([](int64_t i) { const float v = SineAt(i, 100) < 0 ? -0.1f : 0.1f; return Frame{v, v}; });
    Meter meter;
    Watch(square, meter, 1.5);
    CHECK(std::fabs(meter.Level(0) + 17) < 0.2f && std::fabs(meter.Peak(0) + 20) < 0.1f);
}

TEST(MeterRisesFallsAndHoldsThePeak) {
    const auto after = [](double seconds, int rate) {
        SoundPlayer player([](int64_t i) { return i < kRate ? Frame{0.1f * SineAt(i, 1000), 0} : Frame{}; });
        Meter meter;
        meter.Follow(player.ring, 0);
        Watch(player, meter, seconds, rate);
        return meter;
    };
    CHECK(after(0.3, 60).Level(0) > -20.8f && after(0.1, 60).Level(0) < -21);  // nine tenths after 0.3 s
    CHECK(after(0.1, 60).Peak(0) > -20.2f);                                    // the peak at once
    const float falling = after(1.3, 60).Level(0) - after(1.5, 60).Level(0);
    CHECK(falling > 5.5f && falling < 8);  // 33 dB in a second
    CHECK(after(2.4, 60).Peak(0) > -20.2f);
    CHECK(std::fabs(after(3.5, 60).Peak(0) + 40) < 1.5f);
    CHECK(std::fabs(after(3.5, 60).Peak(0) - after(3.0, 60).Peak(0) + 10) < 0.5f);  // 20 dB in a second
    CHECK(after(6, 60).Flat());
    // However often somebody looks.
    for (const double at : {0.2, 1.4, 3.2}) {
        CHECK(after(at, 20).Level(0) == after(at, 120).Level(0));
        CHECK(after(at, 20).Peak(0) == after(at, 120).Peak(0));
    }
}

TEST(MeterLiesOrStandsAsItsRoomDoes) {
    const MeterPlan wide = PlanOf({320, 56}), high = PlanOf({60, 300}), little = PlanOf({80, 24}), flat = PlanOf({400, 30});
    CHECK(!wide.upright && wide.marks.size() == 7 && wide.bars[0].y < wide.bars[1].y && wide.bars[0].w == wide.bars[1].w);
    CHECK(wide.marks[0].decibels == 0 && ui::Near(wide.marks[0].at, wide.bars[0].w) && ui::Near(wide.marks[6].at, wide.bars[0].w / 7));
    CHECK(wide.bars[1].Bottom() < wide.scale.y + 2 && wide.scale.Bottom() == 56);
    CHECK(high.upright && high.marks.size() == 7 && high.bars[0].x < high.bars[1].x && high.bars[1].Right() < high.scale.x + 2);
    CHECK(!little.upright && little.marks.empty() && flat.marks.empty());
    CHECK(PlanOf({160, 60}).marks.size() == 4);  // fewer numbers where they would run into each other
    for (const ui::Size room : {ui::Size{20, 20}, {1, 1}, {2000, 20}, {20, 2000}})
        for (const ui::Rect& bar : PlanOf(room).bars) CHECK(bar.w >= 1 && bar.h >= 1);
}
