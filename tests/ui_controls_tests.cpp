#include <objbase.h>

#include <cstdlib>
#include <vector>

#include "check.h"
#include "painted.h"
#include "ui/backdrop.h"
#include "ui/panel_frame.h"
#include "ui/controls.h"
#include "ui/picture.h"
#include "ui_stage.h"

using namespace soundhud::ui;

// ---- sliders

namespace {

// Every slider does the same, whichever way it stands: these say where a place along it is. `along` counts from the end
// where it is at nothing.
struct Lying {
    using Control = LevelSlider;
    static constexpr float kCap = 6;
    static Rect Place(float length) { return {30, 10, length, 40}; }
    static Point At(const Rect& r, float along, float aside = 0) { return {r.x + along, r.Center().y + aside}; }
};
struct Standing {
    using Control = Fader;
    static constexpr float kCap = 7;
    static Rect Place(float length) { return {30, 10, 40, length}; }
    static Point At(const Rect& r, float along, float aside = 0) { return {r.Center().x + aside, r.Bottom() - along}; }
};

template <class How>
void FollowsThePointerExactly() {
    for (const float scale : {1.0f, 1.25f, 1.5f, 1.75f, 2.0f, 2.5f, 3.0f}) {
        Stage s(scale, {600, 600});
        auto& slider = s.Add(How::Place(400)).template SetRoot<typename How::Control>(0.5f);
        s.scene.Layout();
        const Rect r = slider.WindowBounds();
        float reported = -1;
        slider.onChange = [&](float v) { reported = v; };

        // Taken by the cap, two pixels beside its middle: it stays two pixels beside the pointer, all the way.
        const float middle = std::round(slider.Track().CapCenter(0.5f) * scale);
        const float grab = (middle + 2) / scale, off = grab - slider.Track().CapCenter(0.5f);
        s.scene.PointerDown(How::At(r, grab));
        CHECK(Near(slider.Value(), 0.5f, 0.0001f));  // touching it does not move it
        float last = -1;
        int same = 0;
        for (int px = 0; px <= static_cast<int>(400 * scale); ++px) {
            const float at = px / scale;
            s.scene.PointerMove(How::At(r, at, 400));  // how far beside it does not matter
            const bool inside = slider.Value() > 0 && slider.Value() < 1;
            if (inside) CHECK(Near((slider.Track().CapCenter(slider.Value()) + off) * scale, static_cast<float>(px), 0.02f));
            if (inside && slider.Value() <= last) ++same;
            last = slider.Value();
            // The cap is where the track says.
            const Point cap = slider.CapAt(slider.Value()) + r.Origin(), same_ = How::At(r, slider.Track().CapCenter(slider.Value()));
            CHECK(Near(cap.x, same_.x) && Near(cap.y, same_.y));
        }
        CHECK(same == 0);  // every pixel is another value
        s.scene.PointerMove(How::At(r, -100));
        CHECK(slider.Value() == 0 && reported == 0);
        s.scene.PointerMove(How::At(r, 5000));
        CHECK(slider.Value() == 1 && reported == 1);
        s.scene.PointerUp(How::At(r, 5000));
        CHECK(slider.Value() == 1);
    }
}

template <class How>
void ComesToAPressBesideTheCap() {
    Stage s;
    auto& slider = s.Add(How::Place(200 + How::kCap)).template SetRoot<typename How::Control>(0.1f);
    s.scene.Layout();
    const Rect r = slider.WindowBounds();
    const float first = How::kCap / 2;
    std::vector<float> changes, commits;
    slider.onChange = [&](float v) { changes.push_back(v); };
    slider.onCommit = [&](float v) { commits.push_back(v); };
    s.scene.PointerDown(How::At(r, first + 150));
    CHECK(Near(slider.Value(), 0.75f));  // with its middle, at once
    s.scene.PointerMove(How::At(r, first + 160));
    CHECK(Near(slider.Value(), 0.80f));
    CHECK(commits.empty());
    s.scene.PointerUp(How::At(r, first + 160));
    CHECK(changes.size() == 2 && commits.size() == 1 && Near(commits[0], 0.80f));
}

template <class How>
void IsNotMovedFromElsewhere() {
    Stage s;
    auto& slider = s.Add(How::Place(206)).template SetRoot<typename How::Control>(0.5f);
    s.scene.Layout();
    const Rect r = slider.WindowBounds();
    int changes = 0;
    slider.onChange = [&](float) { ++changes; };
    slider.SetValue(0.6f);
    CHECK(slider.Value() == 0.6f && changes == 0);  // a setter does not call back
    s.scene.PointerDown(How::At(r, 103));
    s.scene.PointerMove(How::At(r, 143));
    const float mine = slider.Value();
    slider.SetValue(0.2f);  // what the system reports from a moment ago
    CHECK(slider.Value() == mine);
    s.scene.PointerUp(How::At(r, 143));
    slider.SetValue(0.2f);
    CHECK(slider.Value() == 0.2f);
    slider.SetValue(7);
    CHECK(slider.Value() == 1);
    slider.SetValue(std::nanf(""));
    CHECK(slider.Value() == 1);
    // Broken off by the system: it keeps what it has, says so, and listens again.
    int commits = 0;
    slider.onCommit = [&](float) { ++commits; };
    s.scene.PointerDown(How::At(r, 103));
    s.scene.PointerLost();
    CHECK(commits == 1);
    slider.SetValue(0.2f);
    CHECK(slider.Value() == 0.2f);
}

template <class How>
void TurnsByOnePercent() {
    Stage s;
    auto& slider = s.Add(How::Place(206)).template SetRoot<typename How::Control>(0.5f);
    s.scene.Layout();
    const Rect r = slider.WindowBounds();
    int changes = 0, commits = 0;
    slider.onChange = [&](float) { ++changes; };
    slider.onCommit = [&](float) { ++commits; };
    s.scene.PointerWheel(How::At(r, 20), 1);
    CHECK(Near(slider.Value(), 0.51f) && changes == 1 && commits == 1);
    s.scene.PointerWheel(How::At(r, 20), 1, true);  // that is for what scrolls to the side
    CHECK(Near(slider.Value(), 0.51f) && changes == 1);
    s.scene.PointerDown(slider.CapAt(0.51f) + r.Origin());
    s.scene.PointerWheel(slider.CapAt(0.51f) + r.Origin(), 1);  // not while it is in the hand
    CHECK(Near(slider.Value(), 0.51f));
}

// The level is drawn on the track alone, and of that only what changes; it moves by itself, and stops.
template <class How>
void DrawsOnlyItsStrip() {
    Stage s;
    Layer& layer = s.Add(How::Place(206));
    auto& slider = layer.template SetRoot<typename How::Control>(0.5f);
    s.Drawn();
    slider.SetLevel(0.5f);
    s.time += 0.005;
    s.scene.Frame();
    CHECK(layer.Dirty().Rects().size() == 1);
    const Rect drawn = layer.Dirty().Rects()[0];
    CHECK(std::min(drawn.w, drawn.h) <= 22 && std::max(drawn.w, drawn.h) <= 103);  // up to the cap, and not beyond
    s.Run(1);
    CHECK(s.Still());  // the same peak for a second costs nothing
    s.Drawn();
    slider.SetLevel(0.52f);
    s.Run(0.2);
    CHECK(layer.Dirty().Rects().size() == 1 && std::max(layer.Dirty().Rects()[0].w, layer.Dirty().Rects()[0].h) <= 24);  // a little more is little work
    s.Drawn();
    slider.SetLevel(0);
    CHECK(s.Run(3) > 20);  // it falls slowly, and then stops
    CHECK(s.Still());
    // Muted, it has no level and needs no frames, and can be used as before.
    slider.SetLevel(0.5f);
    slider.SetMuted(true);
    s.Run(0.1);
    slider.SetLevel(0.8f);
    CHECK(s.Still());
    const Rect r = slider.WindowBounds();
    s.Click(How::At(r, 150));
    CHECK(slider.Value() > 0.7f && slider.Muted());
}

// While the sound moves, only the parts that change are painted, and together they are what painting all of it would give.
template <class How>
void MovesWithoutATrace() {
    for (const float scale : {1.0f, 1.25f, 1.5f, 2.0f}) {
        for (const float value : {0.02f, 0.5f, 1.0f}) {
            Stage s(scale, {240, 220});
            auto& slider = s.Add(How::Place(206)).template SetRoot<typename How::Control>(value);
            Painted moved(s.scene);
            for (const float level : {0.9f, 0.3f, 1.0f, 0.02f}) {
                slider.SetLevel(level);
                for (int i = 0; i < 4; ++i) {
                    s.Run(0.03);
                    moved.Again(s.scene);
                    CHECK(moved.Same(Painted(s.scene)));
                }
            }
        }
    }
}

}  // namespace

