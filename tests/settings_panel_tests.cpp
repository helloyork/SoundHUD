#include "features/panels/settings_panel.h"

#include <cmath>
#include <fstream>
#include <sstream>

#include "check.h"
#include "fake_keyboard.h"
#include "fake_replay.h"
#include "microphone_at.h"
#include "painted.h"
#include "panel_stage.h"
#include "ui/key_picker.h"
#include "ui/scroll.h"

using namespace soundhud;
using overlay::Background;
using ui::theme::Look;

namespace {

struct Bench {
    explicit Bench(bool discrete = false, const char* settings = nullptr) {
        wchar_t folder[MAX_PATH] = L"", file[MAX_PATH] = L"";
        GetTempPathW(MAX_PATH, folder);
        GetTempFileNameW(folder, L"mxs", 0, file);
        path = file;
        if (settings) std::ofstream(path, std::ios::binary) << settings;
        else DeleteFileW(file);
        around.settings.Load(path);
        background.onChanged = [this] { ++told; };
        replay = std::make_shared<FakeReplay>(around.settings);
        SettingsOutside outside;
        outside.hasDiscreteGpu = [this, discrete] {
            ++asked;
            return discrete;
        };
        outside.displayLanguage = [this] { return display; };
        outside.transparency = [this] { return transparency; };
        panel = MakeSettingsPanel(around.services, background, replay, microphone = IdleMicrophone(around.services), outside);
        told = 0;  // what it read from the file is not a change the overlay has to follow
    }
    ~Bench() {
        stage = nullptr;
        around.settings.Finish();
        DeleteFileW(path.c_str());
    }
    void Open(float scale = 1) {
        stage = nullptr;  // the view that was, before the next is made
        // Higher than it opens, or the stage would have no room for its lists.
        stage = std::make_unique<PanelStage>(*panel, ui::Size{panel->Info().size.w, 400}, scale);
    }

    // The look of the panels is the line above the background.
    ui::Segmented& LookLine() { return *FindViews<ui::Segmented>(*stage->content).front(); }
    void Choose(Look look) {
        const ui::Rect r = LookLine().WindowBounds();
        stage->Click({r.x + r.w * (2 * static_cast<int>(look) + 1) / 6, r.Center().y});
        stage->Run(0.3);
    }
    ui::Segmented& Choice() { return *FindViews<ui::Segmented>(*stage->content).back(); }
    // 变暗 is the left half, 模糊 the right.
    void Choose(Background b) {
        const ui::Rect r = Choice().WindowBounds();
        stage->Click({r.x + r.w * (b == Background::Blur ? 0.75f : 0.25f), r.Center().y});
        stage->Run(0.3);
    }
    bool Asking() { return Says(*stage->content, Tr(Str::NoDiscreteGpu)); }
    // 使用模糊, then 取消: they are there only while it asks. Before them is the button of the first line, 编辑.
    std::vector<ui::Button*> Answers() {
        std::vector<ui::Button*> all = FindViews<ui::Button>(*stage->content);
        all.erase(all.begin());
        return all;
    }
    void Answer(bool yes) {
        stage->Click(*Answers()[yes ? 0 : 1]);
        stage->Run(0.3);
    }
    ui::DropDown& Length() { return *FindView<ui::DropDown>(*stage->content); }
    // How many lengths the list offers, after opening it; it is closed again.
    size_t Lengths() {
        size_t n = 0;
        stage->Click(Length());
        stage->Run(0.3);
        if (const ui::Layer* popup = stage->scene.Popup())
            if (const auto* list = FindView<ui::ScrollView>(popup->Root())) n = list->Content().Children().size();
        stage->scene.ClosePopup();
        stage->Run(0.3);
        return n;
    }
    // Chooses the n-th length from the list.
    void ChooseLength(size_t n) {
        stage->Click(Length());
        stage->Run(0.3);
        const ui::Layer* popup = stage->scene.Popup();
        CHECK(popup != nullptr);
        if (!popup) return;
        const auto* list = FindView<ui::ScrollView>(popup->Root());
        CHECK(list && n < list->Content().Children().size());
        if (list && n < list->Content().Children().size()) stage->Click(*list->Content().Children()[n]);
        stage->Run(0.3);
    }
    std::string File() {
        around.settings.Finish();
        std::ifstream in(path, std::ios::binary);
        std::stringstream all;
        all << in.rdbuf();
        return all.str();
    }

    Surroundings around;
    overlay::BackgroundChoice background;
    std::shared_ptr<FakeReplay> replay;
    std::shared_ptr<soundhud::Microphone> microphone;
    std::unique_ptr<Panel> panel;
    std::unique_ptr<PanelStage> stage;
    std::wstring path;
    std::wstring display = L"zh-CN";  // the language Windows is displayed in, as the panel is told
    overlay::Transparency transparency = overlay::Transparency::Shown;          // whether Windows shows any transparency
    int told = 0, asked = 0;
};

}  // namespace

