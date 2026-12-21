// The spectrum: that each sound is where it belongs and as high as it is loud, however many bands there are and however often
// somebody looks; and the pictures made of it.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <new>
#include <optional>
#include <string>
#include <vector>

#include "check.h"
#include "sound_player.h"
#include "ui_stage.h"
#include "widgets/level.h"
#include "widgets/spectrum.h"
#include "widgets/spectrum_picture.h"
#include "widgets/spectrum_widget.h"

using namespace soundhud;
using namespace soundhud::widgets;
using audio::Frame;
using audio::kRate;
using audio::kSecond;

// Counts what this thread allocates, for the test that a picture allocates nothing.
static thread_local int g_allocated = 0;
void* operator new(size_t size) {
    ++g_allocated;
    if (void* const memory = std::malloc(size ? size : 1)) return memory;
    throw std::bad_alloc();
}
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, size_t) noexcept { std::free(memory); }

namespace {

constexpr SpectrumStyle kStyles[] = {SpectrumStyle::Bars, SpectrumStyle::Peaks, SpectrumStyle::Segments, SpectrumStyle::Dots,
                                     SpectrumStyle::Reflection, SpectrumStyle::Line, SpectrumStyle::Ring, SpectrumStyle::Halo};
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
// How light a pixel is on a ground of this grey, 0 to 255.
int LightOn(uint32_t pixel, int ground) {
    const int rgb = static_cast<int>((pixel >> 16 & 255) + (pixel >> 8 & 255) + (pixel & 255)) / 3;
    return rgb + ground * (255 - static_cast<int>(pixel >> 24)) / 255;
}
// Heights that have nothing to do with their neighbours, the same in every run.
std::vector<float> Uneven(int count) {
    std::vector<float> heights(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) heights[i] = static_cast<float>(i * 37 % 64) / 63;
    return heights;
}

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

// It rests, and then falls faster and faster; and does so alike however often somebody looks.
TEST(SpectrumMarksRestAndFallByTheClock) {
    // The band is at 0.9 for a moment, and gone.
    const auto after = [](double seconds, int rate) {
        SpectrumMarks marks;
        marks.Follow({0.9f, 0.2f}, 1.0 / rate);
        for (int i = 0; i < static_cast<int>(std::lround(seconds * rate)); ++i) marks.Follow({0, 0.2f}, 1.0 / rate);
        CHECK(marks.Places()[1] == 0.2f);
        return marks.Places()[0];
    };
    for (const double at : {0.1, 0.4, 0.5, 0.7, 0.9, 1.1, 1.3, 1.6}) {
        CHECK(std::fabs(after(at, 30) - after(at, 144)) < 0.012f);
        CHECK(std::fabs(after(at, 60) - after(at, 144)) < 0.012f);
    }
    CHECK(after(0.45, 60) == 0.9f);
    const float first = after(0.6, 60) - after(0.8, 60), second = after(0.8, 60) - after(1, 60);
    CHECK(first > 0 && second > 1.4f * first);
    CHECK(after(1.6, 60) == 0);

    SpectrumMarks marks;
    CHECK(marks.Landed());
    marks.Follow({0.5f, 0}, 0);
    CHECK(!marks.Landed() && marks.Places() == std::vector<float>({0.5f, 0}));
    marks.Follow({0.8f, 0.1f}, 0.01);
    CHECK(marks.Places()[0] == 0.8f);
    // A band that it meets on its way takes it along, and it rests again.
    for (int i = 0; i < 60; ++i) marks.Follow({0.6f, 0.1f}, 0.02);
    CHECK(marks.Places()[0] == 0.6f);
    marks.Follow({0.1f, 0.1f}, 0.3);
    CHECK(marks.Places()[0] == 0.6f);
    // Other bands: nothing is left of those before, also when there are as many.
    marks.Restart();
    marks.Follow({0.1f, 0.3f}, 0);
    CHECK(marks.Places() == std::vector<float>({0.1f, 0.3f}));
    marks.Follow({0, 0, 0}, 0);
    CHECK(marks.Places().size() == 3 && marks.Landed());
}

// Bars and the ring look as they always did: people have them on their desktops. The numbers are from version 0.1.0. They say
// where on the picture there is how much of what, so one that is painted differently has another one, while a pixel here
// and there that is rounded the other way, as on another processor, makes hardly a difference.
TEST(SpectrumBarsAndRingArePaintedAsBefore) {
    const auto number = [](const ui::Pixels& p) {
        int64_t sum = 0;
        for (size_t i = 0; i < p.data.size(); ++i)
            for (int byte = 0; byte < 4; ++byte)
                sum += static_cast<int64_t>(p.data[i] >> (8 * byte) & 255) * (static_cast<int64_t>((i * 4 + byte) * 2654435761u % 4294967296u % 17) - 8);
        return sum;
    };
    constexpr int64_t kBefore[] = {-2816, 12098, 12932, 25066,   82284,   33650,  -18482, -13417, -25473,  -48201, 76614,   62849,
                                   19303, -7836, -4796, -177412, -612294, 176250, 16982,  -5155,  -128784, 49324,  -360861, 205257};
    const int64_t* before = kBefore;
    for (const SpectrumStyle style : {SpectrumStyle::Bars, SpectrumStyle::Ring})
        for (const bool mirrored : {false, true})
            for (const auto& [width, height, scale] : {std::tuple{48, 32, 1.0f}, {96, 40, 1.0f}, {320, 120, 1.0f}, {255, 255, 1.5f}, {480, 180, 1.5f}, {640, 240, 2.0f}}) {
                const SpectrumLook look{.style = style, .bars = width < 300 ? 32 : 48, .mirrored = mirrored, .ink = {ui::Rgb(0x4CC2FF), ui::Rgb(0xFFB84D)},
                                        .seam = height % 60 ? 0.4f : 0.0f};
                ui::Pixels out = Canvas(width, height);
                SpectrumPicture().Paint(Uneven(SpectrumPicture::BandsIn(look, scale, width, height)), look, scale, out);
                const int64_t now = number(out);
                if (std::llabs(now - *before) > 150) printf("    style %d, %dx%d, mirrored %d: %lld and not %lld\n", static_cast<int>(style), width, height, mirrored, now, *before);
                CHECK(std::llabs(now - *before++) <= 150);
            }
}

TEST(SpectrumPictureStaysInsideAtEverySize) {
    // Behind the last pixel there is something that must stay as it is.
    constexpr uint32_t kGuard = 0xDEADBEEF;
    constexpr size_t kGuards = 4096;
    for (const SpectrumStyle style : kStyles)
        for (const bool mirrored : {false, true})
            for (const float scale : {1.0f, 1.5f, 2.0f}) {
                const SpectrumLook look{.style = style, .bars = 48, .lineWidth = 8, .mirrored = mirrored};
                SpectrumPicture picture;
                int wrong = 0;
                for (int width = 1; width <= 34; ++width)
                    for (int height = 1; height <= 34; ++height) {
                        const size_t pixels = static_cast<size_t>(width) * height;
                        ui::Pixels out{width, height, std::vector<uint32_t>(pixels + kGuards, kGuard)};
                        const int bands = SpectrumPicture::BandsIn(look, scale, width, height);
                        picture.Paint(std::vector<float>(static_cast<size_t>(bands), 1.0f), look, scale, out);
                        if (style != SpectrumStyle::Ring) wrong += std::count(out.data.begin() + pixels, out.data.end(), kGuard) != kGuards;
                        // Everything in the picture was painted, and in colours that there are.
                        for (size_t i = 0; i < pixels; ++i) wrong += out.data[i] == kGuard || (out.data[i] >> 16 & 255) > (out.data[i] >> 24) + 1;
                    }
                CHECK(wrong == 0);
            }
    for (const SpectrumStyle style : kStyles)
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
                    const bool round = style == SpectrumStyle::Ring || style == SpectrumStyle::Halo;
                    const int from = round ? (height - std::min(width, height)) / 2 : 0;
                    for (int x = 0; x < width; ++x) {
                        above = std::max(above, AlphaAt(out, x, from));
                        for (int y = from; y < from + static_cast<int>(6 * scale); ++y) most = std::max(most, AlphaAt(out, x, y));
                    }
                    // What of a halo goes that far is its palest layer.
                    if (style == SpectrumStyle::Halo) CHECK(most > 40 && above < most);
                    else CHECK(most > 200 && above < 200);
                }
}