TEST(UiLevelMovesWithoutATrace) { MovesWithoutATrace<Lying>(); }
TEST(UiFaderLevelMovesWithoutATrace) { MovesWithoutATrace<Standing>(); }
TEST(UiSliderFollowsThePointerExactlyAtEveryScale) { FollowsThePointerExactly<Lying>(); }
TEST(UiFaderFollowsThePointerExactlyAtEveryScale) { FollowsThePointerExactly<Standing>(); }
TEST(UiSliderComesToAPressBesideTheCap) { ComesToAPressBesideTheCap<Lying>(); }
TEST(UiFaderComesToAPressBesideTheCap) { ComesToAPressBesideTheCap<Standing>(); }
TEST(UiSliderInTheHandIsNotMovedFromElsewhere) { IsNotMovedFromElsewhere<Lying>(); }
TEST(UiFaderInTheHandIsNotMovedFromElsewhere) { IsNotMovedFromElsewhere<Standing>(); }
TEST(UiSliderTurnsByOnePercentOnTheWheel) { TurnsByOnePercent<Lying>(); }
TEST(UiFaderTurnsByOnePercentOnTheWheel) { TurnsByOnePercent<Standing>(); }
TEST(UiLevelOnlyDrawsItsStrip) { DrawsOnlyItsStrip<Lying>(); }
TEST(UiFaderLevelOnlyDrawsItsStrip) { DrawsOnlyItsStrip<Standing>(); }

TEST(UiSliderTrackTurnsValuesIntoPlacesAndBack) {
    for (const float length : {60.0f, 123.4f, 1000.0f}) {
        const SliderTrack t{7, length, 6};
        CHECK(Near(t.CapCenter(0), 10) && Near(t.CapCenter(1), 7 + length - 3));
        for (int i = 0; i <= 100; ++i) CHECK(Near(t.ValueAt(t.CapCenter(i / 100.0f)), i / 100.0f, 0.0001f));
        CHECK(t.ValueAt(-50) == 0 && t.ValueAt(5000) == 1);
    }
    // Shorter than its cap: nothing to choose, and nothing to divide by.
    const SliderTrack none{0, 4, 6};
    CHECK(none.ValueAt(2) == 0);
}