TEST(SettingsPanelIsTheGearAtTheBottomOfTheRail) {
    Bench b;
    CHECK(b.panel->Info().id == L"settings" && b.panel->Info().title == Str::Settings && Tr(b.panel->Info().title) == L"设置");
    CHECK(b.panel->Info().intent == Intent::Settings && b.panel->Info().glyph == 0xE713);
    CHECK(!b.panel->Info().openAtFirst);
}

TEST(SettingsPanelTheFirstLineOpensTheWheel) {
    struct Shown : FakeShell {
        void ShowPanel(const std::wstring& panel) override { shown = panel; }
        std::wstring shown;
    } shell;
    for (const Language language : {Language::Chinese, Language::English}) {
        SpeakingIn speaking(language);
        Surroundings around;
        Services services{.settings = around.settings, .state = around.state, .notices = around.notices, .shell = shell};
        overlay::BackgroundChoice background;
        const auto panel = MakeSettingsPanel(services, background, std::make_shared<FakeReplay>(around.settings), IdleMicrophone(services), {});
        shell.shown.clear();
        PanelStage stage(*panel);
        CHECK(Texts(*stage.content).front() == (language == Language::Chinese ? L"轮盘" : L"Wheel"));
        ui::Button& edit = *FindView<ui::Button>(*stage.content);
        CHECK(edit.Text() == (language == Language::Chinese ? L"编辑" : L"Edit"));
        stage.Click(edit);
        CHECK(shell.shown == L"wheel");
        // All the lines are in sight as it opens.
        const auto* lines = dynamic_cast<ui::ScrollView*>(stage.content);
        CHECK(lines && lines->Content().GetSize().h <= lines->GetSize().h + 0.5f);
    }
}

TEST(SettingsPanelShowsWhatTheFileSays) {
    Bench dim;
    CHECK(dim.background.Get() == Background::Dim);
    dim.Open();
    CHECK(Says(*dim.stage->content, L"叠层背景") && dim.Choice().Selected() == 0 && !dim.Asking());

    Bench blur(false, R"({"overlay": {"background": "blur"}})");
    CHECK(blur.background.Get() == Background::Blur);
    blur.Open();
    CHECK(blur.Choice().Selected() == 1 && !blur.Asking());

    Bench strange(false, R"({"overlay": {"background": "frosted"}})");
    CHECK(strange.background.Get() == Background::Dim);
    strange.Open();
    CHECK(strange.Choice().Selected() == 0);
    strange.stage = nullptr;
    CHECK(strange.File().find("frosted") != std::string::npos);  // left as it was: nobody chose anything
}

TEST(SettingsPanelWithADiscreteGpuTheBlurIsTakenAtOnce) {
    Bench b(true);
    b.Open();
    b.Choose(Background::Blur);
    CHECK(b.asked == 1 && !b.Asking());
    CHECK(b.background.Get() == Background::Blur && b.told == 1);
    CHECK(b.Choice().Selected() == 1);
    CHECK(b.File().find("\"background\": \"blur\"") != std::string::npos);
    b.Choose(Background::Dim);
    CHECK(b.background.Get() == Background::Dim && b.told == 2 && b.asked == 1);  // nothing to ask about the veil
    CHECK(b.File().find("\"background\": \"dim\"") != std::string::npos);
}

TEST(SettingsPanelWithoutOneItAsksFirst) {
    Bench b(false);
    b.Open();
    CHECK(b.Answers().empty());
    b.Choose(Background::Blur);
    CHECK(b.asked == 1 && b.Asking());
    CHECK(b.Choice().Selected() == 1);                       // what was pressed, while it asks
    CHECK(b.background.Get() == Background::Dim && b.told == 0);  // but the overlay is as it was
    CHECK(b.Answers().size() == 2);
    b.Answer(true);
    CHECK(!b.Asking() && b.Answers().empty());
    CHECK(b.background.Get() == Background::Blur && b.told == 1);
    CHECK(b.File().find("\"background\": \"blur\"") != std::string::npos);
    // Back to the veil is not asked about.
    b.Choose(Background::Dim);
    CHECK(!b.Asking() && b.background.Get() == Background::Dim && b.told == 2);
}

