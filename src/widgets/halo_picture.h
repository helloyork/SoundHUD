// Paints heights as one closed soft shape round a circle: from the first at the top down both sides to the last at the bottom,
// in three layers, of which the outer ones reach further and are paler.
//
// Pure: memory in, memory out.
#pragma once

#include <cstdint>
#include <vector>

#include "ui/pixels.h"
#include "widgets/sound_settings.h"

namespace soundhud::widgets {

class HaloPicture {
public:
    // Of how many heights it is made: as many as make it lively, and few enough that it stays soft.
    static int HeightsOf(float scale, int width, int height);
    // A gradient goes from the top to the bottom on either side, or from the left to the right. Allocates nothing once it has painted at this size.
    void Paint(const std::vector<float>& heights, const Shade& ink, float seam, float scale, ui::Pixels& out);

private:
    static constexpr int kLayers = 3;

    void Measure(float scale, float seam, int width, int height);
    void Raise(const std::vector<float>& heights);

    // Both sides are the same, so there is one of these for each pixel on the right half and its twin on the left.
    struct Place {
        uint32_t pixel, twin;
        float away;          // from the middle
        float clear;         // how much of it is outside the hole
        float dark;          // and outside the hole with the seam in it
        uint16_t direction;  // which of the directions below it lies in
    };
    int width_ = 0, height_ = 0;  // that the places are of
    float scale_ = 0, seam_ = 0;
    float circle_ = 0, room_ = 0;  // where the shape is in silence, and how much further it reaches at most; pixels
    std::vector<Place> places_;

    // In each direction, from the top to the bottom.
    struct Direction {
        float edge[kLayers];     // how far each layer goes
        float upright[kLayers];  // how nearly its edge lies across the way out: 1, and less where it is steep
        ui::Color right, left;   // on either side
    };
    std::vector<Direction> directions_;
    std::vector<float> raised_, reach_;  // the heights as they are drawn, and what is in between
};

}  // namespace soundhud::widgets
