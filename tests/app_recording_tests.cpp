// The app recorder: whom it records, that it is seen, and what becomes of it, with sessions, a clock and a recorder made up here.
#include "features/app_recording.h"

#include "check.h"
#include "fake_sessions.h"
#include "posted.h"
#include "recording_at.h"
#include "ui/notice_card.h"

using namespace soundhud;
using Kind = audio::CaptureState::Kind;
using Tone = ui::Notice::Tone;

namespace {

constexpr wchar_t kMusic[] = L"c:\\music\\music.exe", kGame[] = L"c:\\game\\game.exe";

struct Bench {
    Store settings, state;
    FakeNotices notices;
    FakeShell shell;
    Services services{.settings = settings, .state = state, .notices = notices, .shell = shell};
    std::shared_ptr<FakeSessions> sessions = std::make_shared<FakeSessions>();
    RecordingAt at{services, sessions};
    AppRecording& recording = *at.recording;

    // The music is in front and plays, and so does the game.
    Bench() {
        sessions->Play(kMusic, 10);
        sessions->Play(kGame, 20);
        sessions->front = {10, kMusic, L"music.exe"};
        at.parents = {{10, 1}, {20, 1}};
    }
    void Choose() {
        at.Sector().Run(nullptr);
        sessions->Pump();
    }
    void Begin() {
        Choose();
        at.Last().Is(Kind::Recording);
    }
    ui::Notice Said() const { return notices.shown.empty() ? ui::Notice{} : notices.shown.back(); }
};

}  // namespace

TEST(TheSectorRecordsTheAppInFrontUntilItIsChosenAgain) {
    Bench b;
    CHECK(b.at.Sector().Describe(nullptr).label == L"录制应用" && !b.at.Sector().Describe(nullptr).on);
    b.Begin();
    CHECK(b.recording.Going() && b.at.Last().processes == std::vector<RecordedProcess>{{10}});
    CHECK(b.notices.ongoingApp && b.notices.ongoingApp->name == L"music.exe" && !b.notices.ongoingApp->trouble && !b.notices.ongoing);
    b.at.clock->Pass(45);
    CHECK(b.notices.ongoingApp->seconds() == 45);
    const wheel::Item item = b.at.Sector().Describe(nullptr);
    CHECK(item.on && item.label == L"停止" && item.detail == L"0:45");
    const std::wstring name = b.at.Last().name(2);
    CHECK(name.starts_with(L"D:\\Recordings\\录音 music.exe 20") && name.ends_with(L" (2).wav"));
    b.Choose();
    CHECK(b.at.Last().stopped && !b.notices.ongoingApp && !b.recording.Going() && b.notices.shown.empty());  // not before it is in the file
    b.Choose();
    CHECK(b.at.made.size() == 1);  // and no other before that
    b.at.Last().End(45.2);
    CHECK(b.at.Last().gone && b.Said().title == L"已保存录音" && b.Said().text == L"45 秒" && b.Said().tone == Tone::Plain);
    const auto last = b.recording.Last();
    CHECK(last && last->path == b.at.Last().path && last->what == L"music.exe" && last->seconds == 45.2 && last->at == RecordingAt::kClock + b.at.clock->awake);
    CHECK(b.sessions->Subscribers() == 0 && b.at.clock->Alarms() == 0);
}

TEST(AnAppThatHasNotPlayedYetIsRecordedFromItsFirstSoundOn) {
    Bench b;
    b.sessions->front = {30, L"C:\\Other\\Other.exe", L"Other"};
    b.Begin();
    CHECK(b.at.Last().processes == std::vector<RecordedProcess>{{30}} && b.notices.ongoingApp->name == L"Other");
    b.at.parents[30] = 1;
    b.at.parents[31] = 1;
    b.sessions->Play(L"c:\\other\\other.exe", 30);
    b.sessions->Pump();
    CHECK(b.at.Last().processes == std::vector<RecordedProcess>{{30}});
    b.sessions->Play(L"c:\\other\\other.exe", 31);  // another process of the same app
    b.sessions->Pump();
    CHECK(b.at.Last().processes == (std::vector<RecordedProcess>{{30}, {31}}));
}