TEST(SettingsPanelCancelLeavesTheVeil) {
    Bench b(false);
    b.Open();
    b.Choose(Background::Blur);
    b.Answer(false);
    CHECK(!b.Asking() && b.Choice().Selected() == 0);
    CHECK(b.background.Get() == Background::Dim && b.told == 0);
    CHECK(b.File().find("blur") == std::string::npos);
    // 变暗 instead of an answer is the same.
    b.Choose(Background::Blur);
    CHECK(b.Asking());
    b.Choose(Background::Dim);
    CHECK(!b.Asking() && b.Choice().Selected() == 0 && b.background.Get() == Background::Dim && b.told == 0);
}

// A question nobody answered before the overlay went away was not asked: the panel shows what is chosen.
TEST(SettingsPanelForgetsAnUnansweredQuestion) {
    Bench b(false);
    b.Open();
    b.Choose(Background::Blur);
    CHECK(b.Asking());
    b.stage->Hide();
    b.stage = nullptr;
    b.Open();
    CHECK(!b.Asking() && b.Choice().Selected() == 0 && b.background.Get() == Background::Dim);
}

// The question with its line wrapped fits the least size, at any scale.
TEST(SettingsPanelTheQuestionFitsTheLeastSize) {
    for (const float scale : {1.0f, 1.5f, 2.0f}) {
        for (const bool aboutLook : {false, true}) {
            Bench b(false);
            b.stage = std::make_unique<PanelStage>(*b.panel, b.panel->Info().least, scale);
            if (aboutLook) b.Choose(Look::Glass);
            else b.Choose(Background::Blur);
            const std::vector<ui::Button*> answers = b.Answers();
            CHECK(answers.size() == 2);
            if (answers.size() != 2) continue;
            const ui::Rect panel = b.stage->content->WindowBounds();
            CHECK(answers[0]->WindowBounds().Bottom() <= panel.Bottom() - ui::theme::kPadding + 0.5f);
            CHECK(answers[1]->WindowBounds().Right() <= panel.Right() - ui::theme::kPadding + 0.5f);
        }
    }
}

// ---- 面板外观

TEST(SettingsPanelHasTheThreeLooks) {
    Bench b(true);
    b.Open();
    CHECK(Says(*b.stage->content, L"面板外观") && b.LookLine().Selected() == 0 && b.LookLine().WindowBounds().Bottom() < b.Choice().WindowBounds().y);
    b.Choose(Look::Tinted);
    CHECK(b.LookLine().Selected() == 2 && b.background.Look() == Look::Tinted && b.told == 1);
    CHECK(b.asked == 0 && b.Choice().Enabled());  // nothing to blur
    CHECK(b.File().find("\"look\": \"tinted\"") != std::string::npos);
    b.Choose(Look::Tinted);
    CHECK(b.told == 1);
    b.Choose(Look::Layers);
    CHECK(b.LookLine().Selected() == 0 && b.told == 2 && b.File().find("\"look\": \"layers\"") != std::string::npos);

    Bench tinted(false, R"({"overlay": {"look": "tinted"}})");
    CHECK(tinted.background.Look() == Look::Tinted);
    tinted.Open();
    CHECK(tinted.LookLine().Selected() == 2);

    Bench strange(false, R"({"overlay": {"look": "aurora"}})");
    CHECK(strange.background.Look() == Look::Layers);
    strange.Open();
    CHECK(strange.LookLine().Selected() == 0);
    strange.Choose(Background::Dim);
    strange.stage = nullptr;
    CHECK(strange.File().find("aurora") != std::string::npos);  // left as it was: nobody chose another
}

// It opens with everything where it belongs: no choice comes from the first one.
TEST(SettingsPanelOpensWithItsChoicesInPlace) {
    for (const char* file : {R"({"overlay": {"look": "tinted", "background": "blur"}})", R"({"overlay": {"look": "glass"}})"}) {
        Bench b(true, file);
        b.Open();
        CHECK(!b.stage->scene.WantsFrame());
        const ui::Painted opened(b.stage->scene);
        b.stage->Run(0.5);
        CHECK(opened.Same(ui::Painted(b.stage->scene), ui::kStrayInText));
    }
}

