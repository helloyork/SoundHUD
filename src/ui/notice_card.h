// The notice card on screen: what Services::notices is.
//
// It sits at the bottom centre of the work area, above the taskbar, rises in, stays for a moment and
// fades. A new notice while it is there changes what it says and starts the moment again, without another
// entrance; of several in quick succession, the last stays. The mouse goes through it. DWM runs its
// movements; the process draws it once.
//
// What stays while something goes on (Notices::Stay) is in a window of its own at the same place, lower and as wide as it
// has to be, with a line for each thing that goes on; notices come above it. It is drawn once a second, and looks then
// whether it is still where it can be seen.
#pragma once

#include <array>

#include "ui/controls.h"
#include "ui/layout.h"
#include "ui/notice.h"
#include "ui/picture.h"
#include "ui/window.h"

namespace soundhud::ui {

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

// `text`, with the names that are in it, in this order, cut short as far as it takes to fit.
std::wstring FitNames(const std::wstring& text, const std::vector<std::wstring>& names, const std::function<bool(const std::wstring&)>& fits);

// "0:45", "12:05", "1:02:33". Whole seconds that have passed.
std::wstring RunningTime(double seconds);

// What stays: a red dot, what goes on, for how long, and what is the matter with it. A line for each.
class OngoingView : public Card {
public:
    using All = std::array<std::optional<Ongoing>, kGoings>;

    OngoingView();
    void Set(const All& ongoing);
    void Set(const Ongoing& ongoing) { Set(All{ongoing}); }
    static float Height(const All& ongoing);

private:
    class Dot : public View {
    public:
        void SetLit(bool lit);

    protected:
        Size OnMeasure(Size) override { return {10, 10}; }
        void Paint(Canvas& canvas) override;

    private:
        bool lit_ = true;
    };

    class Line : public Row {
    public:
        Line();
        void Set(const Ongoing& ongoing);

    private:
        Dot* dot_;
        Label* title_;
        Label* time_;
        Label* trouble_;
    };

    std::array<Line*, kGoings> lines_;
};

class NoticeCard : public Notices {
public:
    // Nothing is made before the first notice. After a notice has gone there is no timer, no frame and no
    // surface; the window and the software device stay, so that the next one is there at once.
    void Show(const Notice& notice) override;
    void Stay(const std::optional<Ongoing>& ongoing, Going line = Going::Microphone) override;
    bool Visible() const { return window_ && window_->Shown(); }
    // How long a notice stays once it has arrived, in seconds: longer when there is more to read.
    static float Hold(const Notice& notice);

private:
    void Display(const Notice& notice);
    void Leave();
    bool Place(HMONITOR monitor);
    // What stays, on the monitor it was asked for on.
    const Ongoing* Staying() const;
    void PlaceLow();
    void Tick();

    std::unique_ptr<Window> window_;
    Layer* layer_ = nullptr;
    NoticeView* view_ = nullptr;
    Scene::Timer timer_ = 0;
    HMONITOR monitor_ = nullptr;

    // What stays.
    OngoingView::All ongoing_;
    std::unique_ptr<Window> low_;
    Layer* lowLayer_ = nullptr;
    OngoingView* lowView_ = nullptr;
    Scene::Timer lowTimer_ = 0;
    HMONITOR lowMonitor_ = nullptr;
};

}  // namespace soundhud::ui
