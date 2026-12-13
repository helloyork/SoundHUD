// The notice card on screen: what Services::notices is.
//
// It sits at the bottom centre of the work area, above the taskbar, rises in, stays for a moment and
// fades. A new notice while it is there changes what it says and starts the moment again, without another
// entrance; of several in quick succession, the last stays. The mouse goes through it. DWM runs its
// movements; the process draws it once.
#pragma once

#include "ui/controls.h"
#include "ui/layout.h"
#include "ui/notice.h"
#include "ui/picture.h"
#include "ui/window.h"

namespace mixbar::ui {

// The card itself, in one line: the icon of a program, or else the glyph; what it is about; what happened to it, or how loud
// it is.
class NoticeView : public Card {
public:
    static constexpr float kPicture = 28;  // the icon's size

    NoticeView();
    void Set(const Notice& notice);

private:
    // Both side by side. Where there is no room for both, the title is cut short first, but not below half of the room.
    class Words : public View {
    public:
        Words();
        Label* title;
        Label* text;

    protected:
        Size OnMeasure(Size available) override;
        void OnLayout() override;
    };

    // As full as it is loud, with a mark where it can get no louder.
    class Bar : public View {
    public:
        void Set(const Notice::Level& level, bool muted);

    protected:
        Size OnMeasure(Size) override { return {144, 14}; }
        void Paint(Canvas& canvas) override;

    private:
        Notice::Level level_;
        bool muted_ = false;
    };

    Picture* icon_;
    Icon* glyph_;
    Words* words_;
    Bar* bar_;
    Label* percent_;
};

class NoticeCard : public Notices {
public:
    // Nothing is made before the first notice. After a notice has gone there is no timer, no frame and no
    // surface; the window and the software device stay, so that the next one is there at once.
    void Show(const Notice& notice) override;
    bool Visible() const { return window_ && window_->Shown(); }
    // How long a notice stays once it has arrived, in seconds: longer when there is more to read.
    static float Hold(const Notice& notice);

private:
    void Display(const Notice& notice);
    void Leave();

    std::unique_ptr<Window> window_;
    Layer* layer_ = nullptr;
    NoticeView* view_ = nullptr;
    Scene::Timer timer_ = 0;
    HMONITOR monitor_ = nullptr;
};

}  // namespace mixbar::ui