TEST(SpectrumPictureAllocatesNothingTheSecondTime) {
    for (const SpectrumStyle style : kStyles)
        for (const bool mirrored : {false, true}) {
            const SpectrumLook look{.style = style, .mirrored = mirrored};
            ui::Pixels out = Canvas(540, 180);
            const std::vector<float> heights = Uneven(SpectrumPicture::BandsIn(look, 1.5f, 540, 180)), none(heights.size());
            SpectrumPicture picture;
            const int before = g_allocated;
            picture.Paint(none, none, look, 1.5f, out);
            CHECK(g_allocated > before);  // it does count
            const int first = g_allocated;
            for (int i = 0; i < 3; ++i) picture.Paint(heights, heights, look, 1.5f, out);
            CHECK(g_allocated == first);
        }
}

// When the sound moves by very little the picture does as well: no cell goes on at once, and none of the layers jumps.
TEST(SpectrumPicturesFollowSmoothly) {
    for (const SpectrumStyle style : kStyles)
        for (const float seam : {0.0f, 0.4f}) {
            const SpectrumLook look{.style = style, .bars = 24, .seam = seam};
            const int bands = SpectrumPicture::BandsIn(look, 1, 160, 100);
            SpectrumPicture picture;
            ui::Pixels before = Canvas(160, 100), now = before;
            int most = 0;
            constexpr int kTimes = 1000;
            for (int i = 0; i <= kTimes; ++i) {
                std::vector<float> heights(static_cast<size_t>(bands), static_cast<float>(i) / kTimes);
                picture.Paint(heights, look, 1, now);
                if (i > 0)
                    for (size_t k = 0; k < now.data.size(); ++k)
                        for (int byte = 0; byte < 32; byte += 8)
                            most = std::max(most, std::abs(static_cast<int>(now.data[k] >> byte & 255) - static_cast<int>(before.data[k] >> byte & 255)));
                std::swap(before, now);
            }
            // A tenth of a pixel, of an edge that goes from nothing to all.
            if (most > 40) printf("    style %d, seam %g: %d\n", static_cast<int>(style), seam, most);
            CHECK(most <= 40);
        }
}

