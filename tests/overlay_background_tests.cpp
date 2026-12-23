#include <string>
#include <vector>

#include "check.h"
#include "core/json.h"
#include "overlay/background.h"

using namespace soundhud;
using overlay::Background;
using ui::theme::Look;

namespace {

json::Value Read(const char* text) {
    return json::Parse(text).value_or(json::Value::Object());
}

}  // namespace

TEST(BackgroundIsReadFromTheSettings) {
    CHECK(overlay::ReadBackground(Read(R"({"overlay": {"background": "dim"}})")) == Background::Dim);
    CHECK(overlay::ReadBackground(Read(R"({"overlay": {"background": "blur"}})")) == Background::Blur);
}

TEST(BackgroundIsDimUnlessTheSettingsSayBlur) {
    CHECK(overlay::ReadBackground(Read("{}")) == Background::Dim);
    CHECK(overlay::ReadBackground(Read(R"({"overlay": {"hotkey": "none"}})")) == Background::Dim);
    CHECK(overlay::ReadBackground(Read(R"({"overlay": {"background": "frosted"}})")) == Background::Dim);  // a newer SoundHUD's
    CHECK(overlay::ReadBackground(Read(R"({"overlay": {"background": "Blur"}})")) == Background::Dim);
    CHECK(overlay::ReadBackground(Read(R"({"overlay": {"background": 1}})")) == Background::Dim);
    CHECK(overlay::ReadBackground(Read(R"({"overlay": {"background": null}})")) == Background::Dim);
    CHECK(overlay::ReadBackground(Read(R"({"overlay": "blur"})")) == Background::Dim);
}

TEST(BackgroundIsWrittenNextToWhatIsThere) {
    json::Value settings = Read(R"({"overlay": {"hotkey": "win+shift+x"}})");
    overlay::WriteBackground(settings.At(L"overlay"), Background::Blur);
    CHECK(json::Dump(settings) == "{\n  \"overlay\": {\n    \"hotkey\": \"win+shift+x\",\n    \"background\": \"blur\"\n  }\n}\n");
    CHECK(overlay::ReadBackground(settings) == Background::Blur);
    overlay::WriteBackground(settings.At(L"overlay"), Background::Dim);
    CHECK(settings[L"overlay"][L"background"].AsString() == L"dim");
    CHECK(overlay::ReadBackground(settings) == Background::Dim);
}

TEST(BackgroundBlurIsLighterButOnlyWithTheBlur) {
    const overlay::BackgroundLook dim = overlay::LookOf(Background::Dim), blur = overlay::LookOf(Background::Blur);
    CHECK(!dim.blur && !dim.busiesGpu);
    CHECK(blur.blur && blur.busiesGpu);
    CHECK(blur.veil > 0 && blur.veil < dim.veil);
}

TEST(BackgroundOnlyTheBlurIsAskedAboutAndOnlyWithoutADiscreteGpu) {
    CHECK(overlay::AskBeforeChoosing(Background::Blur, false));
    CHECK(!overlay::AskBeforeChoosing(Background::Blur, true));
    CHECK(!overlay::AskBeforeChoosing(Background::Dim, false));
    CHECK(!overlay::AskBeforeChoosing(Background::Dim, true));
}

TEST(BackgroundChoiceTellsOfChangesOnly) {
    overlay::BackgroundChoice choice;
    int told = 0;
    choice.onChanged = [&] { ++told; };
    CHECK(choice.Get() == Background::Dim);
    choice.Set(Background::Dim);
    CHECK(told == 0);
    choice.Set(Background::Blur);
    CHECK(told == 1 && choice.Get() == Background::Blur);
    choice.Set(Background::Blur);
    CHECK(told == 1);
    choice.Set(Background::Dim);
    CHECK(told == 2);
}

// ---- the look of the panels, and what it does to the background

TEST(LookIsReadFromTheSettingsAndIsLayersUnlessTheySayAnother) {
    CHECK(overlay::ReadLook(Read(R"({"overlay": {"look": "layers"}})")) == Look::Layers);
    CHECK(overlay::ReadLook(Read(R"({"overlay": {"look": "glass"}})")) == Look::Glass);
    CHECK(overlay::ReadLook(Read(R"({"overlay": {"look": "tinted"}})")) == Look::Tinted);
    CHECK(overlay::ReadLook(Read("{}")) == Look::Layers);
    CHECK(overlay::ReadLook(Read(R"({"overlay": {"look": "aurora"}})")) == Look::Layers);  // a newer SoundHUD's
    CHECK(overlay::ReadLook(Read(R"({"overlay": {"look": 2}})")) == Look::Layers);
    CHECK(overlay::ReadLook(Read(R"({"overlay": "glass"})")) == Look::Layers);
}