TEST(UiFaderFillsTheHeightItIsGiven) {
    Stage s;
    auto& column = s.Add({0, 0, 76, 200}).SetRoot<Column>();
    column.Add<Label>(L"Spotify").SetHeight(30);
    auto& fader = column.Add<Fader>(0.5f);
    fader.SetGrow(1);
    fader.SetAlign(Align::Center);
    column.Add<Label>(L"50%").SetHeight(20);
    s.scene.Layout();
    CHECK(fader.Bounds() == (Rect{18, 30, 40, 150}));
    CHECK(Near(fader.CapAt(1).y, 3.5f) && Near(fader.CapAt(0).y, 146.5f));
}

// All of its width takes hold of it, also beside the bar, which is narrower: where the bar is, it stays where it is; anywhere
// else it comes to the pointer. And from there it follows.
TEST(UiFaderIsTakenOnAllOfItsWidth) {
    constexpr float kHigh = 207, kTravel = 200;
    for (const float x : {0.0f, 3.0f, 9.0f, 20.0f, 31.0f, 37.0f, 39.9f}) {
        for (const float value : {0.0f, 0.02f, 0.5f, 0.98f, 1.0f}) {
            for (float y = 0; y < kHigh; y += 1.5f) {
                Stage s;
                auto& fader = s.Add({10, 20, 40, kHigh}).SetRoot<Fader>(value);
                s.scene.Layout();
                int changes = 0;
                fader.onChange = [&](float) { ++changes; };
                const float off = y - fader.CapAt(value).y, there = std::clamp((kHigh - y - 3.5f) / kTravel, 0.0f, 1.0f);
                s.scene.PointerDown({10 + x, 20 + y});
                CHECK(Near(fader.Value(), std::fabs(off) <= 9 ? value : there, 0.0001f));
                if (std::fabs(off) <= 9) CHECK(changes == 0);
                const float from = fader.Value(), to = from > 0.5f ? -0.25f : 0.25f;
                s.scene.PointerMove({10 + x + 300, 20 + y - to * kTravel});
                CHECK(Near(fader.Value(), from + to + (std::fabs(off) <= 9 ? 0 : (kHigh - y - 3.5f) / kTravel - there), 0.0001f));
                s.scene.PointerUp({10 + x, 20 + y});
            }
        }
    }
    // Beside all of it there is nothing to take.
    Stage s;
    auto& fader = s.Add({10, 20, 40, kHigh}).SetRoot<Fader>(0.5f);
    s.scene.Layout();
    s.Click({51, 40});
    s.Click({9, 40});
    CHECK(fader.Value() == 0.5f);
}

namespace {

// Blue, orange, yellow, black, grey, white, navy, red and pink.
template <class Do>
void InEveryLook(Do&& check) {
    soundhud::ui::InEveryLook({0x0078D4, 0xE8590C, 0xFFB900, 0x000000, 0x7A7574, 0xFFFFFF, 0x001A5E, 0xE81123, 0xE3008C}, check);
}

}  // namespace

// The sound is as wide as the track and reaches from its foot to where it is loud; from there to the bar the accent is dim; and
// above that is the bare track.
TEST(UiFaderShowsTheSoundTheSettingAndTheRest) {
    InEveryLook([] {
        Stage s;
        auto& fader = s.Add({10, 20, 40, 207}).SetRoot<Fader>(0.5f);
        fader.SetLevel(0.25f);  // half of the way to the bar
        s.Run(1);
        for (const Color ground : Bodies()) {
            const Painted p(s.scene, ground);
            const Color accent = theme::Accent().bright, track = p.At({30, 60}), set = p.At({30, 150}), lit = p.At({30, 200});
            for (const float x : {20.0f, 25.0f, 40.0f}) {
                CHECK(Apart(p.At({x, 60}), track) < 0.01f && Apart(p.At({x, 150}), set) < 0.01f && Apart(p.At({x, 200}), accent) < 0.01f);
            }
            CHECK(Apart(p.At({17.5f, 150}), ground) < 0.01f && Apart(p.At({42.5f, 150}), ground) < 0.01f);
            // Over a white page an accent as dark as the page makes the body is told from the track by its hue, or else by the bar.
            const bool white = ground.r > 0.2f;
            CHECK(Contrast(lit, set) >= (white ? 1.6f : 1.8f) && Contrast(set, track) >= (white ? 1.08f : 1.2f) && Contrast(track, ground) >= 1.2f);
            // Where it ends: half way from the foot to the middle of the bar.
            CHECK(Apart(p.At({30, 20 + 207 - 51}), accent) < 0.01f && Apart(p.At({30, 20 + 207 - 53}), set) < 0.01f);
            // The bar, wider than the track, with a dark line round it.
            const float bar = 20 + 103.5f;
            CHECK(Contrast(p.At({30, bar}), Color{0, 0, 0}) > 17 && Contrast(p.At({18, bar}), Color{0, 0, 0}) > 15);
            CHECK(Contrast(p.At({30, bar - 3}), track) > 1.3f && Contrast(p.At({30, bar - 3}), Color{0, 0, 0}) < Contrast(track, Color{0, 0, 0}));
        }
    });
}