// The blur belongs to glass: the line under it shows that and cannot be used, and what was chosen there comes back.
TEST(SettingsPanelGlassHasTheBlurAndTheOwnChoiceComesBack) {
    Bench b(true);
    b.Open();
    b.Choose(Look::Glass);
    CHECK(b.asked == 1 && !b.Asking() && b.told == 1);
    CHECK(b.background.Look() == Look::Glass && b.background.Get() == Background::Dim && b.background.Behind() == Background::Blur);
    CHECK(b.LookLine().Selected() == 1 && b.Choice().Selected() == 1 && !b.Choice().Enabled() && b.LookLine().Enabled());
    b.Choose(Background::Dim);  // nothing comes of it
    CHECK(b.Choice().Selected() == 1 && b.told == 1);
    CHECK(b.File().find("\"look\": \"glass\"") != std::string::npos && b.File().find("background") == std::string::npos);
    b.Choose(Look::Layers);
    CHECK(b.Choice().Enabled() && b.Choice().Selected() == 0 && b.background.Behind() == Background::Dim);

    // Both in the file: the same as it opens, and the choice of blur stays with another look.
    Bench both(false, R"({"overlay": {"background": "blur", "look": "glass"}})");
    both.Open();
    CHECK(both.LookLine().Selected() == 1 && both.Choice().Selected() == 1 && !both.Choice().Enabled() && !both.Asking());
    both.Choose(Look::Tinted);
    CHECK(both.background.Behind() == Background::Blur && both.Choice().Selected() == 1 && both.Choice().Enabled());
    // There is a blur already, so glass has nothing to ask about.
    both.Choose(Look::Glass);
    CHECK(!both.Asking() && both.asked == 0 && both.background.Look() == Look::Glass);
}

TEST(SettingsPanelWithoutADiscreteGpuGlassAsksFirst) {
    Bench b(false);
    b.Open();
    b.Choose(Look::Glass);
    CHECK(b.asked == 1 && b.Asking() && b.Answers().size() == 2);
    // The question is under the line it is about. Nothing has changed yet, and the background is still the user's.
    const ui::Rect yes = b.Answers()[0]->WindowBounds();
    CHECK(yes.y > b.LookLine().WindowBounds().Bottom() && yes.Bottom() < b.Choice().WindowBounds().y);
    CHECK(b.LookLine().Selected() == 1 && b.Choice().Selected() == 0 && b.Choice().Enabled());
    CHECK(b.background.Look() == Look::Layers && b.told == 0);
    b.Answer(false);
    CHECK(!b.Asking() && b.LookLine().Selected() == 0 && b.told == 0 && b.File().find("glass") == std::string::npos);

    b.Choose(Look::Glass);
    b.Answer(true);
    CHECK(!b.Asking() && b.LookLine().Selected() == 1 && b.background.Look() == Look::Glass && b.told == 1);
    CHECK(b.background.Get() == Background::Dim && !b.Choice().Enabled());
    CHECK(b.File().find("\"look\": \"glass\"") != std::string::npos);

    // Another look in place of an answer, and the other line in place of it: one question at a time.
    b.Choose(Look::Layers);
    b.Choose(Look::Glass);
    CHECK(b.Asking());
    b.Choose(Look::Tinted);
    CHECK(!b.Asking() && b.background.Look() == Look::Tinted && b.LookLine().Selected() == 2);
    b.Choose(Look::Glass);
    b.Choose(Background::Blur);
    CHECK(b.Asking() && b.Answers().size() == 2 && b.LookLine().Selected() == 2 && b.Choice().Selected() == 1);
    CHECK(b.Answers()[0]->WindowBounds().y > b.Choice().WindowBounds().Bottom());
    b.Answer(true);
    CHECK(b.background.Get() == Background::Blur && b.background.Look() == Look::Tinted);
}

// ---- no transparency in Windows

