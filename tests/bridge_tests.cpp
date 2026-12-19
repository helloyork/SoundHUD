// A sound carried from one clock to another: how late it is heard and whether it ever breaks, with two devices that are
// made up here and whose clocks go wrong as those of real ones do.
#include "audio/bridge.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

#include "check.h"

using namespace soundhud::audio;

namespace {

constexpr double kPi = std::numbers::pi;

// What is played is a point that goes round a circle ten times a second: left its height, right its width. So every
// single frame says when it was recorded, and one that is out of place or too quiet is seen at once.
constexpr double kTurns = 10;

struct World {
    double inClock = 0, outClock = 0;  // how much faster than true, in parts of a million
    int inRate = 2400, outRate = 2400;  // a twentieth of real ones: the calculation is the same, and an hour takes a second
    double inPeriod = 0.01, outPeriod = 0.01;
    double waver = 0.0005;  // how much later than they should the devices' threads wake up, at most

    struct Result {
        double least = 1e9, most = 0, first = 0, last = 0;  // the delay in seconds
        double mean = 0;
        double worstStep = 0;   // how far one frame was from where the one before it leads, in frames
        double worstLevel = 0;  // how far from the full level
        int gaps = 0, jumps = 0;
    };
    // `standStill(t)`: whether the devices do without their threads just then.
    Result Run(double seconds, double settle, double stillFrom = 1e9, double still = 0) const {
        Bridge bridge(inRate, outRate, inPeriod);
        std::mt19937 random(7);
        std::uniform_real_distribution<double> some(0, 1);
        const double inTrue = inRate * (1 + inClock / 1e6), outTrue = outRate * (1 + outClock / 1e6);
        const size_t inPiece = static_cast<size_t>(std::lround(inPeriod * inRate)), outPiece = static_cast<size_t>(std::lround(outPeriod * outRate));
        const double inStep = static_cast<double>(inPiece) / inTrue, outStep = static_cast<double>(outPiece) / outTrue;
        const auto ticks = [](double t) { return static_cast<Ticks>((t + 1000) * kSecond); };
        std::vector<Frame> in(inPiece), out(outPiece);
        Result r;
        int64_t written = 0, pieces = 0, reads = 0;
        double before = -1, sum = 0;
        int64_t counted = 0;
        for (double t = 0.0031; t < seconds; t += outStep) {
            const double now = t + some(random) * waver;
            // What has been recorded is there a moment after its last frame was.
            while ((pieces + 1) * inStep + 0.0004 <= now) {
                for (size_t i = 0; i < inPiece; ++i) {
                    const double a = 2 * kPi * kTurns * static_cast<double>(written + static_cast<int64_t>(i)) / inTrue;
                    in[i] = {static_cast<float>(std::sin(a)), static_cast<float>(std::cos(a))};
                }
                bridge.Write(ticks(pieces * inStep + (some(random) - 0.5) * 0.0002), in.data(), inPiece);
                written += static_cast<int64_t>(inPiece);
                ++pieces;
            }
            if (t >= stillFrom && t < stillFrom + still) continue;  // nobody reads, and the device plays silence
            bridge.Read(ticks(now), 0, out.data(), outPiece);
            ++reads;
            for (size_t i = 0; i < outPiece; ++i) {
                const double level = std::hypot(out[i].left, out[i].right);
                if (t < settle) continue;
                r.worstLevel = std::max(r.worstLevel, std::abs(level - 1));
                if (level < 0.5) { before = -1; continue; }
                const double heard = t + static_cast<double>(i) / outTrue;
                const double angle = std::atan2(out[i].left, out[i].right) / (2 * kPi * kTurns);
                const double late = heard - angle - std::floor((heard - angle) * kTurns) / kTurns;  // up to a tenth of a second
                if (before >= 0) r.worstStep = std::max(r.worstStep, std::abs(late - before) * outRate);
                else if (!counted) r.first = late;
                before = r.last = late;
                r.least = std::min(r.least, late);
                r.most = std::max(r.most, late);
                sum += late;
                ++counted;
            }
        }
        r.mean = counted ? sum / static_cast<double>(counted) : 0;
        r.gaps = bridge.Gaps();
        r.jumps = bridge.Jumps();
        return r;
    }
};

}  // namespace

