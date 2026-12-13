#include "features/memo.h"

#include <utility>

#include "audio/file_recorder.h"
#include "audio/wav.h"
#include "core/as_user.h"
#include "core/log.h"
#include "core/tr.h"
#include "features/mic_test.h"
#include "features/replay.h"
#include "ui/notice_card.h"

namespace mixbar {

using Kind = audio::CaptureState::Kind;
using Tone = ui::Notice::Tone;

namespace {

constexpr wchar_t kMemo = 0xE70B, kSave = 0xE74E;  // QuickNote, Save
constexpr DWORD kExitWaitMs = 3000;

class ToFile : public MemoRecorder {
public:
    ToFile(std::function<std::wstring(int)> name, std::function<void()> changed)
        : recorder_({.kind = audio::CaptureSource::Kind::DefaultInput}, std::move(name), std::move(changed)) {}
    void Stop() override { recorder_.Stop(); }
    const audio::CaptureState& State() const override { return recorder_.State(); }
    bool Ended() const override { return recorder_.Ended(); }
    DWORD Error() const override { return recorder_.Error(); }
    const std::wstring& Path() const override { return recorder_.Path(); }
    double Seconds() const override { return recorder_.Seconds(); }

private:
    audio::FileRecorder recorder_;
};

bool HasSound(Kind kind) { return kind == Kind::Recording || kind == Kind::Starting; }

}  // namespace

MakeMemoRecorder MemoToFile() {
    return [](std::function<std::wstring(int)> name, std::function<void()> changed) {
        return std::make_unique<ToFile>(std::move(name), std::move(changed));
    };
}

Memo::Memo(Services& services, std::shared_ptr<Microphone> microphone, Parts parts)
    : services_(services), microphone_(std::move(microphone)), parts_(std::move(parts)) {}

Memo::~Memo() { Close(); }

void Memo::Close() {
    if (std::exchange(closed_, true)) return;
    microphoneWatch_.reset();
    limit_.reset();
    if (!recorder_) return;
    services_.notices.Stay(std::nullopt);
    recorder_.reset();
    if (!audio::WaitForCapturesToEnd(kExitWaitMs)) Log(L"memo: the last moments may be missing from the file");
}

double Memo::Seconds() const { return Recording() ? parts_.now() - began_ : 0; }

void Memo::Toggle(HWND window) {
    if (closed_ || stopping_) return;
    if (recorder_) return End(window);
    microphone_->WhenKnown([this, alive = std::weak_ptr<int>(alive_), window] {
        if (!alive.expired() && !closed_ && !recorder_) Begin(window);
    });
}

void Memo::Begin(HWND window) {
    if (microphone_->Now() == Microphone::State::None) return microphone_->SayIfNot(true, audio::MicOutcome::NoMicrophone, window);
    if (microphone_->Silent()) return microphone_->SayMuted(window);
    SYSTEMTIME at;
    GetLocalTime(&at);
    // Called on the recorder's thread.
    auto name = [chosen = services_.settings.Root()[L"replay"][L"folder"].AsString(), what = Tr(Str::MemoFile), at](int attempt) {
        const std::wstring folder = ReplayFolder(chosen, MusicFolder());
        return folder.empty() ? std::wstring() : folder + L"\\" + audio::RecordingName(what, at, attempt);
    };
    window_ = window;
    stopping_ = heard_ = dropped_ = false;
    began_ = parts_.now();
    Log(L"memo: begins");
    recorder_ = parts_.record(std::move(name), [this, alive = std::weak_ptr<int>(alive_)] {
        if (!alive.expired()) Changed();
    });
    microphoneWatch_ = microphone_->Watch([this] { Show(); });
    limit_ = parts_.after(kLongest, [this] {
        Log(L"memo: that is as long as one can be");
        End(nullptr);
    });
    Show();
    Changed();  // it may have ended at once
}

// What is seen while it records.
void Memo::Show() {
    if (!Recording()) return;
    ui::Ongoing now{.title = Str::VoiceMemo, .seconds = [this] { return Seconds(); }, .window = window_};
    if (!HasSound(recorder_->State().kind)) now.trouble = WhyNoSound(recorder_->State().kind);
    else if (microphone_->Silent()) now.trouble = Str::Muted;
    services_.notices.Stay(now);
}

void Memo::End(HWND window) {
    if (!Recording()) return;
    window_ = window;
    stopping_ = true;
    microphoneWatch_.reset();
    limit_.reset();
    services_.notices.Stay(std::nullopt);
    recorder_->Stop();
    Changed();
}

void Memo::Changed() {
    if (closed_ || !recorder_) return;
    const Kind kind = recorder_->State().kind;
    if (kind == Kind::Recording) heard_ = true;
    if (recorder_->Ended()) return Finish();
    if (stopping_) return;
    // A device that goes while it records may come back, and what is there already is worth keeping. One that has never
    // given anything is the answer.
    if (!heard_ && !HasSound(kind)) return Drop(Tr(WhyNoSound(kind)));
    Show();
}

// Nothing was recorded, and nothing is kept.
void Memo::Drop(const std::wstring& why) {
    const HWND window = window_;
    dropped_ = true;
    End(window);
    services_.notices.Show({.title = why, .glyph = kMicOffGlyph, .tone = Tone::Quiet, .window = window});
}

// All of it is in the file, or nothing more can be.
void Memo::Finish() {
    const std::unique_ptr<MemoRecorder> done = std::move(recorder_);
    const bool byItself = !std::exchange(stopping_, false);
    microphoneWatch_.reset();
    limit_.reset();
    if (byItself) services_.notices.Stay(std::nullopt);
    const DWORD error = done->Error();
    const double seconds = done->Seconds();
    Log(L"memo: %.2f s in %ls (%u)", seconds, done->Path().empty() ? L"no file" : done->Path().c_str(), error);
    if (!heard_) {
        // Silence of a microphone that was never there. This file is not a minute old, and has nobody else's name.
        if (!done->Path().empty()) {
            const as_user::Scope user;
            if (user) DeleteFileW(done->Path().c_str());
        }
        if (dropped_) return;  // and it has been said why
        const bool failed = error != ERROR_SUCCESS;
        services_.notices.Show({.title = Tr(failed ? Str::CouldNotSave : Str::CouldNotRecord), .text = failed ? WhyNotSaved(error) : L"",
                                .glyph = kMemo, .tone = Tone::Quiet, .window = window_});
        return;
    }
    ui::Notice n{.title = Tr(Str::MemoSaved), .text = ReplayLength(seconds), .glyph = kSave, .window = window_};
    if (done->Path().empty()) {
        if (error == ERROR_SUCCESS) return;  // chosen twice in a row
        n.title = Tr(Str::CouldNotSave);
        n.glyph = kMemo;
        n.tone = Tone::Quiet;
    }
    if (error != ERROR_SUCCESS) n.text = WhyNotSaved(error);
    services_.notices.Show(n);
}

// ---------------------------------------------------------------- the sector

namespace {

class RecordMemo : public SectorAction {
public:
    explicit RecordMemo(std::shared_ptr<Memo> memo) : memo_(std::move(memo)) {}
    ~RecordMemo() override { memo_->Close(); }  // Mixbar exits

    wheel::Item Describe(HWND) override {
        if (!memo_->Recording()) return {.label = Tr(Str::VoiceMemo), .glyph = kMemo};
        return {.label = Tr(Str::SaveMemo), .glyph = kMemo, .on = true, .detail = ui::RunningTime(memo_->Seconds())};
    }
    void Run(HWND foreground) override { memo_->Toggle(foreground); }

private:
    const std::shared_ptr<Memo> memo_;
};

}  // namespace

std::shared_ptr<Memo> RegisterMemo(Services& services, Actions& actions, std::shared_ptr<Microphone> microphone, Memo::Parts parts) {
    const auto memo = std::make_shared<Memo>(services, std::move(microphone), std::move(parts));
    actions.Add(L"memo", std::make_unique<RecordMemo>(memo));
    return memo;
}

std::shared_ptr<Memo> RegisterMemo(Services& services, Actions& actions, std::shared_ptr<Microphone> microphone) {
    return RegisterMemo(services, actions, std::move(microphone),
                        {MemoToFile(), WindowsAfter(), [] { return static_cast<double>(audio::Now()) / audio::kSecond; }});
}

}  // namespace mixbar