TEST(UiFaderThatIsMutedIsGrey) {
    InEveryLook([] {
        Stage s;
        auto& fader = s.Add({10, 20, 40, 207}).SetRoot<Fader>(0.5f);
        fader.SetLevel(0.9f);
        fader.SetMuted(true);
        s.Run(1);
        for (const Color ground : Bodies()) {
            const Painted p(s.scene, ground);
            const Color track = p.At({30, 60}), set = p.At({30, 200}), bar = p.At({30, 20 + 103.5f});
            CHECK(Apart(p.At({30, 130}), set) < 0.01f);                         // no sound in it
            CHECK(Contrast(set, track) >= 1.2f && Contrast(bar, set) >= 1.6f);  // and where it is set can be seen
            CHECK(Colourful(set) <= Colourful(track) + 0.01f && Colourful(bar) < 0.05f);  // no more colour than the look has in its greys
        }
    });
}

// Full, and at nothing: the bar is at the very ends, all of it on the track's length.
TEST(UiFaderShowsItsEnds) {
    for (const float scale : {1.0f, 1.25f, 1.5f, 2.0f, 2.5f}) {
        for (const float value : {0.0f, 1.0f}) {
            Stage s(scale);
            theme::SetAccent(Rgb(0x0078D4));
            auto& fader = s.Add({10, 20, 40, 200}).SetRoot<Fader>(value);
            fader.SetMetered(false);
            s.scene.Layout();
            const Painted p(s.scene);
            const float edge = value ? 20.0f : 220.0f, in = value ? 1.0f : -1.0f;
            CHECK(Contrast(p.At({30, edge + 3.5f * in}), Color{0, 0, 0}) > 17);
            CHECK(Apart(p.At({30, edge - 1.5f * in}), theme::Surface().solid) < 0.01f);
            CHECK(p.Count({10, 20, 40, 200}, theme::Accent().bright) > 100 == (value > 0));
        }
    }
    theme::Refresh();
}

// A switch that is on and one that is off are told apart by more than where the knob is, whatever the accent.
TEST(UiToggleThatIsOnIsBrightWithADarkKnob) {
    InEveryLook([] {
        for (const Color ground : Bodies()) {
            Color body[2], knob[2];
            for (const bool on : {false, true}) {
                Stage s;
                s.Add({10, 20, 40, 22}).SetRoot<Toggle>(on);
                const Painted p(s.scene, ground);
                body[on] = p.At({30, 31});
                knob[on] = p.At({on ? 39.0f : 21.0f, 31});
            }
            const bool white = ground.r > 0.2f;
            CHECK(Contrast(body[1], body[0]) >= (white ? 1.8f : 2.8f));
            CHECK(Contrast(knob[0], body[0]) >= 4 && Contrast(knob[1], body[1]) >= 4.5f);
            CHECK(Contrast(body[1], ground) >= (white ? 2.8f : 4.5f));
        }
    });
}

// Between a trace of white and a solid dark grey there is no bright moment.
TEST(UiWhatIsPointedAtDoesNotFlash) {
    struct Faint : Tile {
        using Tile::Surface;
    };
    theme::SetLook(theme::Look::Layers);
    Stage s;
    auto& tile = s.Add({0, 0, 100, 60}).SetRoot<Faint>();
    const Color rest = White(0.045f), hover = theme::Surface().controlHover, body = theme::Surface().solid;
    const float least = OnGround(body, rest).r, most = OnGround(body, hover).r;
    s.scene.PointerMove({50, 30});
    s.scene.PointerMove({300, 200});
    for (int i = 0; i < 20; ++i) {
        const float now = OnGround(body, tile.Surface(rest, hover, rest)).r;
        CHECK(now >= least - 0.001f && now <= most + 0.001f);
        s.time += 0.007;
    }
}

// The one in use has a trace of the accent and an edge of it, and what is written on it is read; the others have an edge too.
TEST(UiTileInUseIsNoBlockOfColour) {
    InEveryLook([] {
        struct Inked : Tile {
            using Tile::InkIcon;
        };
        for (const Color ground : Bodies()) {
            Color icon;
            const auto shown = [&](Tile::Mark mark, bool faint) {
                Stage s;
                auto& tile = s.Add({10, 20, 100, 60}).SetRoot<Inked>();
                tile.SetMark(mark);
                tile.SetFaint(faint);
                icon = tile.InkIcon().Now();
                const Painted p(s.scene, ground);
                return std::pair{p.At({60, 50}), p.At({60, 20})};
            };
            const theme::Surfaces& l = theme::Surface();
            const auto [plain, plainEdge] = shown(Tile::Mark::None, false);
            const auto [chosen, chosenEdge] = shown(Tile::Mark::Chosen, false);
            CHECK(Apart(chosen, OnGround(ground, l.chosen)) < 0.01f && Apart(plain, OnGround(ground, l.control)) < 0.01f);
            CHECK(Contrast(OnGround(chosen, theme::kText), chosen) >= 4.5f && Contrast(icon, chosen) >= 2.95f);
            CHECK(Contrast(chosenEdge, chosen) >= 1.6f && Contrast(chosenEdge, plainEdge) >= 1.25f && Contrast(plainEdge, plain) >= 1.05f);
            CHECK(shown(Tile::Mark::Chosen, true).first == chosen);  // left out of something, it is in use all the same
            CHECK(Apart(shown(Tile::Mark::None, true).first, plain) > 0.02f);
        }
    });
}

