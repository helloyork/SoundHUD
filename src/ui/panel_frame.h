// The outside of a panel: a body with a title bar, by which it is moved, folded up and closed, and edges by
// which it is resized.
//
// The frame is the root of a layer, and only says what the user does with it. Whoever owns the layer decides
// where it goes, sets its bounds while it is dragged, and calls GlideTo for what follows by itself.
//
//   Layer& layer = scene.AddLayer();
//   auto& frame = layer.SetRoot<PanelFrame>(Tr(Str::AppVolume));  // which also gives the layer the room it needs
//   frame.SetContent(std::make_unique<List>());
//   layer.SetBounds({40, 40, 380, 420});
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "ui/backdrop.h"
#include "ui/controls.h"
#include "ui/layout.h"

namespace soundhud::ui {

class PanelFrame : public Card {
public:
    static constexpr float kTitleHeight = 40;  // all of a panel that is folded up

    explicit PanelFrame(std::wstring title);
    ~PanelFrame() override;

    // Another title, and the tips of the buttons on the title bar in the language of the moment.
    void Retell(std::wstring title);

    // What is under the title bar, in all the room there is.
    void SetContent(std::unique_ptr<View> content);
    // What is on the title bar between the title and the buttons, at the right: a choice the whole panel follows, and
    // which would otherwise take a line of its own. It gets no more than the room there is. May be null.
    void SetBar(std::unique_ptr<View> bar);
    // The content is of no use any more. It stays to be seen while the panel folds up or fades, but nothing
    // reaches it. The same for what is on the title bar.
    void RetireContent();

    // The ground of the whole panel, title bar and hairline included, in these colours, which it goes over to from those it
    // has; with none, in those of the look again. What lies on it goes with it (theme::PaintWith). It belongs to the content:
    // once the panel is folded up there is none.
    void SetGround(const std::optional<Tones>& tones);
    std::optional<Tones> GroundTones() const;  // that it has, or is going over to
    // The panel that this is in, for a content that has a ground to give. Null when it is in none.
    static PanelFrame* Around(const View& content);

    // Folded up: the chevron points the other way, and only the width can be changed. The height is the owner's.
    void SetCollapsed(bool collapsed);
    bool Collapsed() const { return collapsed_; }

    // Takes the layer there. Another place alone is DWM's work. Another size is drawn in each frame; the content
    // has its larger size all the way and is covered or uncovered, not squeezed.
    void GlideTo(const Rect& bounds, float seconds);
    // Where the layer would have arrived, at once.
    void EndGlide();

    // The panel was taken hold of by these sides, or by the title bar (0), and is dragged until onDrop. Positions are
    // the pointer's, in the window. A drag that the system breaks off is dropped where it is.
    std::function<void(unsigned sides, Point pointer)> onGrab;
    std::function<void(Point pointer)> onDrag;
    std::function<void()> onDrop;
    std::function<void()> onCollapse;  // the chevron, or a double click on the title bar
    std::function<void()> onClose;

    unsigned SidesAt(Point p) const;  // by which sides a press there takes hold of the panel, in its own coordinates

protected:
    View* HitTest(Point p) override;
    Cursor CursorAt(Point p) const override;
    void OnAttached() override;
    void OnPress(const PointerEvent& e) override;
    void OnDrag(const PointerEvent& e) override;
    void OnRelease(const PointerEvent& e) override;
    void OnCancel() override;
    void OnReset() override;
    void OnFrame(double now) override;
    void Paint(Canvas& canvas) override;
    void PaintOver(Canvas& canvas) override;

private:
    class Holder;
    class Body;
    class Bar;
    struct Ground;

    void Arrived();
    void GoOver(double now);

    Label* title_;
    Bar* bar_;
    Body* body_;
    IconButton* chevron_;
    IconButton* close_;
    bool collapsed_ = false;
    bool held_ = false;    // between onGrab and onDrop
    unsigned sides_ = 0;   // it is held by these
    Rect from_, to_;       // of a glide that changes the size
    Transition way_;       // 0 at `from_`, 1 at `to_`
    bool gliding_ = false;
    std::unique_ptr<Ground> ground_;  // only while it is not that of the look
    bool seen_ = false;               // it has been painted
};

}  // namespace soundhud::ui