// Nothing is blurred then, and what is chosen looks like something else: one line under the choice says why.
TEST(SettingsPanelSaysWhyNothingIsSeenThrough) {
    for (const Language language : {Language::Chinese, Language::English}) {
        SpeakingIn speaking(language);
        const bool chinese = language == Language::Chinese;
        const std::wstring solid = chinese ? L"Windows 的透明效果已关闭　面板不透明" : L"Transparency effects are off in Windows; the panels are solid";
        const std::wstring dimmed = chinese ? L"Windows 的透明效果已关闭　背景变暗" : L"Transparency effects are off in Windows; the background is dimmed";
        Bench b(true);
        b.transparency = overlay::Transparency::EffectsOff;
        b.Open();
        const auto says = [&](const std::wstring& text) { return Says(*b.stage->content, text); };
        const auto line = [&](const std::wstring& text) {
            for (ui::Label* l : FindViews<ui::Label>(*b.stage->content))
                if (l->Text() == text) return l->WindowBounds();
            return ui::Rect{};
        };
        CHECK(!says(solid) && !says(dimmed));  // nothing is meant to be blurred

        b.Choose(Look::Glass);
        CHECK(says(solid) && !says(dimmed) && b.Answers().empty() && b.background.Look() == Look::Glass);
        CHECK(line(solid).y > b.LookLine().WindowBounds().Bottom() && line(solid).Bottom() < b.Choice().WindowBounds().y);
        // There is transparency again while the panel is open, and then none.
        const float below = b.Choice().WindowBounds().y;
        b.transparency = overlay::Transparency::Shown;
        b.panel->Refresh();
        b.stage->Run(0.1);
        CHECK(!says(solid) && !says(dimmed) && b.Choice().WindowBounds().y < below);
        b.transparency = overlay::Transparency::EffectsOff;
        b.panel->Refresh();
        b.stage->Run(0.1);
        CHECK(says(solid) && b.Choice().WindowBounds().y == below);

        b.Choose(Look::Tinted);
        CHECK(!says(solid) && !says(dimmed));
        b.Choose(Background::Blur);
        CHECK(says(dimmed) && !says(solid) && line(dimmed).y > b.Choice().WindowBounds().Bottom() && line(dimmed).Bottom() < b.Length().WindowBounds().y);
        b.Choose(Look::Glass);
        CHECK(says(solid) && !says(dimmed));  // one of the two
        b.stage = nullptr;
        b.Open();
        CHECK(says(solid));
        b.Choose(Look::Layers);
        b.Choose(Background::Dim);
        CHECK(!says(solid) && !says(dimmed));

        // The energy saver is another reason, and has a line of its own in either place. It can come and go while the panel is open.
        const std::wstring solidToSave = chinese ? L"Windows 的节能模式已开启　面板不透明" : L"Energy saver is on in Windows; the panels are solid";
        const std::wstring dimmedToSave = chinese ? L"Windows 的节能模式已开启　背景变暗" : L"Energy saver is on in Windows; the background is dimmed";
        b.transparency = overlay::Transparency::EnergySaver;
        b.Choose(Background::Blur);
        CHECK(says(dimmedToSave) && !says(solidToSave) && !says(dimmed) && !says(solid));
        b.Choose(Look::Glass);
        CHECK(says(solidToSave) && !says(dimmedToSave) && !says(dimmed) && !says(solid));
        b.transparency = overlay::Transparency::EffectsOff;
        b.panel->Refresh();
        b.stage->Run(0.1);
        CHECK(says(solid) && !says(solidToSave));
        b.transparency = overlay::Transparency::Shown;
        b.panel->Refresh();
        b.stage->Run(0.1);
        CHECK(!says(solid) && !says(solidToSave) && !says(dimmed) && !says(dimmedToSave));

        // Without a discrete GPU the question comes first. What there is meanwhile is no blur, and nothing is said about it.
        Bench asks(false);
        asks.transparency = overlay::Transparency::EffectsOff;
        asks.Open();
        asks.Choose(Look::Glass);
        CHECK(asks.Asking() && !Says(*asks.stage->content, solid) && !Says(*asks.stage->content, dimmed));
        asks.Answer(true);
        CHECK(!asks.Asking() && Says(*asks.stage->content, solid));
    }
}

// As with the question, the line is whole at the least size, wrapped, and what it has pushed down can be scrolled to.
TEST(SettingsPanelTheReasonFitsTheLeastSize) {
    const auto check = [](const char* file, float scale, overlay::Transparency why, Str text) {
        Bench b(true, file);
        b.transparency = why;
        b.stage = std::make_unique<PanelStage>(*b.panel, b.panel->Info().least, scale);
        const ui::Rect panel = b.stage->content->WindowBounds();
        int found = 0;
        for (ui::Label* l : FindViews<ui::Label>(*b.stage->content)) {
            CHECK(!l->Trimmed());
            if (l->Text() != Tr(text)) continue;
            ++found;
            const ui::Rect r = l->WindowBounds();
            CHECK(r.Right() <= panel.Right() - ui::theme::kPadding + 0.5f && r.Bottom() <= panel.Bottom() - ui::theme::kPadding + 0.5f);
        }
        CHECK(found == 1);
        const auto* lines = FindView<ui::ScrollView>(*b.stage->content);
        CHECK(lines && lines->MaxOffset() > 0);
    };
    const char* const glass = R"({"overlay": {"look": "glass"}})";
    const char* const blur = R"({"overlay": {"background": "blur"}})";
    for (const Language language : {Language::Chinese, Language::English}) {
        SpeakingIn speaking(language);
        for (const float scale : {1.0f, 1.5f, 2.0f}) {
            check(glass, scale, overlay::Transparency::EffectsOff, Str::NoTransparencySolid);
            check(blur, scale, overlay::Transparency::EffectsOff, Str::NoTransparencyDimmed);
            check(glass, scale, overlay::Transparency::EnergySaver, Str::EnergySaverSolid);
            check(blur, scale, overlay::Transparency::EnergySaver, Str::EnergySaverDimmed);
        }
    }
}

// ---- 回放缓冲时长

