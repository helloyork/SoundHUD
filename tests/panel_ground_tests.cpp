// A panel whose ground is made of the colours of a cover: everything on it can be seen, whatever the cover is, in every look and
// over any page; and it goes over from one to the next, and no further.
#include <cmath>
#include <cstdio>
#include <memory>
#include <optional>
#include <vector>

#include "check.h"
#include "colours.h"
#include "ui/offscreen.h"
#include "ui/panel_frame.h"
#include "ui_stage.h"

using namespace soundhud;
using namespace soundhud::ui;

namespace {

// The tones of covers of all kinds.
std::vector<Tones> EveryGround() {
    std::vector<Tones> grounds{TonesOfSunset()};
    const std::vector<Color> all = EveryColour();
    for (size_t i = 0; i < all.size(); ++i) {
        grounds.push_back(*TonesOf(Striped({{all[i], 14}, {all[(i * 5 + 1) % all.size()], 9}, {all[(i * 11 + 7) % all.size()], 5}})));
        grounds.push_back(*TonesOf(Striped({{all[i], 24}})));
        // And half way to the next.
        grounds.push_back(Mix(grounds[grounds.size() - 2], grounds[grounds.size() - 1], 0.5f));
    }
    return grounds;
}

// The least there is anywhere on a ground: of an ink on it, with something between the two or without.
struct Seen {
    std::vector<Color> places;
    Seen(const Tones& tones, float alpha, Color page) {
        const Pixels all = Painted(tones, 48, 24);
        for (size_t i = 0; i < all.data.size(); i += 5) places.push_back(On(Rgb(all.data[i] & 0xFFFFFF, alpha), page));
    }
    float Least(Color ink, Color between = White(0)) const {
        float least = 99;
        for (const Color& place : places) least = std::min(least, ContrastOn(ink, On(between, place)));
        return least;
    }
};

struct FrameStage : Stage {
    Layer& layer = scene.AddLayer();
    PanelFrame& frame = layer.SetRoot<PanelFrame>(L"面板");
    FrameStage() {
        layer.SetBounds({100, 80, 200, 180});
        frame.SetContent(std::make_unique<Probe>());
        Drawn();
    }
};

// The panel as it is over a page of one colour, without anything round it. Nothing where nothing can be drawn.
std::optional<Pixels> Paint(FrameStage& s, Color page) {
    const Rect& at = s.layer.Bounds();
    Offscreen out({at.w, at.h}, 1);
    if (!out.Ok()) return {};
    out.Backdrop(page);
    out.Draw(s.scene, {-at.x, -at.y});
    return out.Read();
}
Color At(const Pixels& all, int x, int y) { return Rgb(all.data[static_cast<size_t>(y) * all.width + x] & 0xFFFFFF); }
bool Near(const Color& a, const Color& b, float by = 2.1f / 255) { return std::fabs(a.r - b.r) <= by && std::fabs(a.g - b.g) <= by && std::fabs(a.b - b.b) <= by; }

const Tones kRed = *TonesOf(Striped({{Rgb(0xC81E2D), 20}})), kBlue = *TonesOf(Striped({{Rgb(0x1F4FBF), 20}}));

}  // namespace

TEST(EverythingOnTheColoursOfACoverCanBeSeen) {
    const float glass = theme::MakeSurfaces(theme::Look::Glass, Rgb(0xD9775F)).body.a;
    CHECK(glass < 1);
    struct Under {
        float alpha;
        Color page;
    };
    // The look lets nothing through; or a white page under the veil of the overlay, or a black one.
    for (const Under& under : {Under{1, Black(1)}, Under{glass, Rgb(0xB2B2B2)}, Under{glass, Black(1)}}) {
        const bool through = under.alpha < 1;
        float words = 99, second = 99, buttons = 99, quiet = 99, chip = 99, hovered = 99, play = 99, played = 99, rest = 99;
        for (const Tones& own : EveryGround()) {
            const Tones tones = through ? SeenThrough(own) : own;
            const Seen on(tones, under.alpha, under.page);
            const theme::Paints paints = PaintsOn(tones);
            const theme::Surfaces& s = paints.surfaces;
            words = std::min(words, on.Least(theme::kText));
            second = std::min(second, on.Least(kSecondOnTones));  // the artist and the times
            buttons = std::min(buttons, on.Least(White(0.78f)));
            hovered = std::min({hovered, on.Least(White(1), s.hover), on.Least(White(1), s.controlHover)});
            quiet = std::min(quiet, on.Least(White(0.6f)));
            chip = std::min(chip, on.Least(White(0.78f), s.control));
            play = std::min(play, on.Least(s.solid, White(0.78f)));  // pressed, when it is darkest
            played = std::min(played, on.Least(paints.accent.bright, s.track));
            rest = std::min(rest, on.Least(s.track));
        }
        const bool good = words >= (through ? 6 : 7) && second >= 4.5f && buttons >= 4.5f && chip >= 4.5f && hovered >= 4.5f &&
                          quiet >= 3 && play >= 7 && played >= 4.5f && rest >= 1.3f;
        CHECK(good);
        if (good) continue;
        std::printf("    %s: words %.1f, second %.1f, buttons %.1f, under the pointer %.1f, quiet %.1f, chip %.1f, play %.1f, played %.1f, track %.2f\n",
                    !through ? "nothing seen through" : under.page.r > 0 ? "over white" : "over black", words, second, buttons, hovered, quiet, chip, play, played, rest);
    }
}

