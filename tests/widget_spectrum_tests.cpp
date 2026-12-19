// The spectrum: that each sound is where it belongs and as high as it is loud, however many bands there are and however often
// somebody looks; and the pictures made of it.
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "check.h"
#include "sound_player.h"
#include "widgets/level.h"
#include "widgets/spectrum.h"
#include "widgets/spectrum_picture.h"
#include "widgets/spectrum_widget.h"

using namespace soundhud;
using namespace soundhud::widgets;
using audio::Frame;
using audio::kRate;
using audio::kSecond;

namespace {

constexpr FrequencyAxis kAxes[] = {FrequencyAxis::Logarithmic, FrequencyAxis::Linear};

Frame Both(float v) { return {v, v}; }

// What it is after `seconds`, looked at `rate` times a second.
void Watch(SoundPlayer& player, Spectrum& spectrum, double seconds, int rate = 60) {
    const audio::Ticks from = player.now;
    for (int i = 1; i <= static_cast<int>(std::lround(seconds * rate)); ++i) {
        player.Until(from + i * kSecond / rate);
        spectrum.Follow(player.ring, player.ring.End(), 1.0 / rate, true);
    }
}

int Highest(const std::vector<float>& heights) { return static_cast<int>(std::ranges::max_element(heights) - heights.begin()); }

// One top, and everything lower the further it is away from that, until there is nothing.
bool OnePeak(const std::vector<float>& heights, int top) {
    for (int i = 1; i < static_cast<int>(heights.size()); ++i) {
        const bool rises = heights[i] > heights[i - 1] + 0.012f, falls = heights[i] < heights[i - 1] - 0.012f;
        if (i <= top ? falls : rises) return false;
    }
    return true;
}

ui::Pixels Canvas(int width, int height) { return {width, height, std::vector<uint32_t>(static_cast<size_t>(width) * height)}; }
int AlphaAt(const ui::Pixels& p, int x, int y) { return static_cast<int>(p.data[static_cast<size_t>(y) * p.width + x] >> 24); }

}  // namespace

TEST(FourierFindsATone) {
    constexpr int kSize = 64;
    const Fourier fourier(kSize);
    std::vector<float> re(kSize), im(kSize);
    for (int i = 0; i < kSize; ++i) re[i] = static_cast<float>(std::cos(2 * std::numbers::pi * 5 * i / kSize)), im[i] = 0.25f;
    fourier.Transform(re.data(), im.data());
    for (int k = 0; k < kSize; ++k) {
        const float expected = k == 5 || k == kSize - 5 ? kSize / 2.0f : 0;
        CHECK(std::fabs(re[k] - expected) < 1e-3f && std::fabs(im[k] - (k ? 0 : 0.25f * kSize)) < 1e-3f);
    }
}

TEST(SpectrumOfASineIsOnePeakAtItsPlace) {
    for (const FrequencyAxis axis : kAxes)
        for (const int bands : {8, 21, 48, 96})
            for (const double hz : {55.0, 100.0, 440.0, 1000.0, 3520.0, 12000.0})
                for (const int rate : {30, 60, 144}) {
                    SoundPlayer player([hz](int64_t i) { return Both(0.1f * SineAt(i, hz)); });
                    Spectrum spectrum;
                    spectrum.SetBands(bands, axis);
                    Watch(player, spectrum, 0.6, rate);
                    const std::vector<float>& heights = spectrum.Heights();
                    const int top = Highest(heights);
                    // The band it is in, or the next one where it is at the edge between the two.
                    const bool there = hz > Spectrum::Begin(top, bands, axis) * 0.985f && hz < Spectrum::Begin(top + 1, bands, axis) * 1.015f;
                    const bool clean = OnePeak(heights, top);
                    if (!there || !clean) printf("    %g Hz in %d bands, axis %d, at %d a second: band %d\n", hz, bands, static_cast<int>(axis), rate, top);
                    CHECK(there && clean);
                }
}