TEST(BridgeKeepsTheDelayForAnHour) {
    // The last two are nearly the same: it takes most of the hour for one to get a whole piece ahead of the other.
    for (const auto& [in, out] : {std::pair{0.0, 0.0}, {100.0, -100.0}, {-150.0, 150.0}, {0.0, 4.0}, {4.0, 0.0}}) {
        World w;
        w.inClock = in;
        w.outClock = out;
        const World::Result r = w.Run(3600, 60);
        // Without the bridge it would be 0.7 to 1.1 s late by now, or have run dry every minute.
        CHECK(r.gaps == 0 && r.jumps == 0);
        CHECK(r.least > 0.012 && r.most < 0.030);
        CHECK(std::abs(r.last - r.first) < 0.012);
        CHECK(r.worstLevel < 0.01 && r.worstStep < 0.05);
        if (r.worstLevel >= 0.01 || r.worstStep >= 0.05 || r.most >= 0.03)
            std::printf("    %+.0f %+.0f: %.1f to %.1f ms, mean %.1f, step %.4f, level %.4f\n", in, out, r.least * 1000, r.most * 1000, r.mean * 1000,
                        r.worstStep, r.worstLevel);
    }
}

TEST(BridgeGoesFromOneRateToAnother) {
    for (const auto& [in, out] : {std::pair{4410, 4800}, {4800, 4410}, {1600, 4800}, {9600, 4800}}) {
        World w;
        w.inRate = in;
        w.outRate = out;
        w.inClock = 60;
        const World::Result r = w.Run(300, 30);
        CHECK(r.gaps == 0 && r.jumps == 0 && r.most < 0.045);
        CHECK(r.worstLevel < 0.01 && r.worstStep < 0.05);
    }
}

TEST(BridgeIsFasterWithShorterPieces) {
    World w;
    const double usual = w.Run(120, 30).mean;
    w.inPeriod = w.outPeriod = 0.005;
    const World::Result r = w.Run(120, 30);
    CHECK(r.gaps == 0 && r.mean < usual - 0.005);
}

TEST(BridgeCatchesUpAfterAStandstill) {
    // The thread does not run for 80 ms, as when every processor is taken, and comes back to a heap of sound.
    World w;
    w.inClock = 50;
    const World::Result before = w.Run(60, 30), after = w.Run(120, 61, 60, 0.08);
    CHECK(after.jumps == 1 && after.gaps == 0);
    CHECK(after.most < before.most + 0.004);
}

TEST(BridgeStandsAMoreUnpunctualDevice) {
    World w;
    w.waver = 0.006;
    const World::Result r = w.Run(600, 60);
    CHECK(r.gaps <= 1 && r.most < 0.045);
}

TEST(BridgeIsSilentUntilThereIsSomething) {
    Bridge bridge(48000, 48000, 0.01);
    std::vector<Frame> out(480, Frame{1, 1});
    bridge.Read(1000 * kSecond, 0, out.data(), out.size());
    CHECK(std::all_of(out.begin(), out.end(), [](Frame f) { return f == Frame{}; }));
    CHECK(bridge.Delay() == 0 && bridge.Gaps() == 0 && bridge.Wanted() > 0.02 && bridge.Wanted() < 0.025);
    // It fades in, and out when nothing more comes.
    const std::vector<Frame> loud(480, Frame{0.5f, -0.5f});
    Ticks now = 1000 * kSecond;
    float steepest = 0, last = 0;
    for (int i = 0; i < 100; ++i, now += kSecond / 100) {
        if (i < 50) bridge.Write(now - kSecond / 100, loud.data(), loud.size());
        bridge.Read(now, 0, out.data(), out.size());
        for (const Frame f : out) {
            steepest = std::max(steepest, std::abs(f.left - last));
            last = f.left;
            CHECK(std::abs(f.left + f.right) < 1e-6f);
        }
        if (i == 40) CHECK(std::abs(last - 0.5f) < 0.001f);
    }
    CHECK(last == 0 && steepest < 0.01f && bridge.Gaps() == 1);
}

// ---------------------------------------------------------------- the output

namespace {

// An output that asks every 10 ms, and now and then takes several pieces at once and then none for as long.
struct Device {
    int burst = 1, every = 1;