// White on a white page is there all the same, and what is off is no grey block.
TEST(SpectrumCanBeSeenOnWhiteAndOnBlack) {
    for (const SpectrumStyle style : kStyles)
        for (const auto& [width, height, scale] : {std::tuple{48, 32, 1.0f}, {160, 64, 1.0f}, {480, 180, 1.5f}}) {
            const SpectrumLook look{.style = style};
            ui::Pixels out = Canvas(width, height);
            const int bands = SpectrumPicture::BandsIn(look, scale, width, height);
            SpectrumPicture().Paint(std::vector<float>(static_cast<size_t>(bands), 0.6f), look, scale, out);
            int darkest = 255, lightest = 0;
            for (const uint32_t pixel : out.data) darkest = std::min(darkest, LightOn(pixel, 255)), lightest = std::max(lightest, LightOn(pixel, 0));
            CHECK(darkest < 190 && lightest > 235);
            if (style != SpectrumStyle::Segments && style != SpectrumStyle::Dots) continue;
            SpectrumPicture().Paint(std::vector<float>(static_cast<size_t>(bands), 0.0f), look, scale, out);
            int64_t onWhite = 0, onBlack = 0;
            for (const uint32_t pixel : out.data) onWhite += LightOn(pixel, 255), onBlack += LightOn(pixel, 0);
            const int64_t all = static_cast<int64_t>(out.data.size());
            CHECK(onWhite / all > 235 && onWhite / all < 255 && onBlack > 0 && onBlack / all < 20);
        }
}

TEST(SpectrumReflectionIsPalerShorterAndFades) {
    const SpectrumLook look{.style = SpectrumStyle::Reflection, .bars = 20, .seam = 0};
    ui::Pixels out = Canvas(200, 150);
    SpectrumPicture().Paint(std::vector<float>(20, 0.5f), look, 1, out);
    const int x = 5;  // in the middle of the first bar
    int above = 0, below = 0;
    for (int y = 0; y < 100; ++y) above += AlphaAt(out, x, y) == 255;
    for (int y = 100; y < 150; ++y) below += AlphaAt(out, x, y) > 0;
    CHECK(above > 40 && below > 0.5f * above && below < 0.75f * above);
    CHECK(AlphaAt(out, x, 106) > AlphaAt(out, x, 115) && AlphaAt(out, x, 115) > AlphaAt(out, x, 125) && AlphaAt(out, x, 106) < 128);
    // Up to the edge of the picture there is nothing left of it, however loud it is.
    SpectrumPicture().Paint(std::vector<float>(20, 1.0f), look, 1, out);
    CHECK(AlphaAt(out, x, 149) <= 2);
}

TEST(SpectrumHaloIsClosedAndTheSameOnBothSides) {
    for (const auto& [width, height] : {std::pair{200, 200}, {201, 140}}) {
        const SpectrumLook look{.style = SpectrumStyle::Halo};
        ui::Pixels out = Canvas(width, height);
        const int bands = SpectrumPicture::BandsIn(look, 1, width, height);
        SpectrumPicture().Paint(Uneven(bands), look, 1, out);
        int apart = 0, open = 0;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width / 2; ++x) apart += out.data[static_cast<size_t>(y) * width + x] != out.data[static_cast<size_t>(y) * width + width - 1 - x];
        // Whichever way one goes from the middle, there is the hole first and then the shape.
        for (int i = 0; i < 360; ++i) {
            int solid = 0;
            for (float away = 0; away < height / 2.0f - 1; away += 0.5f) {
                const float angle = static_cast<float>(i) * std::numbers::pi_v<float> / 180;
                const int alpha = AlphaAt(out, static_cast<int>(width / 2.0f + away * std::sin(angle)), static_cast<int>(height / 2.0f - away * std::cos(angle)));
                if (away < 0.4f * height / 2) open += alpha != 0;
                solid += alpha > 230;
            }
            open += solid < 2;
        }
        CHECK(apart == 0 && open == 0);
        // In silence a thin ring.
        SpectrumPicture().Paint(std::vector<float>(static_cast<size_t>(bands), 0.0f), look, 1, out);
        int64_t covered = 0;
        for (const uint32_t pixel : out.data) covered += (pixel >> 24) > 128;
        CHECK(covered > 200 && covered < 2000);
    }
}

