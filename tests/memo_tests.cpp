// The voice memo: that it is seen for as long as it records, and what becomes of it, with a recorder made up here.
#include "features/memo.h"

#include <optional>

#include "check.h"
#include "fake_keyboard.h"
#include "fake_sessions.h"
#include "microphone_at.h"
#include "posted.h"
#include "ui/notice_card.h"

using namespace soundhud;
using Kind = audio::CaptureState::Kind;
using Tone = ui::Notice::Tone;

namespace {

struct FakeRecorder : MemoRecorder {
    struct Life {
        audio::CaptureState state;
        bool stopped = false, ended = false, gone = false;
        DWORD error = ERROR_SUCCESS;
        std::wstring path;
        double seconds = 0;
        std::function<std::wstring(int)> name;
        std::function<void()> changed;

        void Is(Kind kind) {
            state.kind = kind;
            changed();
        }
        // All of it is in the file.
        void End(double length, DWORD why = ERROR_SUCCESS) {
            ended = true;
            seconds = length;
            error = why;
            changed();
        }
    };
    explicit FakeRecorder(std::shared_ptr<Life> l) : life(std::move(l)) {}
    ~FakeRecorder() override { life->gone = true; }
    void Stop() override { life->stopped = true; }
    const audio::CaptureState& State() const override { return life->state; }
    bool Ended() const override { return life->ended; }
    DWORD Error() const override { return life->error; }
    const std::wstring& Path() const override { return life->path; }
    double Seconds() const override { return life->seconds; }
    const std::shared_ptr<Life> life;
};

struct Bench {
    const UiThread ui;
    Store settings, state;
    FakeNotices notices;
    FakeShell shell;
    FakeKeyboard keyboard;
    Services services{.settings = settings, .state = state, .notices = notices, .shell = shell, .keys = keyboard.keys};
    MicrophoneAt at{services, state};
    std::vector<std::shared_ptr<FakeRecorder::Life>> made;
    std::shared_ptr<Memo> memo;

    explicit Bench(uint32_t key = 0) {
        settings.Section(L"replay").Set(L"folder", L"D:\\Memos");
        at.Start(key);
        memo = RegisterMemo(services, at.actions, at.microphone, {[this](auto name, auto changed) {
            made.push_back(std::make_shared<FakeRecorder::Life>());
            made.back()->name = std::move(name);
            made.back()->changed = std::move(changed);
            made.back()->path = L"D:\\Memos\\Memo.wav";
            return std::make_unique<FakeRecorder>(made.back());
        }, at.Clock(), [this] { return at.clock->awake; }});
    }
    SectorAction& Sector() { return *at.actions.Find(L"memo"); }
    FakeRecorder::Life& Last() { return *made.back(); }
    // Until something has come of it.
    void Choose() {
        const size_t said = notices.shown.size();
        const bool was = memo->Recording();
        Sector().Run(nullptr);
        CHECK(HandleUntil([&] { return memo->Recording() != was || notices.shown.size() > said; }));
    }
    ui::Notice Said() const { return notices.shown.empty() ? ui::Notice{} : notices.shown.back(); }
};

}  // namespace

TEST(MemoRecordsUntilItIsSaved) {
    Bench b;
    CHECK(b.Sector().Describe(nullptr).label == L"录音备忘" && !b.Sector().Describe(nullptr).on && !b.notices.ongoing);
    b.Choose();
    CHECK(b.memo->Recording() && b.notices.ongoing && b.notices.ongoing->title == Str::VoiceMemo && !b.notices.ongoing->trouble);
    b.Last().Is(Kind::Recording);
    b.at.clock->Pass(45);
    CHECK(b.notices.ongoing->seconds() == 45 && b.notices.shown.empty());
    const wheel::Item item = b.Sector().Describe(nullptr);
    CHECK(item.on && item.label == L"保存备忘" && item.detail == L"0:45");
    const std::wstring name = b.Last().name(2);
    CHECK(name.starts_with(L"D:\\Memos\\备忘 20") && name.ends_with(L" (2).wav"));
    b.Choose();
    CHECK(b.Last().stopped && !b.notices.ongoing && !b.memo->Recording() && b.notices.shown.empty());  // not before it is in the file
    b.Sector().Run(nullptr);
    HandlePosted();
    CHECK(b.made.size() == 1 && !b.memo->Recording());  // and no other before that
    b.Last().End(45.2);
    CHECK(b.Last().gone && b.Said().title == L"已保存备忘" && b.Said().text == L"45 秒" && b.Said().tone == Tone::Plain);
    b.Choose();
    CHECK(b.made.size() == 2 && b.memo->Recording());
}

TEST(MemoOfAMutedMicrophoneDoesNotBegin) {
    Bench b;
    b.at.microphone->SetMuted(true);
    CHECK(b.at.Until(MicrophoneAt::State::Muted));
    b.Choose();
    CHECK(b.made.empty() && !b.notices.ongoing && b.Said().title == L"麦克风" && b.Said().text == L"已静音" && b.Said().tone == Tone::Off);
    // The one that would be recorded, and another that is open.
    b.at.microphone->SetMuted(false);
    b.at.mics->Add(L"desk");
    b.at.mics->ByHand(L"headset", true);
    const auto watch = b.at.microphone->Watch([] {});
    CHECK(LookUntil([&] { return b.at.microphone->Silent(); }) && b.at.Now() == MicrophoneAt::State::Open);
    b.Choose();
    CHECK(b.made.empty() && b.notices.shown.size() == 2);
}