TEST(OnlyWhatIsTooLightIsDarkerWhereSomethingShinesThrough) {
    CHECK(SeenThrough(Tones{}) == Tones{});
    const Tones dark = *TonesOf(Striped({{Rgb(0x000000), 20}})), light = *TonesOf(Striped({{Rgb(0xFFD500), 20}, {Rgb(0xFF2E93), 20}}));
    CHECK(SeenThrough(dark) == dark);
    const Tones through = SeenThrough(light);
    for (int i = 0; i < Tones::kStops; ++i) {
        const LCh own = ToLCh(light.stops[i]), is = ToLCh(through.stops[i]);
        CHECK(is.l < own.l && std::fabs(is.h - own.h) < 0.5f && std::fabs(is.c / is.l - own.c / own.l) < 0.001f);
    }
}

TEST(WhatLiesOnAGroundTakesItsColoursFromIt) {
    theme::SetAccent(Rgb(0xD9775F));
    const theme::Surfaces look = theme::Surface();
    const theme::AccentColors accent = theme::Accent();
    const theme::Paints paints = PaintsOn(kRed);
    theme::PaintWith(&paints);
    CHECK(theme::Surface().control == White(0.10f) && theme::Accent().bright == White(1));
    theme::PaintWith(nullptr);
    CHECK(theme::Surface().control == look.control && theme::Accent().bright == accent.bright);
    CHECK(paints.surfaces.raised == look.raised);  // a list that opens is not on it
}

TEST(APanelGoesOverIntoAnotherGroundAndRests) {
    FrameStage s;
    CHECK(!s.frame.GroundTones() && s.Still());
    s.frame.SetGround({});
    CHECK(s.Still() && s.layer.Dirty().Empty());

    // One that nobody has seen yet is so from the beginning.
    s.frame.SetGround(kRed);
    CHECK(s.Still());
    CHECK(s.frame.GroundTones() == kRed && !s.layer.Dirty().Empty());
    s.Run(0.5);
    CHECK(s.Still());
    s.Drawn();
    s.frame.SetGround(kRed);  // told once more
    CHECK(s.Still() && s.layer.Dirty().Empty());
    s.frame.SetGround(kBlue);
    CHECK(s.frame.GroundTones() == kBlue);
    s.Run(1);
    CHECK(s.Still());
    s.frame.SetGround({});
    CHECK(!s.frame.GroundTones());
    s.Run(1);
    CHECK(s.Still());
}