// The four lengths the replay panel offered, and 30 秒 without a word about it in the file.
TEST(SettingsPanelHasTheLengthOfTheReplayBuffer) {
    for (const float scale : {1.0f, 1.5f, 2.0f}) {
        Bench b;
        b.stage = std::make_unique<PanelStage>(*b.panel, b.panel->Info().least, scale);
        CHECK(Says(*b.stage->content, L"回放缓冲时长") && b.Length().Text() == L"30 秒");
        // Both lines fit the least size, the names lined up and the choices at the right edge.
        const ui::Rect panel = b.stage->content->WindowBounds(), length = b.Length().WindowBounds(), choice = b.Choice().WindowBounds();
        CHECK(length.Bottom() <= panel.Bottom() - ui::theme::kPadding + 0.5f && length.y >= choice.Bottom());
        CHECK(std::abs(length.Right() - (panel.Right() - ui::theme::kPadding)) < 0.5f && std::abs(choice.Right() - length.Right()) < 0.5f);
        std::vector<ui::Rect> names;
        for (ui::Label* l : FindViews<ui::Label>(*b.stage->content))
            if (l->Text() == L"叠层背景" || l->Text() == L"回放缓冲时长") names.push_back(l->WindowBounds());
        CHECK(names.size() == 2 && names[0].x == names[1].x && names[0].w == names[1].w && names[1].w + 12 + length.w <= panel.w);
    }
    Bench b;
    b.Open();
    CHECK(b.Lengths() == 4);
    const std::vector<std::wstring> words{L"15 秒", L"30 秒", L"1 分钟", L"2 分钟"};
    for (size_t i = 0; i < words.size(); ++i) {
        b.ChooseLength(i);
        CHECK(b.Length().Text() == words[i] && b.Length().Selected() == static_cast<int>(i));
    }
    CHECK(b.around.settings.Root()[L"replay"][L"seconds"].AsInt() == 120 && b.File().find("\"seconds\": 120") != std::string::npos);
}

// A length written into settings.json that is none of them is shown as it is, among them, until another is chosen.
TEST(SettingsPanelShowsALengthFromTheFileThatIsNoneOfTheChoices) {
    Bench b(false, R"({"replay": {"seconds": 45}})");
    b.Open();
    CHECK(b.Length().Text() == L"45 秒" && b.Length().Selected() == 2 && b.Lengths() == 5);
    CHECK(b.replay->starts.empty());  // nothing is recorded because of a look at the settings
    b.ChooseLength(0);
    CHECK(b.Length().Text() == L"15 秒" && b.Lengths() == 4);
    CHECK(b.File().find("\"seconds\": 15") != std::string::npos);
    // Beyond what the buffer can keep, it is what the buffer keeps.
    Bench most(false, R"({"replay": {"seconds": 1000}})");
    most.Open();
    CHECK(most.Length().Text() == L"5 分钟");
}

// A buffer that records follows the new length at once and keeps what it holds; one that waits for its program too.
TEST(SettingsPanelANewLengthIsFollowedByTheReplay) {
    Bench b;
    b.replay->Start({audio::CaptureSource::Kind::Program, {}, 7}, L"game", false);
    b.replay->Hold(30, [](double) { return 0.1f; });
    b.Open();
    b.ChooseLength(2);  // 1 分钟
    CHECK(b.replay->starts.size() == 2 && b.replay->stops == 0);
    const FakeReplay::Started& last = b.replay->starts.back();
    CHECK(last.seconds == 60 && last.source.pid == 7 && last.program == L"game" && !last.sameProgram);
    CHECK(b.replay->state.held == 30);
    b.ChooseLength(2);  // the same again: nothing happens
    CHECK(b.replay->starts.size() == 2);
    b.ChooseLength(0);
    CHECK(b.replay->state.seconds == 15 && b.replay->state.held == 15);
    b.replay->Wait(L"game");
    b.ChooseLength(1);
    CHECK(b.replay->state.waiting && b.replay->state.seconds == 30 && b.replay->starts.size() == 3);
    // And one that is off stays off: it reads the length when its panel starts it.
    b.replay->Stop();
    b.ChooseLength(3);
    CHECK(!b.replay->state.running && !b.replay->state.waiting && b.replay->starts.size() == 3);
    CHECK(b.around.settings.Root()[L"replay"][L"seconds"].AsInt() == 120);
}

// ---- Language / 语言

namespace {

// The last line, and the n-th of its choices: Auto, English, 中文.
ui::DropDown& LanguageLine(Bench& b) {
    return *FindViews<ui::DropDown>(*b.stage->content).back();
}
void ChooseLanguage(Bench& b, size_t n) {
    b.stage->Click(LanguageLine(b));
    b.stage->Run(0.3);
    const ui::Layer* popup = b.stage->scene.Popup();
    CHECK(popup != nullptr);
    if (!popup) return;
    const auto* list = FindView<ui::ScrollView>(popup->Root());
    CHECK(list && n < list->Content().Children().size());
    if (list && n < list->Content().Children().size()) b.stage->Click(*list->Content().Children()[n]);
    b.stage->Run(0.3);
}

}  // namespace

