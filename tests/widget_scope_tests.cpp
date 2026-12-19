// The oscilloscope: what is steady stands still, what is not keeps its place as well as it can, and the curve is the sound.
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "check.h"
#include "sound_player.h"
#include "widgets/scope.h"
#include "widgets/scope_picture.h"
#include "widgets/scope_widget.h"

using namespace soundhud;
using namespace soundhud::widgets;
using audio::Frame;
using audio::kRate;
using audio::kSecond;

namespace {

using Curve = std::vector<float>;

Curve CurveOf(const Scope& scope) {
    Curve all(240);
    for (size_t i = 0; i < all.size(); ++i) all[i] = scope.At((i + 0.5) / all.size());
    return all;
}

// Every picture of `seconds`, 60 in each.
std::vector<Curve> Pictures(SoundPlayer& player, Scope& scope, double seconds) {
    std::vector<Curve> all;
    const audio::Ticks from = player.now;
    for (int i = 1; i <= static_cast<int>(seconds * 60); ++i) {
        player.Until(from + i * kSecond / 60);
        scope.Follow(player.ring, player.ring.End(), 1.0 / 60, true);
        all.push_back(CurveOf(scope));
    }
    return all;
}

// How far the curve is from where it was, at the most.
float Moved(const Curve& a, const Curve& b) {
    float most = 0;
    for (size_t i = 0; i < a.size(); ++i) most = std::max(most, std::fabs(a[i] - b[i]));
    return most;
}

// 1: the same shape, 0: nothing to do with each other.
double Alike(const Curve& a, const Curve& b) {
    double ab = 0, aa = 0, bb = 0;
    for (size_t i = 0; i < a.size(); ++i) ab += a[i] * b[i], aa += a[i] * a[i], bb += b[i] * b[i];
    return aa > 0 && bb > 0 ? ab / std::sqrt(aa * bb) : 0;
}

// A voice: 18 overtones of a pitch that rises and falls, the strongest where the mouth lets them through, which changes as
// well, in syllables.
Frame Voice(int64_t i) {
    const double t = static_cast<double>(i) / kRate, turns = 130 * t - 8 * std::cos(2 * std::numbers::pi * 0.7 * t) / (2 * std::numbers::pi * 0.7);
    const double pitch = 130 + 8 * std::sin(2 * std::numbers::pi * 0.7 * t), low = 500 + 200 * std::sin(t * 5), high = 1500 + 500 * std::sin(t * 3.1);
    double sum = 0;
    for (int k = 1; k <= 18; ++k) {
        const double hz = k * pitch, a = (hz - low) / 120, b = (hz - high) / 180;
        sum += (1 / (1 + a * a) + 0.5 / (1 + b * b) + 0.08 / k) * std::sin(2 * std::numbers::pi * std::fmod(k * turns, 1.0) + k * k * 0.4);
    }
    const float v = static_cast<float>(0.25 * sum * (0.6 + 0.4 * std::sin(2 * std::numbers::pi * 3 * t)));
    return {v, v};
}

}  // namespace

TEST(ScopeHoldsATone) {
    for (const float length : {10.0f, 20.0f, 50.0f})
        for (const double hz : {41.0, 100.0, 317.3, 440.0, 1234.5, 5000.0}) {
            SoundPlayer player([hz](int64_t i) { const float v = 0.25f * SineAt(i, hz); return Frame{v, v}; });
            Scope scope;
            scope.SetLength(length);
            const std::vector<Curve> all = Pictures(player, scope, 1);
            float most = 0;
            for (size_t i = 10; i < all.size(); ++i) most = std::max(most, Moved(all[10], all[i]));
            if (most > 0.02f) printf("    %g Hz, %g ms: %.3f\n", hz, length, most);
            CHECK(most <= 0.02f);
            // In the middle it goes up through zero, and it is as high as everything that is so loud.
            CHECK(std::fabs(scope.At(0.5)) < 0.01f && scope.At(0.5 + 0.1 / (hz * length / 1000)) > 0.2f);
            if (hz > 100) CHECK(std::fabs(*std::ranges::max_element(all.back()) - 0.5f) < 0.02f);
        }
}

TEST(ScopeHoldsASoundThatCrossesZeroManyTimesInAPeriod) {
    SoundPlayer player([](int64_t i) {
        const float v = 0.2f * SineAt(i, 110) + 0.25f * SineAt(i, 330) + 0.15f * SineAt(i + 60, 550) + 0.1f * SineAt(i, 1210);
        return Frame{v, 0.1f * v};
    });
    Scope scope;
    const std::vector<Curve> all = Pictures(player, scope, 2);
    float most = 0;
    for (size_t i = 10; i < all.size(); ++i) most = std::max(most, Moved(all[10], all[i]));
    CHECK(most < 0.03f);
}

