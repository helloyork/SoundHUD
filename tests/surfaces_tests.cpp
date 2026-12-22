// What the panels are made of, in each look and with every accent somebody may have: text is read on it, and things lying on
// each other are told apart.
#include <cmath>

#include "check.h"
#include "ui/oklab.h"
#include "ui/theme.h"

using namespace soundhud;
using namespace soundhud::ui;

namespace {

// `top` painted over `ground`, as the screen shows it.
Color Over(Color ground, Color top) { return Mix(ground, top.Alpha(1), top.a).Alpha(1); }

template <typename Do>
void WithEveryLook(Do&& check) {
    for (theme::Look look : theme::kLooks)
        for (uint32_t accent : {0x000000u, 0xFFFFFFu, 0x808080u, 0x0078D4u, 0x001A5Eu, 0xD9775Fu, 0xE81123u, 0xFFF100u, 0x10893Eu, 0x8764B8u, 0x00FF00u})
            for (bool seeThrough : {true, false}) check(theme::MakeSurfaces(look, Rgb(accent), seeThrough), Rgb(accent), look, seeThrough);
}

}  // namespace

TEST(TextIsReadOnEverySurfaceInEveryLook) {
    WithEveryLook([](const theme::Surfaces& s, Color, theme::Look, bool) {
        // The blurred screen under its veil at its worst for white text: a white page.
        const Color body = Over(Rgb(0xB2B2B2), s.body);
        for (Color on : {body, Over(body, s.control), Over(body, s.controlHover), Over(body, s.current), Over(body, s.chosen), Over(body, s.chosenHover), s.solid, s.raised}) {
            CHECK(Contrast(Over(on, theme::kText), on) >= 4.5f);
            CHECK(Contrast(Over(on, theme::kTextDim), on) >= 2.8f);
        }
    });
}

// Behind glass there may be anything: a white page and a black one are the ends of it, both under the veil of the blur.
TEST(TextAndTheAccentAreReadOnGlassOverAWhitePageAndABlackOne) {
    for (const uint32_t accent : {0x000000u, 0xFFFFFFu, 0x808080u, 0x0078D4u, 0x001A5Eu, 0xD9775Fu, 0xE81123u, 0xFFF100u, 0x10893Eu, 0x8764B8u, 0x00FF00u}) {
        const theme::Surfaces s = theme::MakeSurfaces(theme::Look::Glass, Rgb(accent));
        const Color bright = theme::MakeAccent(Rgb(accent)).bright;
        for (const Color page : {White(1), Black(1)}) {
            const Color body = Over(Over(page, Black(0.30f)), s.body);
            for (const Color on : {body, Over(body, s.control), Over(body, s.controlHover), Over(body, s.rowHover), Over(body, s.current), Over(body, s.chosen)}) {
                CHECK(Contrast(Over(on, theme::kText), on) >= 6.5f);
                CHECK(Contrast(Over(on, theme::kTextDim), on) >= 3.8f);
                CHECK(Contrast(Over(on, theme::kTextFaint), on) >= 2.5f);
            }
            CHECK(Contrast(bright, body) >= 3.5f);
            for (const Color on : {Over(body, s.control), Over(body, s.current), Over(body, s.chosen)}) CHECK(Contrast(bright, on) >= 2.85f);
        }
    }
}

TEST(ATileStandsOutFromThePanelAndTheChosenOneFromTheOthers) {
    WithEveryLook([](const theme::Surfaces& s, Color accent, theme::Look, bool) {
        const Color body = Over(Rgb(0x101010), s.body), tile = Over(body, s.control);
        CHECK(Contrast(tile, body) >= 1.12f);
        CHECK(Contrast(Over(body, s.track), body) >= 1.25f);
        CHECK(Contrast(Over(Over(body, s.chosen), s.chosenEdge), Over(tile, s.controlEdge)) >= 1.5f);
        CHECK(Contrast(theme::MakeAccent(accent).bright, body) >= 4.5f);
        CHECK(Contrast(theme::MakeAccent(accent).bright, Over(body, s.track)) >= 2.8f);
    });
}

TEST(OnlyGlassIsSeenThroughAndOnlyWhereSomethingIsBlurredBehindIt) {
    WithEveryLook([](const theme::Surfaces& s, Color, theme::Look look, bool seeThrough) {
        CHECK((s.body.a < 1) == (look == theme::Look::Glass && seeThrough));
        CHECK(s.solid.a == 1 && s.raised.a == 1);
    });
}

TEST(TheTintIsTheHueOfTheAccentAndAGreyOneLeavesTheGreys) {
    for (uint32_t accent : {0x0078D4u, 0xD9775Fu, 0x10893Eu}) {
        const LCh own = ToLCh(ToLab(Rgb(accent))), body = ToLCh(ToLab(theme::MakeSurfaces(theme::Look::Tinted, Rgb(accent)).body));
        CHECK(body.c > 0.01f && body.c < 0.03f);
        CHECK(std::abs(std::remainder(own.h - body.h, 6.2831853f)) < 0.15f);
    }
    CHECK(ToLCh(ToLab(theme::MakeSurfaces(theme::Look::Tinted, Rgb(0x808080)).body)).c < 0.004f);
}

TEST(ALookKeepsItsNameAndAnUnknownNameIsTheDefault) {
    for (theme::Look look : theme::kLooks) CHECK(theme::LookNamed(theme::NameOf(look)) == look);
    CHECK(theme::LookNamed(L"") == theme::Look::Layers);
    CHECK(theme::LookNamed(L"aurora") == theme::Look::Layers);
}

TEST(AnotherLookIsToldOnce) {
    CHECK(theme::CurrentLook() == theme::Look::Layers);
    CHECK(theme::SetLook(theme::Look::Tinted));
    CHECK(!theme::SetLook(theme::Look::Tinted));
    CHECK(theme::SetLook(theme::Look::Layers));
}