// Named in both languages, so that it is found in the one that is not understood; the languages in their own words.
TEST(SettingsPanelHasTheLanguageInBothLanguages) {
    for (const Language language : {Language::Chinese, Language::English}) {
        SpeakingIn speaking(language);
        Bench b;
        b.Open();
        CHECK(Says(*b.stage->content, L"Language / 语言") && FindViews<ui::DropDown>(*b.stage->content).size() == 2);
        CHECK(LanguageLine(b).Text() == (language == Language::Chinese ? L"自动" : L"Auto") && LanguageLine(b).Selected() == 0);
        b.stage->Click(LanguageLine(b));
        b.stage->Run(0.3);
        const ui::Layer* popup = b.stage->scene.Popup();
        const auto* list = popup ? FindView<ui::ScrollView>(popup->Root()) : nullptr;
        CHECK(list && list->Content().Children().size() == 3);
        b.stage->scene.ClosePopup();
        b.stage->Run(0.3);
        // English and 中文 are the same in either language.
        ChooseLanguage(b, 1);
        CHECK(LanguageLine(b).Text() == L"English");
        ChooseLanguage(b, 2);
        CHECK(LanguageLine(b).Text() == L"中文");
    }
    Bench en(false, R"({"language": "en"})");
    en.Open();
    CHECK(LanguageLine(en).Text() == L"English" && LanguageLine(en).Selected() == 1);
    Bench zh(false, R"({"language": "zh-CN"})");
    zh.Open();
    CHECK(LanguageLine(zh).Text() == L"中文" && LanguageLine(zh).Selected() == 2);
}

// A choice is written into settings.json and spoken at once: whatever can be seen is told to say it again.
TEST(SettingsPanelALanguageChosenIsSpokenAtOnce) {
    Bench b;
    int told = 0;
    b.around.services.languageChanged = [&] { ++told; };
    b.display = L"zh-CN";
    b.Open();
    ChooseLanguage(b, 1);  // English
    CHECK(CurrentLanguage() == Language::English && told == 1);
    CHECK(b.File().find("\"language\": \"en\"") != std::string::npos);
    // Auto on a computer displayed in Chinese: Chinese again.
    b.Open();
    ChooseLanguage(b, 0);
    CHECK(CurrentLanguage() == Language::Chinese && told == 2 && b.File().find("\"language\": \"auto\"") != std::string::npos);
    // 中文 is what auto said already: written down, and nothing on the screen has to change.
    b.Open();
    ChooseLanguage(b, 2);
    CHECK(CurrentLanguage() == Language::Chinese && told == 2 && b.File().find("\"language\": \"zh-CN\"") != std::string::npos);
    CHECK(LanguageLine(b).Selected() == 2);
}

// Auto on a computer displayed in English is English; and a language that this version does not know stays in the file
// until another is chosen.
TEST(SettingsPanelAutoFollowsWindowsAndAnUnknownLanguageIsKept) {
    Bench b(false, R"({"language": "fr"})");
    int told = 0;
    b.around.services.languageChanged = [&] { ++told; };
    b.display = L"en-US";
    SetLanguage(Language::English);  // as SoundHUD started on this computer
    b.Open();
    CHECK(LanguageLine(b).Selected() == 0);
    ChooseLanguage(b, 0);  // the same: nothing is written
    CHECK(told == 0 && b.File().find("\"fr\"") != std::string::npos);
    b.Open();
    ChooseLanguage(b, 2);
    CHECK(CurrentLanguage() == Language::Chinese && told == 1 && b.File().find("\"zh-CN\"") != std::string::npos);
    b.Open();
    ChooseLanguage(b, 0);
    CHECK(CurrentLanguage() == Language::English && told == 2);
}