// A sign in the accent is read on whatever is behind the panel, also at rest, when it is a little dimmer.
TEST(UiSignsInTheAccentAreReadOverAWhitePage) {
    InEveryLook([] {
        for (const Color ground : Bodies()) {
            for (const int kind : {0, 1, 2}) {
                Stage s;
                auto& button = s.Add({10, 20, 32, 30}).SetRoot<IconButton>();
                button.SetIconText(L"\x2588");  // a solid block, so that its colour is seen without the edges of a letter
                if (kind == 0) button.SetChosen(true);
                if (kind == 1) button.SetInk(theme::Accent().bright);
                if (kind == 2) button.SetTint(theme::kOff);
                const Painted p(s.scene, ground);
                CHECK(p.MostContrast({18, 27, 16, 16}, p.At({14, 26})) >= 2.9f);
            }
        }
    });
    // Where nothing shines through they are what they are.
    theme::SetLook(theme::Look::Layers);
    CHECK(Readable(theme::kOff, White(0), 4.5f) == theme::kOff);
}

TEST(UiStepByPercentLandsOnWholePercents) {
    float rest = 0;
    CHECK(Near(StepByPercent(0.41f, 1, &rest), 0.42f));
    CHECK(Near(StepByPercent(0.416f, 1, &rest), 0.43f));
    CHECK(Near(StepByPercent(0.416f, -1, &rest), 0.41f));
    CHECK(Near(StepByPercent(0.5f, -3, &rest), 0.47f));
    CHECK(StepByPercent(0.99f, 5, &rest) == 1 && StepByPercent(0.01f, -5, &rest) == 0);
    // A touchpad's parts of a notch add up, however they are rounded.
    float v = 0.5f;
    for (int i = 0; i < 100; ++i) v = StepByPercent(v, 0.1f, &rest);
    CHECK(Near(v, 0.60f));
    // Turning round starts anew.
    rest = 0;
    v = StepByPercent(0.5f, 0.9f, &rest);
    v = StepByPercent(v, -0.9f, &rest);
    CHECK(v == 0.5f);
    v = StepByPercent(v, -0.2f, &rest);
    CHECK(Near(v, 0.49f));
}

TEST(UiMeterSpreadsWhatPeopleListenTo) {
    CHECK(MeterLength(0) == 0 && MeterLength(1) == 1 && Near(MeterLength(0.25f), 0.5f) && MeterLength(3) == 1);
}

// ---- the others

TEST(UiToggleTellsWhatTheUserDidOnly) {
    Stage s;
    auto& t = s.Add({0, 0, 40, 22}).SetRoot<Toggle>();
    std::vector<bool> told;
    t.onChange = [&](bool on) { told.push_back(on); };
    t.SetOn(true);
    CHECK(t.On() && told.empty());
    s.Click({10, 10});
    s.Click({10, 10});
    CHECK((told == std::vector<bool>{false, true}));
}

// A panel is built first and then told what there is. When it is seen for the first time, all of that is in its place; what
// changes afterwards, by hand or from outside, moves there.
TEST(UiWhatIsSetBeforeItIsSeenDoesNotMoveThere) {
    const std::vector<Choice> looks{{L"Layers"}, {L"Glass"}, {L"Tinted"}};
    const auto check = [](auto& view, Stage& s, Stage& meant, auto&& set, auto&& setAgain) {
        set(view);
        CHECK(s.Still());
        CHECK(Painted(s.scene).Same(Painted(meant.scene)));
        setAgain(view);
        CHECK(s.scene.WantsFrame());
        const Painted before(s.scene);
        const int frames = s.Run(1);
        CHECK(frames > 10 && frames < 20 && s.Still());
        CHECK(Painted(s.scene).Differences(before) > 20);
    };
    {
        Stage s, meant;
        meant.Add({10, 10, 240, 32}).SetRoot<Segmented>(looks, 2);
        check(s.Add({10, 10, 240, 32}).SetRoot<Segmented>(looks), s, meant, [](Segmented& c) { c.SetSelected(2); }, [](Segmented& c) { c.SetSelected(0); });
        s.Click({130, 26});
        CHECK(s.scene.WantsFrame());
    }
    {
        Stage s, meant;
        meant.Add({10, 10, 40, 22}).SetRoot<Toggle>(true);
        check(s.Add({10, 10, 40, 22}).SetRoot<Toggle>(), s, meant, [](Toggle& t) { t.SetOn(true); }, [](Toggle& t) { t.SetOn(false); });
        s.Click({30, 20});
        CHECK(s.scene.WantsFrame());
    }
    // Sliders and faders are where they are told to be at once, seen or not.
    for (const bool upright : {false, true}) {
        Stage s;
        Layer& layer = s.Add({10, 10, 60, 200});
        if (upright) layer.SetRoot<Fader>().SetValue(0.7f);
        else layer.SetRoot<Slider>().SetValue(0.7f);
        CHECK(s.Still());
        const Painted p(s.scene);
        Stage meant;
        Layer& other = meant.Add({10, 10, 60, 200});
        if (upright) other.SetRoot<Fader>(0.7f);
        else other.SetRoot<Slider>(0.7f);
        CHECK(p.Same(Painted(meant.scene)));
    }
}

TEST(UiSegmentedChoosesOnThePress) {
    Stage s;
    auto& c = s.Add({0, 0, 304, 32}).SetRoot<Segmented>(std::vector<Choice>{{L"波形"}, {L"频谱"}, {L"电平"}}, 0);
    std::vector<int> told;
    c.onSelect = [&](int i) { told.push_back(i); };
    s.scene.PointerDown({250, 16});
    CHECK(c.Selected() == 2);
    s.scene.PointerUp({250, 16});
    s.Click({150, 16});
    s.Click({150, 16});  // it is that one already
    s.Click({0, 0});     // the rim belongs to the first
    CHECK((told == std::vector<int>{2, 1, 0}));
    c.SetSelected(1);
    CHECK(told.size() == 3);
}