TEST(LookIsWrittenNextToTheBackground) {
    json::Value settings = Read(R"({"overlay": {"background": "dim"}})");
    overlay::WriteLook(settings.At(L"overlay"), Look::Glass);
    CHECK(json::Dump(settings) == "{\n  \"overlay\": {\n    \"background\": \"dim\",\n    \"look\": \"glass\"\n  }\n}\n");
    CHECK(overlay::ReadLook(settings) == Look::Glass && overlay::ReadBackground(settings) == Background::Dim);
}

TEST(BehindGlassThereIsABlurWhateverHasBeenChosen) {
    for (const Background chosen : {Background::Dim, Background::Blur}) {
        CHECK(overlay::Behind(chosen, Look::Glass) == Background::Blur);
        CHECK(overlay::Behind(chosen, Look::Layers) == chosen && overlay::Behind(chosen, Look::Tinted) == chosen);
    }
    // The choice itself stays, and is there again with another look.
    overlay::BackgroundChoice choice;
    int told = 0;
    choice.onChanged = [&] { ++told; };
    choice.SetLook(Look::Layers);
    CHECK(told == 0);
    choice.SetLook(Look::Glass);
    CHECK(told == 1 && choice.Get() == Background::Dim && choice.Behind() == Background::Blur);
    choice.SetLook(Look::Glass);
    CHECK(told == 1);
    choice.SetLook(Look::Tinted);
    CHECK(told == 2 && choice.Look() == Look::Tinted && choice.Behind() == Background::Dim);
}

// Otherwise there is a moment in which what is behind them is sharp in them.
TEST(BodiesAreSolidBeforeTheBlurBehindThemGoes) {
    std::string done;
    bool refuses = false;
    const auto change = [&](bool there, bool wanted, bool seenThrough) {
        done.clear();
        return overlay::ChangeBlur(there, wanted, seenThrough, [&] { done += "solid "; }, [&](bool on) {
            done += on ? "blur " : "sharp ";
            return !refuses;
        });
    };
    CHECK(!change(true, false, true) && done == "solid sharp ");
    CHECK(!change(true, false, false) && done == "sharp ");  // they are solid already
    CHECK(change(false, true, false) && done == "blur ");
    CHECK(change(true, true, true) && done.empty());
    CHECK(!change(false, false, false) && done.empty());
    refuses = true;  // then it is as it was
    CHECK(change(true, false, true) && done == "solid sharp ");
    CHECK(!change(false, true, false) && done == "blur ");
}

TEST(BodiesAreSeenThroughOnlyOverABlurThatIsThere) {
    bool refused = false;
    std::vector<bool> asked;
    const auto blur = [&](bool on) {
        asked.push_back(on);
        return on && !refused;
    };
    const float dim = overlay::LookOf(Background::Dim).veil, light = overlay::LookOf(Background::Blur).veil;
    overlay::BackgroundChoice choice;
    overlay::Worn worn = overlay::PutOn(choice, blur);
    CHECK(worn.veil == dim && !worn.blurred && asked == std::vector<bool>{false});
    choice.SetLook(Look::Glass);
    worn = overlay::PutOn(choice, blur);
    CHECK(worn.veil == light && worn.blurred && asked.back());
    // Windows will not: as dark as without a blur, and nothing is told to be seen through.
    refused = true;
    worn = overlay::PutOn(choice, blur);
    CHECK(worn.veil == dim && !worn.blurred);
    CHECK(ui::theme::MakeSurfaces(Look::Glass, ui::Rgb(0x0078D4), worn.blurred).body.a == 1);
    refused = false;
    // Back to another look: the background that had been chosen.
    choice.SetLook(Look::Layers);
    worn = overlay::PutOn(choice, blur);
    CHECK(worn.veil == dim && !worn.blurred && !asked.back());
    choice.Set(Background::Blur);
    worn = overlay::PutOn(choice, blur);
    CHECK(worn.veil == light && worn.blurred);
}
