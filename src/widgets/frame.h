// What there is round the view of a widget.
#pragma once

#include <functional>
#include <memory>

#include "ui/cover_tones.h"
#include "ui/grip.h"
#include "ui/motion.h"
#include "ui/pixel_sheet.h"
#include "ui/view.h"
#include "widgets/inks.h"
#include "widgets/kept.h"
#include "widgets/sound_view.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

// The view, and behind it the background that the user wants. This is all there is in a window of its own.
class WidgetBody : public ui::View {
public:
    void SetContent(std::unique_ptr<ui::View> content);
    // `inks`: the colours of the widget, for those that are made of them.
    void SetBackground(Backing backing, float corners = WidgetLook{}.corners, const Inks& inks = {});
    // For Backing::Cover: the cover that is to be seen, or none. Its colours come a moment later, and go over into each other.
    void SetCover(std::shared_ptr<const ui::cover_tones::Cover> cover);
    void SetCoverTones(const std::optional<ui::Tones>& tones);  // instead, at once
    const std::optional<ui::Tones>& CoverTones() const { return to_; }  // that it has, or is going over to
    float Radius() const;  // of the background, as round as it can be at this size; without one, of the usual one
    // Of everything in it. For where the layer has to stay opaque because there is more on it.
    void SetOpacity(float opacity);

protected:
    void OnLayout() override;
    void OnFrame(double now) override;
    void Paint(ui::Canvas& canvas) override;
    void PaintOver(ui::Canvas& canvas) override;

private:
    void AskForTones();
    void GoOverTo(const std::optional<ui::Tones>& tones);
    void PaintTones(ui::Canvas& canvas, const ui::Tones& tones, bool moving);

    Backing backing_ = Backing::None;
    float corners_ = WidgetLook{}.corners;
    float opacity_ = 1;
    Inks inks_;

    std::shared_ptr<const ui::cover_tones::Cover> cover_;
    std::shared_ptr<int> asked_;      // while the colours of it are being worked out
    std::optional<ui::Tones> from_, to_;  // of the cover before and of this one; none: there is none, and it is dark
    ui::Transition over_{1};          // from the one to the other
    Pace pace_{60};

    // A background in several colours is made once and then only drawn.
    ui::PixelSheet sheet_;
    std::optional<ui::Tones> painted_;  // what is on it, and how round
    float paintedRadius_ = 0;
};

// A widget of this type, small and still, on a tile: its miniature, with the background that it has.
void ShowSmall(const WidgetType& type, const WidgetLook& look, const json::Value& settings, WidgetBody* body);

// A widget on the overlay, the root of a layer: it can be taken hold of anywhere, to move it, or by its edges, to resize
// it, and an outline says so. As with ui::PanelFrame, this only says what the user does.
class WidgetFrame : public ui::View {
public:
    WidgetFrame();

    WidgetBody& Body() const { return *body_; }
    void SetSelected(bool selected);
    // It is of no use any more, and stays to be seen while it fades.
    void Retire();

    // Taken hold of by these sides, or by all of it (0), until onDrop. Positions are the pointer's, in the window.
    std::function<void(unsigned sides, ui::Point pointer)> onGrab;
    std::function<void(ui::Point pointer)> onDrag;
    std::function<void()> onDrop;

protected:
    bool TakesPointer() const override { return !retired_; }
    View* HitTest(ui::Point p) override;
    ui::Cursor CursorAt(ui::Point p) const override;
    void OnAttached() override;
    void OnHoverChanged() override { Invalidate(); }
    void OnPress(const ui::PointerEvent& e) override;
    void OnDrag(const ui::PointerEvent& e) override;
    void OnRelease(const ui::PointerEvent&) override { OnCancel(); }
    void OnCancel() override;
    void OnReset() override { held_ = false; }
    void PaintOver(ui::Canvas& canvas) override;
    float PaintOutset() const override;

private:
    WidgetBody* body_;
    bool selected_ = false;
    bool retired_ = false;
    bool held_ = false;
    unsigned sides_ = 0;
};

}  // namespace soundhud::widgets
