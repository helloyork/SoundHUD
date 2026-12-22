// Paints the bands of a spectrum: as bars, alone, with marks above them or over their reflection; as columns of cells or of
// points (cells_picture.h); as a line that shines; as bars round a ring, or as a soft shape round it (halo_picture.h).
//
// Pure: memory in, memory out.
#pragma once

#include <cstdint>
#include <vector>

#include "ui/pixels.h"
#include "widgets/cells_picture.h"
#include "widgets/halo_picture.h"
#include "widgets/spectrum.h"
#include "widgets/strips.h"

namespace soundhud::widgets {

enum class SpectrumStyle { Bars, Peaks, Segments, Dots, Reflection, Line, Ring, Halo };
// What of the look below is of use to a style. The line and the halo have as many bands as look right, only the line has a
// width, and a reflection or a halo is the same on two sides already.
constexpr bool HasBars(SpectrumStyle s) { return s != SpectrumStyle::Line && s != SpectrumStyle::Halo; }
constexpr bool HasLine(SpectrumStyle s) { return s == SpectrumStyle::Line; }
constexpr bool CanMirror(SpectrumStyle s) { return s != SpectrumStyle::Reflection && s != SpectrumStyle::Halo; }

struct SpectrumLook {
    SpectrumStyle style = SpectrumStyle::Bars;
    int bars = 48;           // there are fewer where there is no room for so many
    float lineWidth = 2.5f;  // DIPs, of the line
    // Everything that is not round: the same upwards and downwards from the middle; otherwise they stand on the bottom edge. The ring:
    // the same on the left as on the right, from the lowest at the top to the highest at the bottom; otherwise once round.
    bool mirrored = false;
    Shade ink;               // a gradient goes up from the bottom, from the top of the ring to its bottom on either side, or across
    float seam = 0.4f;       // as of a waveform
    bool onLight = false;    // what is paler than the bars on anything else is darker on a light background
};

class SpectrumPicture {
public:
    // Of how many bands a picture of this size in pixels is made.
    static int BandsIn(const SpectrumLook& look, float scale, int width, int height);
    // `heights`: of so many bands, from 0 to 1. `marks`: where the marks of SpectrumStyle::Peaks are, in the same way; right
    // above the bars if there are none. Allocates nothing once it has painted at this size.
    void Paint(const std::vector<float>& heights, const std::vector<float>& marks, const SpectrumLook& look, float scale, ui::Pixels& out);
    void Paint(const std::vector<float>& heights, const SpectrumLook& look, float scale, ui::Pixels& out) { Paint(heights, {}, look, scale, out); }

private:
    void PaintBars(const std::vector<float>& heights, const SpectrumLook& look, float scale, ui::Pixels& out);
    void PaintPeaks(const std::vector<float>& heights, const std::vector<float>& marks, const SpectrumLook& look, float scale, ui::Pixels& out);
    void PaintReflection(const std::vector<float>& heights, const SpectrumLook& look, float scale, ui::Pixels& out);
    void PaintLine(const std::vector<float>& heights, const SpectrumLook& look, float scale, ui::Pixels& out);
    void PaintRing(const std::vector<float>& heights, const SpectrumLook& look, float scale, ui::Pixels& out);

    Strips strips_;
    CellsPicture cells_;
    HaloPicture halo_;
    std::vector<float> line_, slopes_;

    // Where each pixel of the ring is, worked out once for a size: which bar it belongs to, and how far along and beside it.
    struct Round {
        int width = 0, height = 0, bars = 0;
        float seam = 0;
        bool operator==(const Round&) const = default;
    };
    struct Place {
        uint32_t pixel;
        uint16_t bar;
        float along;         // from the middle of its round foot, outwards
        float aside;         // the square of how far it is from the line through the middle of the bar
        float solid, dark;   // how much of it the bar and the seam cover where it goes on
    };
    Round round_;
    std::vector<Place> places_;
    std::vector<ui::Color> colors_;
    std::vector<float> tips_;
};

}  // namespace soundhud::widgets