TEST(TheGroundOfAPanelIsPaintedInItsColours) {
    theme::SetAccent(Rgb(0xD9775F));
    const Color page = Rgb(0xB2B2B2);  // white under the veil of the overlay
    for (const theme::Look look : theme::kLooks) {
        theme::SetLook(look);
        FrameStage s;
        const auto usual = Paint(s, page);
        if (!usual) break;
        // At two places with nothing on them: at the left of the title, and in the content. As much shines through as through
        // the body of any other panel.
        const auto is = [&](const Pixels& all, const Tones& tones) {
            const float alpha = s.frame.Filled().a;
            const Pixels ground = Painted(alpha < 1 ? SeenThrough(tones) : tones, all.width, all.height);
            const auto at = [&](int x, int y) { return Near(At(all, x, y), On(At(ground, x, y).Alpha(alpha), page)); };
            return at(8, 20) && at(190, 170);
        };
        // Seen as the others are, it goes over in the time that a movement takes.
        s.frame.SetGround(kRed);
        CHECK(s.scene.WantsFrame());
        s.time += theme::kMove / 3;
        const auto way = Paint(s, page);
        CHECK(way && !is(*way, kRed) && !Near(At(*way, 8, 20), At(*usual, 8, 20)));
        const int frames = s.Run(1);
        CHECK(frames > 3 && frames < 25 && s.Still());
        const auto red = Paint(s, page);
        CHECK(red && is(*red, kRed));
        CHECK(Near(At(*red, 100, 0), FromLab(kRed.edge)) && Near(At(*red, 0, 90), FromLab(kRed.edge)));
        CHECK(theme::Surface().edge == theme::MakeSurfaces(look, Rgb(0xD9775F)).edge);  // nothing of it is left behind
        // Turned round half way, and at once where nothing is to move.
        s.frame.SetGround(kBlue);
        s.Run(0.05);
        s.frame.SetGround(kRed);
        s.Run(1);
        CHECK(Paint(s, page)->data == red->data);
        theme::SetAnimations(false);
        s.frame.SetGround(kBlue);
        CHECK(s.Still() && is(*Paint(s, page), kBlue));
        // In another look while it is there it is as if it had begun in that one.
        for (const theme::Look other : theme::kLooks) {
            theme::SetLook(other);
            CHECK(is(*Paint(s, page), kBlue));
        }
        theme::SetLook(look);
        // And in that of the look again, as if there had never been another.
        s.frame.SetGround({});
        CHECK(s.Still() && Paint(s, page)->data == usual->data);
        theme::SetAnimations(true);
    }
    theme::SetLook(theme::Look::Layers);
}

// Only what is behind the window is blurred: through a panel over another one, what is written there would be seen.
TEST(AGroundOverAnotherPanelLetsNothingThrough) {
    theme::SetLook(theme::Look::Glass);
    FrameStage s;
    s.frame.SetGround(kBlue);
    Layer& other = s.Add({150, 120, 100, 100});
    other.SetRoot<Card>();
    s.scene.BringToFront(s.layer);
    const Pixels own = Painted(kBlue, 200, 180), through = Painted(SeenThrough(kBlue), 200, 180);
    const Color page = Rgb(0xB2B2B2);
    s.Run(0.3);
    s.Drawn();
    if (const auto over = Paint(s, page)) {
        CHECK(s.frame.Filled().a == 1);
        CHECK(Near(At(*over, 8, 20), At(own, 8, 20)) && Near(At(*over, 190, 170), At(own, 190, 170)) && Near(At(*over, 100, 90), At(own, 100, 90)));
        other.SetBounds({0, 0, 50, 50});
        s.scene.Layout();
        CHECK(!s.layer.Dirty().Empty());
        const float alpha = theme::Surface().body.a;
        const Color end = On(At(through, 8, 20).Alpha(alpha), page);
        // It goes over with the other panels, not at once.
        s.Run(0.03);
        const Color half = At(*Paint(s, page), 8, 20);
        CHECK(half.g > At(*over, 8, 20).g + 2 / 255.0f && half.g < end.g - 2 / 255.0f);
        s.Run(0.3);
        CHECK(s.Still() && alpha < 1 && Near(At(*Paint(s, page), 8, 20), end));
    }
    theme::SetLook(theme::Look::Layers);
}

TEST(AFoldedPanelHasTheGroundOfTheOthers) {
    FrameStage s;
    s.frame.SetGround(kRed);
    s.Run(0.5);
    s.frame.RetireContent();
    s.frame.SetCollapsed(true);
    s.frame.GlideTo({100, 80, 200, PanelFrame::kTitleHeight}, 0.2f);
    s.Run(0.1);
    CHECK(s.frame.GroundTones() == kRed);  // as long as something of the content is to be seen
    s.Run(0.5);
    CHECK(!s.frame.GroundTones() && s.Still());
    // Moved while it is folded, and unfolded: there is none until the content has one.
    s.frame.GlideTo({120, 80, 200, PanelFrame::kTitleHeight}, 0.1f);
    s.frame.SetCollapsed(false);
    s.frame.SetContent(std::make_unique<Probe>());
    s.frame.GlideTo({120, 80, 200, 180}, 0.2f);
    s.Run(0.5);
    CHECK(!s.frame.GroundTones() && s.Still());
}

TEST(AContentFindsThePanelItIsIn) {
    FrameStage s;
    auto content = std::make_unique<Column>();
    View& inner = content->Add<Probe>();
    s.frame.SetContent(std::move(content));
    CHECK(PanelFrame::Around(inner) == &s.frame);
    CHECK(!PanelFrame::Around(s.frame) && !PanelFrame::Around(Probe{}));
}