    struct Result {
        int dry = 0, late = 0;  // how often it had too little after the beginning, and how often after the first ten seconds
        double wanted = 0;
        int counted = 0;        // by the supply
    };
    Result Run(int seconds) const {
        constexpr double kPiece = 0.01;
        Supply supply(kPiece);
        Result r;
        double queued = kPiece;
        int owed = 0;
        for (int i = 1; i < seconds * 100; ++i) {
            double take = kPiece;
            if (i == 1) take = 3 * kPiece;  // it fills itself
            else if (owed) take = 0, --owed;
            else if (i % every == 0) take = burst * kPiece, owed = burst - 1;
            if (take > queued + 1e-9 && i > 5) {
                ++r.dry;
                if (i > 1000) ++r.late;
            }
            queued = take > queued - 1e-9 ? 0 : queued - take;
            r.wanted = supply.Wanted(kPiece, queued);
            queued = std::max(queued, r.wanted);
        }
        r.counted = supply.Dry();
        return r;
    }
};

}  // namespace

TEST(SupplyIsOnePieceForASoundCard) {
    const Device::Result r = Device{}.Run(3600);
    CHECK(r.dry == 0 && r.counted == 0 && std::abs(r.wanted - 0.011) < 1e-6);
}

TEST(SupplyFindsOutWhatADeviceTakesAtOnce) {
    for (const int burst : {2, 4}) {
        const Device::Result r = Device{.burst = burst, .every = 30}.Run(1800);
        CHECK(r.dry == burst - 1 && r.counted == r.dry && r.late == 0);
        CHECK(std::abs(r.wanted - (burst * 0.01 + 0.001)) < 0.0011);
    }
}

TEST(SupplyHasALimit) {
    Supply supply(0.01);
    for (int i = 0; i < 100; ++i) CHECK(supply.Wanted(0.01, 0) < 0.062);  // it takes all there is, whatever there is
}

TEST(HabitsAreGivenUpWhenTheyAreNone) {
    Habit h(0.01);
    const auto pass = [&](int seconds) {
        for (int i = 0; i < seconds * 100; ++i) h.Saw(0.01), h.Pass(0.01);
    };
    pass(10);
    CHECK(h.Most() == 0.01);
    h.Saw(0.05);  // once
    pass(250);
    CHECK(h.Most() == 0.05);
    pass(600);
    CHECK(h.Most() == 0.01);
}

TEST(BridgeIsSoonAsLateAsItHasToBe) {
    // The devices get worse: every two seconds the newest sound is 1.6 ms older than it ever was when some is needed. By the
    // next time the delay has become what it has to be since. And that it is far too late for one moment is no reason to
    // leave anything out.
    Bridge bridge(48000, 48000, 0.01);
    const std::vector<Frame> loud(480, Frame{0.5f, 0.5f});
    std::vector<Frame> out(480);
    for (int i = 0; i < 3000; ++i) {
        const Ticks end = 1000 * kSecond + i * (kSecond / 100), age = kSecond / 100 + (i % 200 == 0 ? i / 200 * (kSecond / 625) : 0);
        bridge.Write(end - kSecond / 100, loud.data(), loud.size());
        bridge.Read(end + age, 0, out.data(), out.size());
        if (i && i % 200 == 0) CHECK(bridge.Delay() > bridge.Wanted() - 0.0005);
    }
    CHECK(bridge.Gaps() == 0 && bridge.Jumps() == 0 && bridge.Wanted() > 0.027);
}

namespace {

// As measured with virtual devices: an output that takes two pieces at once now and then and none the next time, and a
// microphone that gives nothing twice and then three pieces. Sooner or later both happen at once.
struct Virtual {
    int outEvery = 17, inEvery = 23;  // pieces of 10 ms
    int i = 0;

    // Both begin to run, and go on for so many pieces.
    template <class Each>
    void Run(Supply& supply, Bridge& bridge, int pieces, Each each) {
        const std::vector<Frame> loud(480, Frame{0.5f, 0.5f});
        std::vector<Frame> out;
        int owedIn = 0;
        size_t queued = 480;
        for (const int end = i + pieces; i < end;) {
            ++i;
            const Ticks now = 1000 * kSecond + i * (kSecond / 100);
            ++owedIn;
            if (i % inEvery > 1)
                for (; owedIn; --owedIn) bridge.Write(now - owedIn * (kSecond / 100), loud.data(), loud.size());
            const size_t take = i % outEvery == 0 ? 960 : i % outEvery == 1 ? 0 : 480;
            queued -= std::min(take, queued);
            const size_t full = static_cast<size_t>(std::lround(supply.Wanted(0.01, static_cast<double>(queued) / 48000) * 48000));
            if (full > queued) {
                out.resize(full - queued);
                bridge.Read(now + kSecond / 1000, queued, out.data(), out.size());
                queued = full;
            }
            each();
        }
    }
};

}  // namespace

