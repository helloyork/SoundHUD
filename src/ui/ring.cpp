#include "ui/ring.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace soundhud::ui {

using Microsoft::WRL::ComPtr;

void PaintRing(Canvas& canvas, Point center, float radius, float width, float left, Color color) {
    if (left <= 0 || radius <= 0) return;
    ID2D1DeviceContext* dc = canvas.D2D();
    if (left >= 1) return dc->DrawEllipse({{center.x, center.y}, radius, radius}, canvas.Brush(color), width);
    const auto at = [&](float turn) {
        const float a = turn * 2 * std::numbers::pi_v<float>;
        return D2D1::Point2F(center.x + radius * std::sin(a), center.y - radius * std::cos(a));
    };
    ComPtr<ID2D1Factory> factory;
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    ComPtr<ID2D1StrokeStyle> round;
    dc->GetFactory(&factory);
    if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
    sink->BeginFigure(at(1 - left), D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc({at(1), {radius, radius}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, left > 0.5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL});
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (FAILED(sink->Close())) return;
    factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND), nullptr, 0, &round);
    dc->DrawGeometry(path.Get(), canvas.Brush(color), width, round.Get());
}

}  // namespace soundhud::ui
