// The panel App recorder: whom it offers and chooses by itself, the button, the line under it, and that it is idle.
#include "features/panels/record_panel.h"

#include "check.h"
#include "features/panels/panel_parts.h"
#include "features/panels/time_words.h"
#include "panel_bench.h"
#include "posted.h"
#include "recording_at.h"

using namespace soundhud;
using Kind = audio::CaptureState::Kind;

namespace {

constexpr wchar_t kMusic[] = L"c:\\music\\music.exe", kGame[] = L"c:\\game\\game.exe", kChat[] = L"c:\\chat\\chat.exe";

struct Bench : PanelWorld {
    const UiThread ui;
    RecordingAt at{services, sessions};
    AppRecording& recording = *at.recording;
    std::vector<std::wstring> revealed;
    bool there = true;
    std::unique_ptr<Panel> panel;
    std::unique_ptr<PanelBench> stage;

    Bench() {
        ReplayOutside outside;
        outside.find = [this](const std::wstring&, std::function<void(bool)> done) { done(there); };
        outside.reveal = [this](const std::wstring& path) { revealed.push_back(path); };
        outside.clock = [this] { return RecordingAt::kClock + at.clock->awake; };
        panel = MakeRecordPanel(services, at.recording, sessions, std::move(outside));
        stage = std::make_unique<PanelBench>(*panel);
    }
    ~Bench() { stage.reset(); }
    void Look() {
        stage->Look();
        Settle();
    }
    void Settle() {
        sessions->Pump();
        HandlePosted();
        stage->Run(0.15);
    }
    std::wstring Source() const { return stage->Get<ui::DropDown>()->Text(); }
    const ui::Button& Button() const { return *stage->Get<ui::Button>(); }
    void Press() {
        stage->Click(Button());
        Settle();
    }
    std::vector<std::wstring> Line() const {
        std::vector<std::wstring> words;
        if (const ui::ListRow* line = stage->Get<ui::ListRow>())
            for (const auto& child : line->Children())
                if (const auto* label = dynamic_cast<const ui::Label*>(child.get()); label && label->Visible() && !label->Text().empty()) words.push_back(label->Text());
        return words;
    }
    bool Lit() const { return stage->Get<ui::ListRow>() && stage->Get<ui::ListRow>()->Current(); }
    // Chooses the n-th entry of the list, and returns what that is.
    std::wstring Choose(size_t n) {
        stage->Click(*stage->Get<ui::DropDown>());
        stage->Run(0.3);
        const ui::Layer* popup = stage->Scene().scene.Popup();
        ui::ScrollView* list = nullptr;
        for (ui::View* v = popup ? &popup->Root() : nullptr; !list && v && !v->Children().empty();) {
            v = v->Children().front().get();
            list = dynamic_cast<ui::ScrollView*>(v);
        }
        if (!list || n >= list->Content().Children().size()) return L"none";
        list->ScrollIntoView(*list->Content().Children()[n]);
        stage->Run(0.3);
        stage->Click(*list->Content().Children()[n]);
        stage->Run(0.3);
        return Source();
    }
};

std::wstring Guessed(FakeSessions& sessions, const audio::Target& front = {}, const std::wstring& heard = {}) {
    const AppGuess guess = GuessApp(sessions.List(), front, heard);
    return guess.key + (guess.sure ? L"" : L"?");
}

}  // namespace

TEST(TheAppToRecordIsTheOnlyOneThatPlaysOrTheOneInFrontOrTheLastHeard) {
    FakeSessions s;
    CHECK(Guessed(s) == L"?");
    s.PlaySystemSounds();
    s.Play(L"c:\\windows\\explorer.exe", 3);
    CHECK(Guessed(s) == L"?");  // neither is an app by itself
    s.Play(kMusic, 10).active = false;
    CHECK(Guessed(s) == std::wstring(kMusic) + L"?");
    s.Play(kGame, 20);
    CHECK(Guessed(s) == kGame);  // the only one that plays
    s.Play(kChat, 30);
    CHECK(Guessed(s) == std::wstring(kChat) + L"?");  // nobody is heard: the first by name
    CHECK(Guessed(s, {20, kGame, L"game"}) == kGame);
    CHECK(Guessed(s, {10, kMusic, L"music"}, kGame) == kGame);  // the one in front does not play
    CHECK(Guessed(s, {}, kMusic) == std::wstring(kChat) + L"?");
    s.world[3].peak = 0.2f;
    CHECK(Guessed(s) == kGame);
    s.world[3].muted = true;
    s.world[4].peak = 0.1f;
    CHECK(Guessed(s) == kChat);
}