TEST(NobodyInFrontIsNobodyToRecord) {
    Bench b;
    b.sessions->front = {};
    b.Choose();
    CHECK(b.at.made.empty() && b.Said().title == L"无前台应用" && b.Said().tone == Tone::Quiet);
    b.sessions->front = {5, L"C:\\Windows\\explorer.exe", L"Windows Explorer"};  // it started everything there is
    b.Choose();
    CHECK(b.at.made.empty() && b.notices.shown.size() == 2 && !b.notices.ongoingApp);
}

TEST(TheFileEndsWhereTheAppExitsUnlessItComesBack) {
    Bench b;
    b.Begin();
    b.sessions->Quit(10);
    b.sessions->Pump();
    CHECK(!b.at.Last().held);  // it only stopped playing, for all that is known
    b.at.Last().Exit(10);
    CHECK(b.at.Last().held && b.notices.ongoingApp->trouble == Str::Closed && b.at.clock->Alarms() == 1);
    b.at.clock->Pass(9);
    CHECK(b.recording.Going());
    b.at.parents[11] = 1;
    b.sessions->Play(kMusic, 11);
    b.sessions->Pump();
    CHECK(!b.at.Last().held && !b.notices.ongoingApp->trouble && b.at.clock->Alarms() == 0);
    CHECK(b.at.Last().processes == std::vector<RecordedProcess>{{11}});
    b.at.clock->Pass(60);
    CHECK(b.recording.Going());
    b.sessions->Quit(11);
    b.sessions->Pump();
    b.at.Last().Exit(11);
    b.at.clock->Pass(10);
    CHECK(b.at.Last().stopped && !b.notices.ongoingApp);
    b.at.Last().End(69);
    CHECK(b.Said().title == L"已保存录音" && b.Said().text == L"1 分 9 秒" && b.at.clock->Alarms() == 0);
}

TEST(WhatAnAppLeavesBehindIsRecordedOn) {
    Bench b;
    b.at.parents[12] = 10;
    b.sessions->Play(kMusic, 12);
    b.Begin();
    CHECK(b.at.Last().processes == std::vector<RecordedProcess>{{10}});
    b.sessions->Quit(10);
    b.sessions->Pump();
    b.at.Last().Exit(10);
    CHECK(!b.at.Last().held && b.recording.Going() && !b.notices.ongoingApp->trouble);
    b.sessions->Quit(12);
    b.sessions->Pump();
    CHECK(b.at.Last().held);
}

TEST(OfAnAppThatWasSilentNothingIsLeftAndThatIsSaid) {
    Bench b;
    b.Begin();
    b.at.Last().sounded = false;
    b.at.Last().path.clear();
    b.Choose();
    b.at.Last().End(12);
    CHECK(b.Said().title == L"未录到声音" && b.Said().text.empty() && b.Said().tone == Tone::Quiet && !b.recording.Last());
    CHECK(b.recording.Said() && b.recording.Said()->title == L"未录到声音");
    // It is silent because it is muted in the volume mixer: that is seen while it goes on.
    b.Begin();
    CHECK(!b.recording.Said());
    b.sessions->MuteByHand(10, true);
    b.sessions->Pump();
    CHECK(b.notices.ongoingApp->trouble == Str::Muted);
    b.sessions->MuteByHand(10, false);
    b.sessions->Pump();
    CHECK(!b.notices.ongoingApp->trouble);
}

TEST(ARecordingThatCannotBeginSaysWhyAndLeavesNothing) {
    Bench b;
    b.Choose();
    b.at.Last().Is(Kind::Unsupported);
    CHECK(b.at.Last().stopped && !b.notices.ongoingApp && b.Said().title == L"此版本 Windows 不支持录制单个应用" && b.Said().tone == Tone::Quiet);
    b.at.Last().path.clear();
    b.at.Last().End(0);
    CHECK(b.notices.shown.size() == 1 && !b.recording.Busy() && !b.recording.Last());
}