TEST(MemoWithPushToTalkOnlyWhileTheKeyIsHeld) {
    Bench b(VK_RCONTROL);
    CHECK(b.at.Until(MicrophoneAt::State::Waiting));
    b.Choose();
    CHECK(b.made.empty() && b.Said().text == L"已静音");
    b.keyboard.Press(VK_RCONTROL);
    b.Choose();
    b.Last().Is(Kind::Recording);
    CHECK(b.memo->Recording() && !b.notices.ongoing->trouble);
    b.keyboard.Release(VK_RCONTROL);
    b.at.clock->Pass(0.3);
    CHECK(b.memo->Recording() && b.notices.ongoing->trouble == Str::Muted);
}

TEST(MemoSaysWhenTheMicrophoneIsMutedMeanwhile) {
    Bench b;
    b.Choose();
    b.Last().Is(Kind::Recording);
    b.at.microphone->SetMuted(true);
    CHECK(b.memo->Recording() && b.notices.ongoing->trouble == Str::Muted);
    b.at.microphone->SetMuted(false);
    CHECK(!b.notices.ongoing->trouble);
    // Nor does it end when the device is pulled out.
    b.Last().Is(Kind::NoDevice);
    CHECK(b.memo->Recording() && b.notices.ongoing->trouble == Str::NoMicrophone);
    b.Last().Is(Kind::Recording);
    CHECK(!b.notices.ongoing->trouble && b.notices.shown.empty());
}

TEST(MemoWithoutAMicrophoneSaysSoAndKeepsNothing) {
    const struct {
        Kind kind;
        const wchar_t* says;
    } all[] = {{Kind::NoPermission, L"无麦克风权限"}, {Kind::NoDevice, L"无麦克风"}, {Kind::InUse, L"麦克风被独占"}, {Kind::Failed, L"录制出错"}};
    for (const auto& c : all) {
        Bench b;
        wchar_t folder[MAX_PATH] = L"", file[MAX_PATH] = L"";
        GetTempPathW(MAX_PATH, folder);
        GetTempFileNameW(folder, L"mxn", 0, file);
        b.Choose();
        b.Last().path = file;
        b.Last().Is(c.kind);
        CHECK(b.Last().stopped && !b.notices.ongoing && b.Said().title == c.says && b.Said().tone == Tone::Quiet);
        b.Last().End(0.02);
        CHECK(b.notices.shown.size() == 1 && GetFileAttributesW(file) == INVALID_FILE_ATTRIBUTES);
        DeleteFileW(file);
    }
    Bench b;
    b.at.mics->Plug(L"headset", false);
    b.Choose();
    CHECK(b.made.empty() && b.Said().title == L"无麦克风");
}

TEST(MemoEndsWhenTheDiskIsFullAndKeepsWhatThereIs) {
    Bench b;
    b.Choose();
    b.Last().Is(Kind::Recording);
    b.Last().End(754, ERROR_DISK_FULL);
    CHECK(!b.memo->Recording() && !b.notices.ongoing && b.Said().title == L"已保存备忘" && b.Said().text == L"磁盘空间不足");
    // No file at all.
    b.Choose();
    b.Last().path.clear();
    b.Last().End(0, ERROR_PATH_NOT_FOUND);
    CHECK(!b.notices.ongoing && b.Said().title == L"保存失败" && b.Said().text == L"文件夹不存在" && b.Said().tone == Tone::Quiet);
}

TEST(MemoEndsAfterTwoHours) {
    Bench b;
    b.Choose();
    b.Last().Is(Kind::Recording);
    b.at.clock->Pass(2 * 60 * 60 - 1);
    CHECK(b.memo->Recording());
    b.at.clock->Pass(2);
    CHECK(b.Last().stopped && !b.memo->Recording());
    b.Last().End(7200);
    CHECK(b.Said().title == L"已保存备忘" && b.Said().text == L"2 小时");
}

TEST(MemoEndsWithSoundHUD) {
    Bench b;
    b.Choose();
    b.Last().Is(Kind::Recording);
    const auto life = b.made.back();
    b.at.Exit();
    CHECK(life->gone && !b.notices.ongoing && !b.memo->Recording() && b.at.clock->Alarms() == 0);
}

TEST(WhatStaysShowsTheTimeThatHasPassed) {
    CHECK(ui::RunningTime(0) == L"0:00" && ui::RunningTime(0.99) == L"0:00" && ui::RunningTime(45.0) == L"0:45");
    CHECK(ui::RunningTime(754.9) == L"12:34" && ui::RunningTime(3599.9999999) == L"1:00:00" && ui::RunningTime(7153) == L"1:59:13");
}