// As wide as each other while the longest fits so, and otherwise each as its words need it. Nothing between them is nobody's.
TEST(UiSegmentedGivesLongWordsMoreRoom) {
    const auto widths = [](float width) {
        Stage s;
        auto& c = s.Add({0, 0, width, 32}).SetRoot<Segmented>(std::vector<Choice>{{L"Style"}, {L"Color"}, {L"Background"}, {L"Behavior"}}, -1);
        std::vector<int> all(4);
        for (float x = 0.5f; x < width; ++x) {
            s.scene.PointerDown({x, 16});
            s.scene.PointerUp({x, 16});
            ++all.at(static_cast<size_t>(c.Selected()));
        }
        return all;
    };
    const std::vector<int> wide = widths(400), narrow = widths(288);
    for (const int w : wide) CHECK(std::abs(w - 100) <= 2);
    const auto words = [](const wchar_t* text) { return TextBlock(text, TextStyle::Body).Measure(kUnbounded).w; };
    CHECK(narrow[2] > narrow[3] && narrow[3] > narrow[0]);
    CHECK(narrow[0] >= words(L"Style") + 12 && narrow[1] >= words(L"Color") + 12 && narrow[2] >= words(L"Background") + 12 && narrow[3] >= words(L"Behavior") + 12);
}

namespace {

std::vector<Choice> Many(int n) {
    std::vector<Choice> c;
    for (int i = 0; i < n; ++i) c.push_back({L"输出设备 " + std::to_wstring(i + 1), 0xE7F5});
    return c;
}

}  // namespace

TEST(UiDropDownByTwoClicks) {
    Stage s;
    auto& d = s.Add({20, 20, 200, 32}).SetRoot<DropDown>(Many(4), 1);
    std::vector<int> told;
    d.onSelect = [&](int i) { told.push_back(i); };
    s.Click({100, 36});
    CHECK(d.IsOpen() && s.scene.Popup());
    const Rect list = s.scene.Popup()->Bounds();
    CHECK(list.y >= 52 && list.w >= 200 && list.Bottom() <= 300);
    s.Click({list.Center().x, list.Bottom() - 20});  // the last
    CHECK(!d.IsOpen() && d.Selected() == 3 && told == std::vector<int>{3});
    s.Run(1);
    CHECK(s.scene.Layers().size() == 1 && s.Still());

    // A second press on it closes the list again.
    s.Click({100, 36});
    s.Click({100, 36});
    CHECK(!d.IsOpen() && told.size() == 1);
}

TEST(UiDropDownInOneMovement) {
    Stage s;
    auto& d = s.Add({20, 20, 200, 32}).SetRoot<DropDown>(Many(4), 1);
    int told = -1;
    d.onSelect = [&](int i) { told = i; };
    s.scene.PointerDown({100, 36});
    const Rect list = s.scene.Popup()->Bounds();
    s.scene.PointerMove({list.Center().x, list.y + 20});
    s.scene.PointerUp({list.Center().x, list.y + 20});  // the first
    CHECK(told == 0 && !d.IsOpen());
}

TEST(UiDropDownWithMoreThanThereIsRoomFor) {
    Stage s;
    auto& d = s.Add({20, 20, 200, 32}).SetRoot<DropDown>(Many(60), 40);
    s.Click({100, 36});
    const Rect list = s.scene.Popup()->Bounds();
    CHECK(list.Bottom() <= 300);
    // It opens where the chosen one is.
    s.Click({list.Center().x, list.Bottom() - 20});
    CHECK(d.Selected() == 40);
}

TEST(UiDropDownMayGoWithItsListOpen) {
    for (int how = 0; how < 4; ++how) {
        Stage s;
        Layer& layer = s.Add({20, 20, 200, 60});
        auto& column = layer.SetRoot<Column>();
        auto& d = column.Add<DropDown>(Many(4), 1);
        if (how == 0) d.onSelect = [&](int) { column.Remove(d); };
        if (how == 1) d.onSelect = [&](int) { s.scene.RemoveLayer(layer); };
        s.Click({100, 36});
        const Rect list = s.scene.Popup()->Bounds();
        if (how == 2) column.Remove(d);
        if (how == 3) d.SetEnabled(false);
        if (how >= 2) CHECK(!s.scene.Popup());
        s.Click({list.Center().x, list.y + 20});
        s.Run(1);
        CHECK(!s.scene.Popup() && s.Still());
        CHECK(s.scene.Layers().size() == (how == 1 ? 0u : 1u));
    }
}

TEST(UiSliderTakesTheWheelOfWhatIsRoundIt) {
    Stage s;
    auto& slider = s.Add({0, 0, 206, 30}).SetRoot<Slider>(0.5f);
    std::vector<float> changes, commits;
    slider.onChange = [&](float v) { changes.push_back(v); };
    slider.onCommit = [&](float v) { commits.push_back(v); };
    slider.Turn(1);
    slider.Turn(0.5f);
    slider.Turn(0.5f);
    CHECK(Near(slider.Value(), 0.52f) && changes.size() == 2 && commits == changes);
    slider.SetValue(1);
    slider.Turn(1);
    CHECK(changes.size() == 2);  // nowhere to go
}

// ---- text of other programs