TEST(SpectrumHasOneScale) {
    // All of a sine in one band: as high as its level says. Ten decibels more are as much higher wherever they are.
    const auto height = [](float amplitude) {
        SoundPlayer player([amplitude](int64_t i) { return Both(amplitude * SineAt(i, 1000)); });
        Spectrum spectrum;
        spectrum.SetBands(8, FrequencyAxis::Logarithmic);
        Watch(player, spectrum, 1);
        return *std::ranges::max_element(spectrum.Heights());
    };
    CHECK(std::fabs(height(1) - 1) < 0.005f);
    CHECK(std::fabs(height(0.1f) - 50.0f / 70) < 0.005f);
    CHECK(std::fabs(height(0.01f) - 30.0f / 70) < 0.005f);
    CHECK(height(0.0002f) == 0);
    // On one side only as high as on both, and one side does not show up in the other.
    SoundPlayer left([](int64_t i) { return Frame{0.1f * SineAt(i, 1000), 0.01f * SineAt(i, 5000)}; });
    Spectrum spectrum;
    spectrum.SetBands(9, FrequencyAxis::Logarithmic);  // of an octave each
    Watch(left, spectrum, 1);
    CHECK(std::fabs(spectrum.Heights()[4] - 50.0f / 70) < 0.01f && std::fabs(spectrum.Heights()[7] - 30.0f / 70) < 0.01f);
}

// Pink noise has the same energy in each octave: of white noise, the part below a frequency that falls with it. Made as a
// sum of noises that change at half the rate of the one before.
TEST(SpectrumOfPinkNoiseIsLevel) {
    float held[16] = {};
    SoundPlayer player([&held](int64_t i) {
        float sum = NoiseAt(i, 99);
        for (int k = 0; k < 14; ++k) {
            if (i % (int64_t{1} << k) == 0) held[k] = NoiseAt(i, k);
            sum += held[k];
        }
        return Both(0.03f * sum);
    });
    Spectrum spectrum;
    spectrum.SetBands(9, FrequencyAxis::Logarithmic);
    std::vector<double> energy(9);
    for (int i = 0; i < 400; ++i) {
        Watch(player, spectrum, 0.1, 10);
        for (int k = 0; k < 9; ++k) energy[k] += spectrum.Energy()[k];
    }
    double least = 1e9, most = 0;
    for (int k = 0; k < 8; ++k) least = std::min(least, energy[k]), most = std::max(most, energy[k]);
    const double apart = 10 * std::log10(most / least);
    if (apart > 2) for (const double e : energy) printf("    %.2f dB\n", 10 * std::log10(e / 400));
    CHECK(apart < 2);
}

TEST(SpectrumMovesByTheClockNotByThePicture) {
    // A tone that begins and ends: as high at 30 pictures a second as at 120.
    const auto after = [](double seconds, int rate) {
        SoundPlayer player([](int64_t i) { return i < kRate / 2 ? Both(0.3f * SineAt(i, 1000)) : Frame{}; });
        Spectrum spectrum;
        spectrum.SetBands(8, FrequencyAxis::Logarithmic);
        Watch(player, spectrum, seconds, rate);
        return *std::ranges::max_element(spectrum.Heights());
    };
    for (const double at : {0.1, 0.2, 0.5, 0.8, 1.1}) CHECK(std::fabs(after(at, 30) - after(at, 120)) < 0.08f);
    CHECK(after(0.1, 60) > 0.75f * after(0.5, 60));        // fast up
    CHECK(after(0.8, 60) > 0.55f * after(0.5, 60));        // slow down
    CHECK(after(2, 60) == 0);
}

TEST(SpectrumOfSilenceIsFlat) {
    SoundPlayer player([](int64_t i) { return i < kRate / 5 ? Both(0.5f * SineAt(i, 300)) : Frame{}; });
    Spectrum spectrum;
    CHECK(spectrum.Flat());
    Watch(player, spectrum, 0.2);
    CHECK(!spectrum.Flat());
    for (int i = 0; i < 180; ++i) spectrum.Follow(player.ring, player.ring.End(), 1.0 / 60, false);
    CHECK(spectrum.Flat());
    // Other bands: at once where they belong, not from nothing.
    Watch(player, spectrum, 0);
    SoundPlayer tone([](int64_t i) { return Both(0.1f * SineAt(i, 1000)); });
    Watch(tone, spectrum, 0.5);
    const float before = *std::ranges::max_element(spectrum.Heights());
    CHECK(spectrum.SetBands(47, FrequencyAxis::Logarithmic) && !spectrum.SetBands(47, FrequencyAxis::Logarithmic));
    spectrum.Follow(tone.ring, tone.ring.End(), 0, true);
    CHECK(std::fabs(*std::ranges::max_element(spectrum.Heights()) - before) < 0.05f);
}

