#include "overlay/rail_plan.h"

#include <algorithm>
#include <cmath>

#include "ui/geometry.h"

namespace soundhud::overlay {

namespace {

constexpr float kAround = 6, kBetween = 2, kLineRoom = 4;
// The height of a button: what it has where there is room, and the least, with 5 left above the icon and below the name.
constexpr float kMost = 58, kLeast = 50;

}  // namespace

float RailPlan::Top(int index) const {
    const float top = around + index * (button + gap);
    return index >= panels && line > 0 ? top + gap + 2 * lineRoom + line : top;
}

RailPlan PlanRail(int chosen, int fixed, float room, float scale) {
    const auto snap = [scale](float dips) { return ui::SnapToPixel(dips, scale); };
    const auto with = [&](int panels, float button) {
        RailPlan p{.panels = panels, .fixed = fixed, .button = button, .gap = snap(kBetween), .around = snap(kAround), .lineRoom = snap(kLineRoom)};
        if (panels && fixed) p.line = std::max(1.0f, std::floor(scale)) / scale;
        p.height = p.Buttons() ? p.Top(p.Buttons() - 1) + button + p.around : 2 * p.around;
        return p;
    };
    constexpr float kHair = 0.01f;
    const float least = snap(kLeast), most = snap(kMost);
    int panels = std::max(0, chosen);
    while (panels && with(panels, least).height > room + kHair) --panels;
    const RailPlan high = with(panels, most);
    if (high.height <= room + kHair || !high.Buttons()) return high;
    // The buttons share what is missing.
    const float over = (high.height - room) / static_cast<float>(high.Buttons());
    return with(panels, std::max(least, std::floor((most - over) * scale + kHair) / scale));
}

int PlaceInHand(float at, int now, int count) {
    constexpr float kClearly = 0.6f;
    return std::fabs(at - static_cast<float>(now)) > kClearly ? std::clamp(static_cast<int>(std::lround(at)), 0, std::max(0, count - 1)) : now;
}

PanelIds Reordered(PanelIds ids, const Known& known, int from, int to) {
    std::vector<size_t> places;  // of the known ones
    for (size_t i = 0; i < ids.size(); ++i)
        if (known(ids[i])) places.push_back(i);
    const int count = static_cast<int>(places.size());
    if (from < 0 || to < 0 || from >= count || to >= count) return ids;
    for (int i = from; i != to; i += from < to ? 1 : -1) std::swap(ids[places[i]], ids[places[from < to ? i + 1 : i - 1]]);
    return ids;
}

PanelIds With(PanelIds ids, const std::wstring& id, const PanelIds& before) {
    if (std::find(ids.begin(), ids.end(), id) != ids.end()) return ids;
    auto next = std::find(before.begin(), before.end(), id);
    auto at = ids.end();
    if (next != before.end())
        while (++next != before.end() && (at = std::find(ids.begin(), ids.end(), *next)) == ids.end()) {}
    ids.insert(at, id);
    return ids;
}

PanelIds Without(PanelIds ids, const std::wstring& id) {
    std::erase(ids, id);
    return ids;
}

}  // namespace soundhud::overlay