TEST(ADiskThatIsFullEndsItAndWhatThereIsStays) {
    Bench b;
    b.Begin();
    b.at.Last().End(600, ERROR_DISK_FULL);
    CHECK(!b.notices.ongoingApp && b.Said().title == L"已保存录音" && b.Said().text == L"磁盘空间不足" && b.recording.Last()->seconds == 600);
    CHECK(b.recording.Said() && b.sessions->Subscribers() == 0);
    b.Choose();
    b.at.Last().path.clear();
    b.at.Last().Is(Kind::Recording);
    b.at.Last().End(0, ERROR_PATH_NOT_FOUND);
    CHECK(b.Said().title == L"保存失败" && b.Said().text == L"文件夹不存在" && b.recording.Last()->seconds == 600);
}

TEST(EverythingThatPlaysGoesOnWithoutADevice) {
    Bench b;
    b.recording.Begin({.everything = true}, nullptr);
    CHECK(b.at.Last().processes.empty() && b.sessions->Subscribers() == 0 && b.notices.ongoingApp->title == Str::SystemAudio && b.notices.ongoingApp->name.empty());
    CHECK(b.at.Last().name(1).starts_with(L"D:\\Recordings\\录音 系统音频 20"));
    b.at.Last().Is(Kind::Recording);
    b.at.Last().Is(Kind::NoDevice);
    CHECK(b.recording.Going() && b.notices.ongoingApp->trouble == Str::NoOutputDevices);
    b.at.Last().Is(Kind::Recording);
    CHECK(!b.notices.ongoingApp->trouble);
    b.recording.End(nullptr);
    b.at.Last().End(8);
    CHECK(b.recording.Last() && b.recording.Last()->what.empty());
    // Where there was none from the beginning, that is the answer.
    b.recording.Begin({.everything = true}, nullptr);
    b.at.Last().Is(Kind::NoDevice);
    CHECK(!b.recording.Going() && b.Said().title == L"无输出设备");
}

TEST(ARecordingThatRunsIsWholeWhenSoundHUDExits) {
    Bench b;
    b.Begin();
    const auto life = b.at.made.back();
    life->seconds = 33;
    b.at.actions = {};
    CHECK(life->stopped && life->gone && !b.notices.ongoingApp && b.notices.shown.empty() && b.at.clock->Alarms() == 0 && b.sessions->Subscribers() == 0);
    CHECK(b.recording.Last() && b.recording.Last()->seconds == 33);  // the panel has it at the next start
    b.recording.Begin({.everything = true}, nullptr);
    CHECK(b.at.made.size() == 1);
}

TEST(SomebodyWhoShowsWhatCameOfItIsToldInstead) {
    Bench b;
    int changes = 0;
    const auto watch = b.recording.Watch([&] { ++changes; });
    auto told = b.recording.Tell();
    b.Begin();
    b.Choose();
    const int before = changes;
    b.at.Last().End(5);
    CHECK(b.notices.shown.empty() && changes > before && b.recording.Last());
    told.reset();
    b.Begin();
    b.Choose();
    b.at.Last().End(5);
    CHECK(b.notices.shown.size() == 1);
}

TEST(AMemoAndAnAppRecordedAtTheSameTimeHaveALineEach) {
    const auto lasts = [] { return 45.0; };
    const ui::Ongoing memo{Str::VoiceMemo, lasts}, app{.title = Str::SystemAudio, .seconds = lasts, .name = L"music.exe"};
    ui::OngoingView view;
    const auto words = [&] {
        std::wstring all;
        for (const auto& line : view.Children()) {
            if (!line->Visible()) continue;
            for (const auto& part : line->Children())
                if (const auto* label = dynamic_cast<const ui::Label*>(part.get()); label && label->Visible()) all += label->Text() + L" ";
            all += L"|";
        }
        return all;
    };
    view.Set(memo);
    const float one = view.Measure({360, 200}).h;
    CHECK(words() == L"录音备忘 0:45 |" && one == 36);
    view.Set(ui::OngoingView::All{memo, app});
    CHECK(words() == L"录音备忘 0:45 |music.exe 0:45 |" && view.Measure({360, 200}).h > one + 20);
    view.Set(ui::OngoingView::All{std::nullopt, app});
    CHECK(words() == L"music.exe 0:45 |" && view.Measure({360, 200}).h == one);
}