// Heights that are nearly alike make a shape all the same, and equal ones a round one.
TEST(SpectrumHaloShowsSmallDifferences) {
    const SpectrumLook look{.style = SpectrumStyle::Halo};
    const int bands = SpectrumPicture::BandsIn(look, 1, 200, 200);
    // How far it goes from the middle to the right, where the middle one of the heights is.
    const auto reach = [&](float others, float middle) {
        std::vector<float> heights(static_cast<size_t>(bands), others);
        for (int i = bands / 2 - 1; i <= bands / 2 + bands % 2; ++i) heights[static_cast<size_t>(i)] = middle;
        ui::Pixels out = Canvas(200, 200);
        SpectrumPicture().Paint(heights, look, 1, out);
        const auto away = [&](int dx, int dy) {
            int last = 0;
            for (int i = 0; i < 100; ++i)
                if (AlphaAt(out, 100 + dx * i, 100 + dy * i) > 20) last = i;
            return last;
        };
        return std::pair{away(1, 0), away(0, -1)};
    };
    const auto [round, up] = reach(0.6f, 0.6f);
    CHECK(std::abs(round - up) <= 1 && round > 60 && round < 90);
    const auto [high, besideHigh] = reach(0.6f, 0.7f);
    const auto [low, besideLow] = reach(0.6f, 0.5f);
    CHECK(high - low >= 14 && besideHigh == up && besideLow == up);  // the heights alone would make it 10
    CHECK(reach(1, 1).first >= 98 && reach(0, 0).first < 55);
}

// What has been let go is still falling when the last bar is down.
TEST(SpectrumWithMarksIsDrawnUntilTheLastHasLanded) {
    const auto rests = [](SpectrumStyle style) {
        SoundPlayer player([](int64_t i) { return i < kRate ? Both(0.3f * SineAt(i, 1000)) : Frame{}; });
        const auto sound = std::make_shared<SpectrumSound>([&player] { return player.now; });
        sound->ring = std::shared_ptr<const audio::Ring>(std::shared_ptr<void>(), &player.ring);
        sound->spectrum.SetSmoothing(0);
        ui::Stage stage;
        auto view = std::make_unique<SpectrumView>(sound);
        view->SetLook({.style = style}, FrequencyAxis::Logarithmic);
        stage.Add({0, 0, 320, 120}).Root().Insert(0, std::move(view));
        const audio::Ticks from = player.now;
        double flat = 0, landed = 0, still = 0;
        for (int i = 1; i <= 500; ++i) {
            const double at = i / 100.0;
            player.Until(from + i * kSecond / 100);
            const bool drawn = stage.Run(0.005) > 0;
            if (at < 1.2) continue;
            if (!flat && sound->spectrum.Flat()) flat = at;
            if (!landed && sound->marks.Landed()) landed = at;
            if (drawn) still = at;
        }
        CHECK(flat > 0 && landed > flat + 0.5);
        return std::pair{still - flat, still - landed};
    };
    const auto [bars, unseen] = rests(SpectrumStyle::Bars);
    CHECK(bars < 0.05);
    const auto [peaks, last] = rests(SpectrumStyle::Peaks);
    CHECK(peaks > 0.5 && last > -0.05 && last < 0.05);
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
    for (const SpectrumStyle style : kStyles) {
        s.style = style;
        CHECK(LoadSpectrum(SaveSpectrum(s)) == s);
    }
    const std::optional<json::Value> odd = json::Parse(
        R"({"style": "spiral", "bars": 100000, "axis": 3, "lineWidth": -2, "smoothing": "much", "mirrored": 1, "colour": "red", "gradient": 5, "later": 1})");
    CHECK(odd.has_value());
    if (!odd) return;
    const SpectrumSettings now = LoadSpectrum(*odd);
    CHECK(now.style == SpectrumStyle::Bars && now.bars == SpectrumSettings::kMostBars && now.axis == FrequencyAxis::Logarithmic);
    CHECK(now.lineWidth == SpectrumSettings::kLeastLine && now.smoothing == SpectrumSettings{}.smoothing && !now.mirrored && now.sound == SoundSettings{});
    CHECK(SaveSpectrum(now, *odd)[L"later"].AsInt() == 1);
}