TEST(UiLabelStopsAfterSoManyLines) {
    Label one(L"短", TextStyle::Title);
    one.SetWrap(true, 2);
    const float line = LineHeight(TextStyle::Title);
    CHECK(Near(one.Measure({200, kUnbounded}).h, line));
    std::wstring words;
    for (int i = 0; i < 40; ++i) words += L"很长的曲名 and more ";
    Label many(words, TextStyle::Title);
    many.SetWrap(true, 2);
    CHECK(Near(many.Measure({200, kUnbounded}).h, 2 * line) && many.Measure({200, kUnbounded}).w <= 200);
    // Line breaks in a title do not take lines.
    Label broken(L"a\r\nb\nc", TextStyle::Title);
    broken.SetWrap(true, 2);
    CHECK(Near(broken.Measure({200, kUnbounded}).h, line));
}

TEST(UiLabelHasAllOfItsTextForATipWhenItIsCutShort) {
    const std::wstring words = L"a name that is far too long for the room there is";
    Stage s;
    auto& label = s.Add({10, 10, 100, LineHeight(TextStyle::Body)}).SetRoot<Label>(words);
    const auto point = [&](bool at) {
        s.scene.PointerMove(at ? Point{20, 20} : Point{300, 200});
        s.scene.Layout();
    };
    point(true);
    CHECK(label.Trimmed() && label.Tip().empty());  // it has not been asked to
    label.SetTipWhenTrimmed(true);
    point(false);
    point(true);
    CHECK(label.Tip() == words);
    label.SetText(L"short");  // under the pointer
    CHECK(label.Tip().empty());
    point(false);
    point(true);
    CHECK(!label.Trimmed() && label.Tip().empty());

    // In more lines than one, whatever fits is not cut short.
    label.SetText(words);
    label.SetWrap(true, 2);
    label.GetLayer()->SetBounds({10, 10, 400, 2 * LineHeight(TextStyle::Body)});
    s.scene.Layout();
    CHECK(!label.Trimmed());
    label.GetLayer()->SetBounds({10, 10, 60, 2 * LineHeight(TextStyle::Body)});
    s.scene.Layout();
    CHECK(label.Trimmed());
}

// ---- pictures that have to be decoded

namespace {

// A bitmap file: red on the left, green in the middle, blue on the right.
std::vector<uint8_t> Bmp(int w, int h) {
    std::vector<uint8_t> f(54 + w * h * 4);
    const auto put = [&](size_t at, uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) f[at + i] = static_cast<uint8_t>(v >> (8 * i));
    };
    f[0] = 'B', f[1] = 'M';
    put(2, static_cast<uint32_t>(f.size()), 4), put(10, 54, 4), put(14, 40, 4);
    put(18, w, 4), put(22, h, 4), put(26, 1, 2), put(28, 32, 2), put(34, w * h * 4, 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) put(54 + (y * w + x) * 4, x < w / 3 ? 0xFF0000 : x < 2 * w / 3 ? 0x00FF00 : 0x0000FF, 4);
    return f;
}

}  // namespace

TEST(UiArtworkIsTheMiddleOfThePicture) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const auto wide = Artwork::Decode(Bmp(300, 100), 50);
    CHECK(wide && wide->width == 50 && wide->height == 50);
    if (wide) CHECK(wide->data[25 * 50 + 2] == 0xFF00FF00 && wide->data[25 * 50 + 47] == 0xFF00FF00);
    // Never made larger here, and a strip of one pixel is a picture too.
    const auto tiny = Artwork::Decode(Bmp(30, 12), 200);
    CHECK(tiny && tiny->width == 12);
    CHECK(Artwork::Decode(Bmp(900, 1), 64));
    // Not a picture, half a picture, nothing.
    CHECK(!Artwork::Decode({1, 2, 3, 4}, 64) && !Artwork::Decode({}, 64) && !Artwork::Decode(Bmp(30, 30), 0));
    if (SUCCEEDED(com)) CoUninitialize();
}

TEST(UiDropDownWaitsForItsChoicesWhereItHasToAskForThem) {
    Stage s;
    auto& d = s.Add({20, 20, 200, 32}).SetRoot<DropDown>(std::vector<Choice>{{L"now"}}, 0);
    int asked = 0;
    bool known = false;
    d.onOpening = [&] { return ++asked, known; };
    s.Click({100, 36});
    CHECK(asked == 1 && !d.IsOpen() && !s.scene.Popup());
    d.SetChoices(Many(4));
    d.Open();
    CHECK(d.IsOpen() && s.scene.Popup());
    s.Click({100, 36});
    CHECK(!d.IsOpen());
    known = true;
    s.Click({100, 36});
    CHECK(asked == 2 && d.IsOpen());
}

TEST(UiMenuButtonOffersWhatThereIsAtThatMoment) {
    Stage s;
    auto& b = s.Add({20, 20, 68, 28}).SetRoot<MenuButton>(wchar_t(0xE7F5));
    int count = 0;
    std::vector<int> told;
    b.menu = [&] { return MenuButton::Menu{Many(count), 1, [&](int i) { told.push_back(i); }}; };
    s.Click({50, 30});
    CHECK(!b.IsOpen() && !s.scene.Popup());  // nothing to choose from
    count = 3;
    s.Click({50, 30});
    CHECK(b.IsOpen() && s.scene.Popup());
    Rect list = s.scene.Popup()->Bounds();
    CHECK(list.y >= 48 && list.w > 68);
    // The one that is taken can be taken again: it may stand for several that differ.
    s.Click({list.Center().x, list.Center().y});
    CHECK(!b.IsOpen() && told == std::vector<int>{1});
    // In one movement, and closed by a press beside it.
    s.scene.PointerDown({50, 30});
    list = s.scene.Popup()->Bounds();
    s.scene.PointerMove({list.Center().x, list.Bottom() - 20});
    s.scene.PointerUp({list.Center().x, list.Bottom() - 20});
    CHECK(told == (std::vector<int>{1, 2}));
    s.Click({50, 30});
    s.Click({300, 290});
    s.Run(1);
    CHECK(!b.IsOpen() && told.size() == 2 && s.Still());
}

