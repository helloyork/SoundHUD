// A sound carried from one clock to another: how late it is heard and whether it ever breaks, with two devices that are
// made up here and whose clocks go wrong as those of real ones do.
#include "audio/bridge.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

#include "check.h"

using namespace mixbar::audio;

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
        Bridge bridge(inRate, outRate, inPeriod, outPeriod);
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
    for (const auto& [in, out] : {std::pair{0.0, 0.0}, {100.0, -100.0}, {-150.0, 150.0}}) {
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
    Bridge bridge(48000, 48000, 0.01, 0.01);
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