TEST(BridgeKnowsTheDevicesAgainWhenTheyComeBack) {
    // The output goes after 18 s, and is back 4 s later. Every way to be unpunctual has been seen by then, though some show
    // only every ten seconds.
    for (const auto& [outEvery, inEvery] : {std::pair{17, 1009}, {1009, 23}, {701, 907}, {61, 23}}) {
        Virtual devices{outEvery, inEvery};
        Supply supply(0.01);
        Bridge bridge(48000, 48000, 0.01);
        devices.Run(supply, bridge, 1800, [] {});
        const double before = bridge.Delay();
        CHECK(bridge.Gaps() + supply.Dry() > 0);
        devices.i += 400;

        // Anew, all of that has to be found out again, with a break each time: that was how it did it.
        Virtual same = devices;
        Supply freshSupply(0.01);
        Bridge freshBridge(48000, 48000, 0.01);
        same.Run(freshSupply, freshBridge, 2800, [] {});
        CHECK(freshBridge.Gaps() + freshSupply.Dry() > 0);

        Supply nextSupply(0.01, &supply);
        Bridge nextBridge(48000, 48000, 0.01, bridge.Known());
        double least = 1, most = 0;
        devices.Run(nextSupply, nextBridge, 2800, [&] {
            if (nextBridge.Delay() > 0) least = std::min(least, nextBridge.Delay()), most = std::max(most, nextBridge.Delay());
        });
        CHECK(nextBridge.Gaps() + nextBridge.Jumps() + nextSupply.Dry() == 0);
        CHECK(least > before - 0.012 && most < before + 0.012);
        if (nextBridge.Gaps() + nextSupply.Dry() || most >= before + 0.012 || least <= before - 0.012)
            std::printf("    %d, %d: %d gaps, %d dry, %.1f ms before, then %.1f to %.1f\n", outEvery, inEvery, nextBridge.Gaps(), nextSupply.Dry(), before * 1000,
                        least * 1000, most * 1000);
    }
}

TEST(BridgeStandsTwoVirtualDevices) {
    Supply supply(0.01);
    Bridge bridge(48000, 48000, 0.01);
    int gaps = 0, dry = 0;
    double least = 1, most = 0;
    constexpr int kMinute = 6000;
    Virtual devices;
    devices.Run(supply, bridge, 10 * kMinute, [&] {
        if (devices.i == kMinute) gaps = bridge.Gaps(), dry = supply.Dry();
        if (devices.i >= kMinute) least = std::min(least, bridge.Delay()), most = std::max(most, bridge.Delay());
    });
    CHECK(gaps + dry <= 6);  // until it knows them
    CHECK(bridge.Gaps() == gaps && supply.Dry() == dry && bridge.Jumps() == 0);
    CHECK(least > 0.05 && most < 0.075);  // 30 ms of one, 20 of the other, 10 for both at once
    if (bridge.Gaps() != gaps || most >= 0.075) std::printf("    %d gaps in a minute, %d in ten; %.1f to %.1f ms\n", gaps, bridge.Gaps(), least * 1000, most * 1000);
}

TEST(BridgeExpectsMoreOfAnIrregularDevice) {
    // As measured with a virtual microphone: three pieces at once, every 30 ms. After a while one heap comes 4 ms later than
    // any before, and again some seconds later. A device that has shown how irregular it is gets the room for that beforehand,
    // and it costs no more delay afterwards.
    Bridge bridge(48000, 48000, 0.01);
    const std::vector<Frame> loud(480, Frame{0.5f, 0.5f});
    std::vector<Frame> out(120);  // 2.5 ms, so that it matters when within a piece a heap comes
    const auto ticks = [](double ms) { return 1000 * kSecond + static_cast<Ticks>(ms * (kSecond / 1000)); };
    int heap = 1, before = 0;
    double usual = 0;
    for (int i = 1; i < 16000; ++i) {
        const double now = 2.5 * i;
        for (; 30 * heap + (heap > 600 && heap % 100 == 0 ? 5 : 1) <= now; ++heap)
            for (int k = 3; k; --k) bridge.Write(ticks(30 * heap - 10 * k), loud.data(), loud.size());
        bridge.Read(ticks(now), 0, out.data(), out.size());
        if (heap == 600) before = bridge.Gaps(), usual = bridge.Wanted();
    }
    CHECK(before == 1);  // the first heap, which could not be known
    CHECK(bridge.Gaps() == before && bridge.Jumps() == 0 && std::abs(bridge.Wanted() - usual) < 1e-6);
}