// All the lines fit the least size in either language and at any scale: the names lined up and whole, the choices at the
// right edge. So does the question, with its line wrapped, whole in front of the lines it has pushed down.
TEST(SettingsPanelEverythingFitsTheLeastSizeInBothLanguages) {
    for (const Language language : {Language::Chinese, Language::English}) {
        SpeakingIn speaking(language);
        for (const float scale : {1.0f, 1.5f, 2.0f}) {
            for (const bool asking : {false, true}) {
                Bench b(false);
                b.stage = std::make_unique<PanelStage>(*b.panel, b.panel->Info().least, scale);
                if (asking) b.Choose(Background::Blur);
                CHECK(b.Asking() == asking);
                const ui::Rect panel = b.stage->content->WindowBounds();
                const float right = panel.Right() - ui::theme::kPadding, bottom = panel.Bottom() - ui::theme::kPadding;
                const ui::Rect last = LanguageLine(b).WindowBounds();
                const bool fits = (asking || last.Bottom() <= bottom + 0.5f) && std::abs(last.Right() - right) < 0.5f;
                if (!fits)
                    std::printf("    language %d, scale %.1f, asking %d: the last line ends at %.1f of %.1f\n", static_cast<int>(language), scale,
                                static_cast<int>(asking), last.Bottom(), bottom);
                CHECK(fits);
                for (ui::Button* answer : b.Answers())
                    CHECK(answer->WindowBounds().Right() <= right + 0.5f && answer->WindowBounds().Bottom() <= bottom + 0.5f);
                for (ui::Label* l : FindViews<ui::Label>(*b.stage->content)) {
                    if (l->Trimmed()) std::printf("    cut short: %ls\n", l->Text().c_str());
                    CHECK(!l->Trimmed());
                }
                std::vector<ui::Rect> names;
                for (ui::Label* l : FindViews<ui::Label>(*b.stage->content))
                    if (l->Text() == Tr(Str::PanelLook) || l->Text() == Tr(Str::OverlayBackground) || l->Text() == Tr(Str::ReplayBufferLength) ||
                        l->Text() == Tr(Str::LanguageBoth))
                        names.push_back(l->WindowBounds());
                CHECK(names.size() == 4 && names[0].x == names[3].x && names[0].w == names[3].w);
                for (ui::DropDown* d : FindViews<ui::DropDown>(*b.stage->content))
                    CHECK(names.size() == 4 && d->WindowBounds().x >= names[0].Right() + 11.5f);
                for (ui::Segmented* s : FindViews<ui::Segmented>(*b.stage->content)) {
                    CHECK(names.size() == 4 && s->WindowBounds().x >= names[0].Right() + 11.5f && std::abs(s->WindowBounds().Right() - right) < 0.5f);
                    // Closer together than they would like, with 14 on each side of a word, and never cut.
                    const float choices = s == &b.LookLine() ? 3.0f : 2.0f;
                    CHECK(s->GetSize().w >= s->Measure({ui::kUnbounded, ui::kUnbounded}).w - choices * 16);
                }
            }
        }
    }
}

// At the size it opens with, there is room for the lines and for nothing more. While the question is asked, they scroll.
TEST(SettingsPanelOpensAsLargeAsItsLines) {
    for (const Language language : {Language::Chinese, Language::English}) {
        SpeakingIn speaking(language);
        Bench b(false);
        b.stage = std::make_unique<PanelStage>(*b.panel);
        const ui::Rect panel = b.stage->content->WindowBounds();
        auto* lines = FindView<ui::ScrollView>(*b.stage->content);
        CHECK(lines && lines->MaxOffset() == 0);
        CHECK(std::abs(LanguageLine(b).WindowBounds().Bottom() - (panel.Bottom() - ui::theme::kPadding)) < 1.5f);
        b.Choose(Background::Blur);
        CHECK(b.Asking() && lines && lines->MaxOffset() > 0);
    }
}

TEST(SettingsPanelChoosesTheKeyOfPushToTalk) {
    const UiThread ui;
    FakeKeyboard keyboard;
    Surroundings around;
    Services services{.settings = around.settings, .state = around.state, .notices = around.notices, .shell = around.shell, .keys = keyboard.keys};
    overlay::BackgroundChoice background;
    {
        MicrophoneAt at(services, around.state);
        at.Start();
        const auto panel = MakeSettingsPanel(services, background, std::make_shared<FakeReplay>(around.settings), at.microphone);
        PanelStage stage(*panel);
        auto* key = FindView<ui::KeyPicker>(*stage.content);
        CHECK(key && Says(*stage.content, L"按住说话") && key->Text() == L"无" && keyboard.requests == 0);
        stage.Click(*key);
        keyboard.Tap(VK_VOLUME_DOWN);
        CHECK(key->Text() == L"不可用" && at.microphone->TalkKey() == 0);
        keyboard.Tap(VK_RCONTROL);
        CHECK(key->Text() == L"右 Ctrl" && at.microphone->TalkKey() == VK_RCONTROL);
        CHECK(at.Until(MicrophoneAt::State::Waiting) && !at.Heard(L"headset"));
        CHECK(around.settings.Root()[L"mic"][L"pushToTalk"].AsString() == L"rctrl");
        // Taken away: as it was.
        const ui::Rect r = key->WindowBounds();
        stage.Click({r.Right() - 16, r.Center().y});
        CHECK(key->Text() == L"无" && at.microphone->TalkKey() == 0 && at.Heard(L"headset"));
        CHECK(around.settings.Root()[L"mic"][L"pushToTalk"].AsString().empty());
    }
}
