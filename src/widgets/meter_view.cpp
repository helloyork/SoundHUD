#include "widgets/meter_view.h"

#include <algorithm>
#include <cmath>

#include "core/log.h"
#include "ui/canvas.h"
#include "ui/theme.h"
#include "widgets/level.h"
#include "widgets/outlines.h"
#include "widgets/strips.h"

namespace soundhud::widgets {

using namespace ui;

namespace {

constexpr float kEdge = 2;                          // DIPs round everything, for the dark seam
constexpr float kRounding = 3, kPeak = 2;           // of a bar, and how wide the mark of the peak is
constexpr float kType = 10.5f;                      // of the scale
constexpr float kScaleHeight = 15, kScaleWidth = 24;
constexpr float kLeastMark = 26, kLeastUprightMark = 15;  // from one mark to the next

float PartOf(float decibels) { return std::clamp(1 - decibels / kSilenceDb, 0.0f, 1.0f); }

}  // namespace

MeterPlan PlanOf(Size room) {
    MeterPlan plan{.upright = room.h > room.w};
    const float along = plan.upright ? room.h : room.w, across = plan.upright ? room.w : room.h;
    const bool scaled = plan.upright ? across >= 48 && along >= 110 : across >= 36 && along >= 150;
    const float beside = !scaled ? 0 : plan.upright ? kScaleWidth : kScaleHeight;
    const float gap = std::clamp(across * 0.07f, 2.0f, 6.0f), thick = std::max(1.0f, (across - 2 * kEdge - beside - gap) / 2);
    const float length = std::max(1.0f, along - 2 * kEdge);
    for (int i = 0; i < 2; ++i) {
        const float at = kEdge + i * (thick + gap);
        plan.bars[i] = plan.upright ? Rect{at, kEdge, thick, length} : Rect{kEdge, at, length, thick};
    }
    if (!scaled) return plan;
    plan.scale = plan.upright ? Rect{across - beside, 0, beside, along} : Rect{0, across - beside, along, beside};
    const float least = plan.upright ? kLeastUprightMark : kLeastMark;
    int step = 10;
    for (const int wider : {20, 30})
        if (length * static_cast<float>(step) / -kSilenceDb < least) step = wider;
    for (int db = 0; db > kSilenceDb; db -= step) plan.marks.push_back({db, length * PartOf(static_cast<float>(db))});
    return plan;
}

void PaintMeter(Canvas& canvas, const Meter& meter, const MeterPlan& plan, const MeterLook& look) {
    for (int i = 0; i < 2; ++i) {
        const Rect all = canvas.Snap(plan.bars[i]);
        const float length = plan.upright ? all.h : all.w, thick = plan.upright ? all.w : all.h, round = std::min(thick / 2, kRounding);
        if (NeedsEdge(look.ground)) canvas.Fill(all.Outset(kSeamWidth), round + kSeamWidth, Black(0.4f));
        canvas.Fill(all, round, look.ground == Ground::Light ? PaletteOf(look.ground).track : White(0.16f));
        const float level = PartOf(meter.Level(i)), peak = PartOf(meter.Peak(i));
        if (const float now = level * length; now > 0.5f) {
            const Rect bar = plan.upright ? Rect{all.x, all.Bottom() - now, all.w, now} : Rect{all.x, all.y, now, all.h};
            const float corner = std::min(round, now / 2);
            // Always the same gradient, along all of the scale, so that there is one brush and not another for each level.
            if (!look.ink.into) canvas.Fill(bar, corner, look.ink.ink);
            else if (plan.upright) canvas.FillVertical(bar, corner, *look.ink.into, look.ink.ink, all.y, all.Bottom());
            else canvas.FillHorizontal(bar, corner, look.ink.ink, *look.ink.into, all.x, all.Right());
        }
        if (const float at = peak * length; at > kPeak) {
            const Color ink = Mix(look.ink.At(peak), look.ground == Ground::Light ? Black(1) : White(1), 0.35f);
            if (plan.upright) canvas.Fill({all.x, all.Bottom() - at, all.w, kPeak}, kPeak / 2, ink);
            else canvas.Fill({all.x + at - kPeak, all.y, kPeak, all.h}, kPeak / 2, ink);
        }
    }
}

// ---------------------------------------------------------------- on the screen

class MeterView::Bars : public SoundView {
public:
    explicit Bars(std::shared_ptr<MeterSound> sound) : SoundView(sound), sound_(std::move(sound)) {}
    void SetLook(const Inks& inks, Ground ground) {
        inks_ = inks;
        ground_ = ground;
        Invalidate();
    }
    void SetPlan(const MeterPlan& plan) { plan_ = plan; }

protected:
    bool Rests() const override { return sound_->meter.Flat(); }
    void Paint(Canvas& canvas) override { PaintMeter(canvas, sound_->meter, plan_, {.ink = inks_.Now(ground_), .ground = ground_}); }

private:
    const std::shared_ptr<MeterSound> sound_;
    MeterPlan plan_;
    Inks inks_;
    Ground ground_ = Ground::Screen;
};

// The numbers. On whatever is on the screen they have a dark halo, as everything that is read there.
class MeterView::Scale : public View {
public:
    void SetGround(Ground ground) {
        if (ground == ground_) return;
        ground_ = ground;
        Invalidate();
    }
    void SetPlan(const MeterPlan& plan) {
        plan_ = plan;
        Invalidate();
    }

protected:
    void Paint(Canvas& canvas) override {
        Microsoft::WRL::ComPtr<ID2D1Factory> factory;
        canvas.D2D()->GetFactory(&factory);
        const Size size = GetSize();
        for (const MeterPlan::Mark& mark : plan_.marks) {
            const TextShape words = ShapeOf(mark.decibels ? Fmt(L"\x2212%d", -mark.decibels) : L"0", factory.Get());
            const float width = words.width * kType, high = kType * kCap;
            Point at;
            if (plan_.upright) {
                const float middle = size.h - kEdge - mark.at;
                at = {size.w - kEdge - width, std::clamp(middle + high / 2, kEdge + high, size.h - kEdge)};
            } else {
                at = {std::clamp(kEdge + mark.at - width / 2, kEdge, size.w - kEdge - width), size.h - kEdge};
            }
            if (NeedsEdge(ground_)) PaintHalo(canvas, words.shape.Get(), at, kType, 2);
            PaintShape(canvas, words.shape.Get(), at, kType, NeedsEdge(ground_) ? White(0.92f) : ground_ == Ground::Light ? PaletteOf(ground_).second : theme::kTextDim);
        }
    }

private:
    MeterPlan plan_;
    Ground ground_ = Ground::Screen;
};

MeterView::MeterView(std::shared_ptr<MeterSound> sound) {
    bars_ = &Add<Bars>(std::move(sound));
    scale_ = &Add<Scale>();
}

SoundView& MeterView::Sound() { return *bars_; }

void MeterView::SetLook(const Inks& inks, Ground ground) {
    bars_->SetLook(inks, ground);
    scale_->SetGround(ground);
}

void MeterView::OnLayout() {
    const MeterPlan plan = PlanOf(GetSize());
    const Rect all = LocalBounds();
    bars_->SetPlan(plan);
    bars_->Arrange(plan.upright ? Rect{0, 0, all.w - plan.scale.w, all.h} : Rect{0, 0, all.w, all.h - plan.scale.h});
    scale_->SetPlan(plan);
    scale_->SetVisible(!plan.marks.empty());
    scale_->Arrange(plan.scale);
}

}  // namespace soundhud::widgets