TEST(UiMenuButtonMayGoWithItsListOpen) {
    for (int how = 0; how < 3; ++how) {
        Stage s;
        auto& column = s.Add({20, 20, 68, 60}).SetRoot<Column>();
        auto& b = column.Add<MenuButton>(wchar_t(0xE7F5));
        b.menu = [&] { return MenuButton::Menu{Many(3), 0, [&](int) { column.Remove(b); }}; };
        s.Click(b.WindowBounds().Center());
        const Rect list = s.scene.Popup()->Bounds();
        if (how == 1) column.Remove(b);
        if (how == 2) b.SetEnabled(false);
        CHECK((s.scene.Popup() != nullptr) == (how == 0));
        s.Click({list.Center().x, list.y + 20});
        s.Run(1);
        CHECK(!s.scene.Popup() && s.Still());
    }
}

TEST(UiMenuHasRoomForANote) {
    Stage s;
    auto& b = s.Add({20, 20, 68, 28}).SetRoot<MenuButton>(wchar_t(0xE7F5));
    std::vector<Choice> choices{{L"耳机"}};
    b.menu = [&] { return MenuButton::Menu{choices, 0, {}}; };
    s.Click({50, 30});
    const float without = s.scene.Popup()->Bounds().w;
    s.Click({300, 290});
    choices[0].note = L"已断开";
    s.Click({50, 30});
    CHECK(s.scene.Popup()->Bounds().w > without + 30);
}

// What text leaves when it is new to a computer is let pass where that is said. The smallest thing that has kept a colour is not.
TEST(UiPaintedIsTheSameButForAStrayPixel) {
    struct Patch : View {
        explicit Patch(Color c) : colour(c) {}
        void Paint(Canvas& canvas) override { canvas.Fill(LocalBounds(), 0, colour); }
        Color colour;
    };
    const auto with = [](float side) {
        Stage s;
        s.Add({0, 0, 60, 40}).SetRoot<Patch>(Rgb(0x1D1F25));
        if (side > 0) s.Add({20, 10, side, side}).SetRoot<Patch>(Rgb(0x9D9A97));
        return Painted(s.scene);
    };
    const Painted meant = with(0), stray = with(1), sign = with(3);
    CHECK(meant.Same(with(0)));
    CHECK(stray.Differences(meant) == 1 && stray.Same(meant, kStrayInText) && !stray.Same(meant));
    CHECK(sign.Differences(meant) == 9 && !sign.Same(meant, kStrayInText));
}

// A colour that is worked out from the accent or the look is worked out while painting. A colour that was given as it is stays.
TEST(UiColoursThatComeFromTheLookGoWithIt) {
    GoesWithTheLook([](const auto& scene) {
        Stage s;
        auto& row = s.Add({10, 10, 220, 60}).SetRoot<Card>().Add<Row>(8.0f);
        row.Add<Label>(L"Kitchen", TextStyle::Strong).SetColor(BrightAccent);
        row.Add<Icon>(wchar_t(0xE7F6), 24.0f, InkOnChosen);
        row.Add<IconButton>(wchar_t(0xE7F6)).SetTint(BrightAccent);
        row.Add<IconButton>(wchar_t(0xE7F6)).SetInk(BrightAccent);
        row.Add<IconButton>(wchar_t(0xE7F6)).SetChosen(true);
        s.Run(0.3);
        scene(s.scene);
    });
    // The same one again is no change, and draws nothing.
    Stage s;
    Layer& layer = s.Add({10, 10, 60, 30});
    auto& label = layer.SetRoot<Label>(L"Kitchen");
    label.SetColor(BrightAccent);
    s.Drawn();
    label.SetColor(BrightAccent);
    CHECK(layer.Dirty().Empty());
    label.SetColor(InkOnChosen);
    CHECK(!layer.Dirty().Empty());
}

// On a ground of its own a panel has no accent (theme::PaintWith): not in what is on it either, whenever that was given its
// colour. And it has it again when the ground is gone.
TEST(UiColoursThatComeFromTheLookAreThoseOfTheGroundTheyLieOn) {
    InEveryLook([] {
        Stage s;
        auto& frame = s.Add({10, 10, 220, 160}).SetRoot<PanelFrame>(L"Media");
        auto content = std::make_unique<Row>(8.0f);
        auto& icon = content->Add<Icon>(wchar_t(0xE7F6), 48.0f, BrightAccent);
        auto& button = content->Add<IconButton>(wchar_t(0xE7F6), 32.0f);
        button.SetSize(48, 48);
        button.SetTint(BrightAccent);
        frame.SetContent(std::move(content));
        s.Run(0.3);
        const auto of = [&](const View& view, Color ink) { return Painted(s.scene).Count(view.WindowBounds(), ink); };
        const Color accent = theme::Accent().bright;
        const auto accented = [&] { return of(icon, accent) > 60 && of(button, Readable(accent, accent.Alpha(0.15f))) > 20; };
        CHECK(accented());
        frame.SetGround(GradientOf(Rgb(0x1F4FBF)));
        s.Run(1);
        CHECK(of(icon, White(1)) > 60 && of(button, White(1)) > 20);
        if (Colourful(accent) > 0.3f) CHECK(of(icon, accent) == 0 && of(button, accent) == 0);
        frame.SetGround({});
        s.Run(1);
        CHECK(accented());
    });
}
