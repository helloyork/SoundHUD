// Paints heights as columns of cells that are lit from below: flat ones like the lights of an amplifier, or round points in a
// square grid. Those that are off can just be seen.
//
// The topmost cell of a column is lit by as much as the height reaches into it. So nothing goes on and off between two
// pictures, also when a height stays right between two cells.
//
// Pure: memory in, memory out.
#pragma once

#include <cstdint>
#include <vector>

#include "ui/pixels.h"
#include "widgets/sound_settings.h"

namespace soundhud::widgets {

// So many columns side by side, whole pixels wide and equally far apart, so that all of them look the same: as many as are
// wanted, but none narrower than `least` pixels with its gap. Where so much would be left over at the sides that it shows,
// a few more or a few less fill the width.
struct Columns {
    int count = 1, pitch = 1;
};
Columns ColumnsIn(int wanted, int width, int least);

struct CellsLook {
    bool round = false;     // points
    int columns = 48;       // there are fewer where there is no room for so many
    bool mirrored = false;  // the same upwards and downwards from the middle; otherwise they stand on the bottom edge
    Shade ink;              // a gradient goes up from the bottom, one colour to a row, or across, one to a column
    float seam = 0.4f;      // of what is lit; 0: there is a background
    bool onLight = false;   // a light one
};

class CellsPicture {
public:
    static int ColumnsOf(const CellsLook& look, float scale, int width, int height);
    // Allocates nothing once it has painted at this size.
    void Paint(const std::vector<float>& heights, const CellsLook& look, float scale, ui::Pixels& out);

private:
    // Every cell has the same number of pixels, its gap with it, and lies on them in the same way.
    struct Grid {
        int columns = 0, rows = 0;  // the rows of the upper half where it is mirrored
        int wide = 0, high = 0;     // of a cell with its gap
        int left = 0, foot = 0;     // where the first column begins, and where the lowest row ends
        bool operator==(const Grid&) const = default;
    };
    static Grid GridOf(const CellsLook& look, float scale, int width, int height);
    void Shape(const CellsLook& look, float scale);

    Grid grid_;  // that these were made for
    bool round_ = false;
    float scale_ = 0, seam_ = 0;
    std::vector<float> solid_, dark_;  // how much of each pixel of a cell that is lit it covers, and how much its seam
    std::vector<float> faint_;         // the same of one that is off
    std::vector<float> from_;          // how far each pixel is from the middle, of points

    std::vector<uint32_t> off_, lit_;  // the pixels of a cell that is off, and of a lit one in each row, or in each column
};

}  // namespace soundhud::widgets