TEST(SpectrumPictureStaysInsideAtEverySize) {
    for (const SpectrumStyle style : {SpectrumStyle::Bars, SpectrumStyle::Line, SpectrumStyle::Ring})
        for (const bool mirrored : {false, true})
            for (const int bars : {8, 48, 96})
                for (const auto& [width, height, scale] : {std::tuple{1, 1, 1.0f}, {3, 40, 1.0f}, {48, 32, 1.0f}, {540, 180, 1.5f}, {200, 400, 2.0f}}) {
                    const SpectrumLook look{.style = style, .bars = bars, .mirrored = mirrored};
                    const int bands = SpectrumPicture::BandsIn(look, scale, width, height);
                    CHECK(bands >= 1 && bands <= std::max(96, width));
                    ui::Pixels out = Canvas(width, height);
                    SpectrumPicture().Paint(std::vector<float>(static_cast<size_t>(bands), 1.0f), look, scale, out);
                    SpectrumPicture().Paint({0.5f}, look, scale, out);  // fewer than it asked for
                    if (width < 48) continue;
                    // Full, it reaches the top, and there is nothing cut off there: the dark edge is all outside.
                    SpectrumPicture().Paint(std::vector<float>(static_cast<size_t>(bands), 1.0f), look, scale, out);
                    int most = 0, above = 0;
                    const int from = style == SpectrumStyle::Ring ? (height - std::min(width, height)) / 2 : 0;
                    for (int x = 0; x < width; ++x) {
                        above = std::max(above, AlphaAt(out, x, from));
                        for (int y = from; y < from + static_cast<int>(6 * scale); ++y) most = std::max(most, AlphaAt(out, x, y));
                    }
                    CHECK(most > 200 && above < 200);
                }
}

TEST(SpectrumRingIsTheSameOnBothSidesWhenMirrored) {
    const SpectrumLook look{.style = SpectrumStyle::Ring, .bars = 32, .mirrored = true};
    ui::Pixels out = Canvas(200, 200);
    const int bands = SpectrumPicture::BandsIn(look, 1, 200, 200);
    std::vector<float> heights(static_cast<size_t>(bands));
    for (int i = 0; i < bands; ++i) heights[i] = 0.2f + 0.8f * (i % 5) / 4;
    SpectrumPicture().Paint(heights, look, 1, out);
    int wrong = 0;
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 100; ++x) wrong += std::abs(AlphaAt(out, x, y) - AlphaAt(out, 199 - x, y)) > 2;
    CHECK(wrong == 0);
}

TEST(SpectrumSettingsComeBackAndNonsenseIsTheDefault) {
    SpectrumSettings s;
    CHECK(LoadSpectrum(json::Value()) == s && LoadSpectrum(SaveSpectrum(s)) == s);
    s = {.sound = {.microphone = true, .inks = {Spot::Violet, Spot::Accent}, .fade = false}, .style = SpectrumStyle::Ring, .bars = 64,
         .axis = FrequencyAxis::Linear, .lineWidth = 3.5f, .smoothing = 0.9f, .mirrored = true};
    const std::optional<json::Value> read = json::Parse(json::Dump(SaveSpectrum(s)));
    CHECK(read && LoadSpectrum(*read) == s);
    const std::optional<json::Value> odd = json::Parse(
        R"({"style": "spiral", "bars": 100000, "axis": 3, "lineWidth": -2, "smoothing": "much", "mirrored": 1, "colour": "red", "gradient": 5, "later": 1})");
    CHECK(odd.has_value());
    if (!odd) return;
    const SpectrumSettings now = LoadSpectrum(*odd);
    CHECK(now.style == SpectrumStyle::Bars && now.bars == SpectrumSettings::kMostBars && now.axis == FrequencyAxis::Logarithmic);
    CHECK(now.lineWidth == SpectrumSettings::kLeastLine && now.smoothing == SpectrumSettings{}.smoothing && !now.mirrored && now.sound == SoundSettings{});
    CHECK(SaveSpectrum(now, *odd)[L"later"].AsInt() == 1);
}