TEST(ScopeFollowsAVoiceWithoutJumping) {
    for (const float length : {20.0f, 40.0f}) {
        SoundPlayer player(Voice);
        Scope scope;
        scope.SetLength(length);
        const std::vector<Curve> all = Pictures(player, scope, 4);
        double sum = 0;
        int jumps = 0;
        for (size_t i = 11; i < all.size(); ++i) {
            const double alike = Alike(all[i - 1], all[i]);
            sum += alike;
            jumps += alike < 0.6;
        }
        const double mean = sum / (all.size() - 11);
        if (mean < 0.9 || jumps > 2) printf("    %g ms: %.3f, %d jumps\n", length, mean, jumps);
        CHECK(mean > 0.9 && jumps <= 2);
    }
}

TEST(ScopeKeepsTheShapeAndShowsTheLouderSide) {
    // Twice as loud is higher by a root, and nothing else is different.
    const auto curve = [](float left, float right) {
        SoundPlayer player([=](int64_t i) { const float v = SineAt(i, 200) + 0.4f * SineAt(i, 600); return Frame{left * v, right * v}; });
        Scope scope;
        return Pictures(player, scope, 0.5).back();
    };
    const Curve loud = curve(0.4f, 0.4f), quiet = curve(0.1f, 0.1f);
    for (size_t i = 0; i < loud.size(); ++i) CHECK(std::fabs(loud[i] - 2 * quiet[i]) < 0.02f);
    CHECK(Moved(curve(0.1f, 0), quiet) < 0.01f && Moved(curve(0, 0.1f), quiet) < 0.01f);
}

TEST(ScopeOfSilenceIsALine) {
    SoundPlayer player([](int64_t) { return Frame{}; });
    Scope scope;
    CHECK(scope.Flat());
    for (const Curve& c : Pictures(player, scope, 0.3)) CHECK(*std::ranges::max_element(c) == 0);
    CHECK(scope.Flat());
    scope.Follow(player.ring, player.ring.End(), 0, false);
    CHECK(scope.Flat() && scope.At(0) == 0 && scope.At(1) == 0);
    ui::Pixels out{120, 41, std::vector<uint32_t>(120 * 41)};
    ScopePicture().Paint(scope, {.lineWidth = 3}, 1, out);
    const auto alpha = [&](int x, int y) { return out.data[static_cast<size_t>(y) * 120 + x] >> 24; };
    CHECK(alpha(60, 20) == 255 && alpha(60, 12) == 0 && alpha(60, 28) == 0);
}

TEST(ScopePictureHasNoHolesInAnEdge) {
    // Straight up and down: the line is there at every height in between, also where many frames fall on one pixel.
    for (const int width : {40, 300}) {
        Scope scope;
        scope.SetLength(50);
        scope.Hold([](double place) { return std::fmod(place * 4 + 1, 1) < 0.5 ? 0.8f : -0.8f; });
        ui::Pixels out{width, 100, std::vector<uint32_t>(static_cast<size_t>(width) * 100)};
        ScopePicture().Paint(scope, {}, 1, out);
        for (int y = 20; y < 80; ++y) {
            uint32_t most = 0;
            for (int x = width / 2 - 4; x < width / 2 + 4; ++x) most = std::max(most, out.data[static_cast<size_t>(y) * width + x] >> 24);
            CHECK(most > 200);
        }
    }
    ui::Pixels none;
    ScopePicture().Paint(Scope(), {}, 1, none);
}

TEST(ScopeSettingsComeBackAndNonsenseIsTheDefault) {
    const ScopeSettings s{.sound = {.program = L"c:/a.exe", .programName = L"a", .inks = {Spot::Green}}, .duration = 35, .lineWidth = 4.5f};
    const std::optional<json::Value> read = json::Parse(json::Dump(SaveScope(s)));
    CHECK(read && LoadScope(*read) == s && LoadScope(json::Value()) == ScopeSettings{});
    const std::optional<json::Value> odd = json::Parse(R"({"duration": 1e9, "lineWidth": null, "fade": "no"})");
    CHECK(odd && LoadScope(*odd) == (ScopeSettings{.duration = Scope::kMostLength}));
}