TEST(TheRecorderBeginsWithAPressAndEndsWithTheNext) {
    Bench b;
    b.sessions->Play(kMusic, 10);
    b.sessions->Play(kGame, 20).active = false;
    b.stage->Open();
    b.Look();
    CHECK(b.Source() == L"music.exe" && b.Button().Text() == L"录制" && b.Button().Enabled() && b.Line().empty() && b.at.made.empty());
    // Those that play come first, and everything last.
    CHECK(b.Choose(1) == L"game.exe" && b.Choose(2) == L"系统音频" && b.Choose(3) == L"none");
    b.stage->Run(1);
    b.stage->Away();
    b.Look();
    CHECK(b.Source() == L"系统音频" && b.Choose(0) == L"music.exe");  // chosen by hand, it stays until the panel is closed
    b.Press();
    CHECK(b.at.made.size() == 1 && b.at.Last().processes == std::vector<RecordedProcess>{{10}});
    b.at.Last().Is(Kind::Recording);
    b.at.clock->Pass(65);
    b.stage->Run(0.2);
    CHECK(b.Button().Text() == L"停止  1:05" && !b.stage->Get<ui::DropDown>()->Enabled());
    b.Press();
    CHECK(b.at.Last().stopped && b.Button().Text() == L"录制" && !b.Button().Enabled());  // until it is in the file
    b.at.Last().End(65);
    b.stage->Run(0.2);
    CHECK(b.Button().Enabled() && b.notices.shown.empty() && b.Lit());
    const auto line = b.Line();
    CHECK(line.size() == 3 && line[0] == L"已保存" && line[2] == L"1 分 5 秒");
    b.stage->Run(7);
    CHECK(!b.Lit());
    b.stage->Click(*b.stage->Get<ui::ListRow>());
    CHECK(b.revealed == std::vector<std::wstring>{b.at.Last().path} && b.shell.toggled == 1);
    b.there = false;
    b.stage->Click(*b.stage->Get<ui::ListRow>());
    b.stage->Run(0.2);
    CHECK(b.Line()[2] == L"1 分 5 秒 · 文件不存在");
}

TEST(ClosingTheRecorderSavesAndPuttingItAwayDoesNot) {
    Bench b;
    b.sessions->Play(kMusic, 10);
    b.stage->Open();
    b.Look();
    b.Press();
    b.at.Last().Is(Kind::Recording);
    b.stage->Away();
    CHECK(b.recording.Going() && b.notices.ongoingApp && b.sessions->LevelSubscribers() == 0);
    b.Look();
    CHECK(b.Button().Text().starts_with(L"停止") && b.Source() == L"music.exe");
    b.stage->Away();
    b.stage->Close();
    CHECK(b.at.Last().stopped && !b.notices.ongoingApp);
    b.at.Last().End(3);
    CHECK(b.notices.shown.size() == 1 && b.notices.shown[0].title == L"已保存录音");  // nobody is looking at the panel
    CHECK(b.sessions->Subscribers() == 0);
}

TEST(TheRecorderWaitsForWhoeverIsHeardNext) {
    Bench b;
    b.sessions->Play(kMusic, 10);
    b.sessions->Play(kGame, 20);
    b.stage->Open();
    b.Look();
    CHECK(b.Source() == L"game.exe" && b.sessions->LevelSubscribers() == 1);
    const auto source = std::make_shared<audio::Source>(audio::Source{kMusic, L"music.exe"});
    b.sessions->Hear({{1, source, {{0, 0.2f, false}}}});
    b.Settle();
    CHECK(b.Source() == L"music.exe" && b.sessions->LevelSubscribers() == 0);
    // It stays the one while it plays, and the user's choice stays in any case.
    b.sessions->Play(kChat, 30);
    b.Settle();
    CHECK(b.Source() == L"music.exe");
    b.stage->Away();
    CHECK(b.sessions->Subscribers() == 0 && b.sessions->LevelSubscribers() == 0);
}

TEST(TheRecorderSaysWhatIsTheMatter) {
    Bench b;
    b.sessions->Play(kMusic, 10).muted = true;
    b.stage->Open();
    b.Look();
    b.Press();
    b.at.Last().Is(Kind::Recording);
    b.Settle();
    CHECK(b.stage->Says(L"music.exe 已静音"));
    b.sessions->MuteByHand(10, false);
    b.Settle();
    CHECK(!b.stage->Says(L"music.exe 已静音"));
    b.sessions->Quit(10);
    b.sessions->Pump();
    b.at.Last().Exit(10);
    b.Settle();
    CHECK(b.stage->Says(L"music.exe已退出") || b.stage->Says(L"music.exe 已退出"));
    b.at.clock->Pass(10);
    b.at.Last().sounded = false;
    b.at.Last().path.clear();
    b.at.Last().End(2);
    b.Settle();
    CHECK(b.Line() == std::vector<std::wstring>{L"未录到声音"} && b.Lit() && b.notices.shown.empty());
    CHECK(b.Source() == L"music.exe" && !b.Button().Enabled());  // it is not there
    b.stage->Away();
    b.Look();
    CHECK(b.Line().empty() && b.Source() == L"系统音频" && b.Button().Enabled());
}

TEST(TheRecorderHasNothingToDoWhileNothingIsRecorded) {
    Bench b;
    b.sessions->Play(kMusic, 10);
    b.stage->Open();
    b.Look();
    b.stage->Run(1);
    CHECK(b.stage->Run(20) == 0 && b.at.made.empty());
}
