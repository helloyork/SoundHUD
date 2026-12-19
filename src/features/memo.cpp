#include "features/memo.h"

#include <utility>

#include "audio/file_recorder.h"
#include "core/log.h"
#include "core/tr.h"
#include "features/mic_test.h"
#include "ui/notice_card.h"

namespace soundhud {

namespace {

constexpr wchar_t kMemo = 0xE70B;  // QuickNote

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

}  // namespace

MakeMemoRecorder MemoToFile() {
    return [](std::function<std::wstring(int)> name, std::function<void()> changed) {
        return std::make_unique<ToFile>(std::move(name), std::move(changed));
    };
}

Memo::Memo(Services& services, std::shared_ptr<Microphone> microphone, Parts parts)
    : services_(services),
      microphone_(std::move(microphone)),
      parts_(std::move(parts)),
      recording_(services, {L"memo", ui::Going::Microphone, Str::MemoSaved, Str::CouldNotRecord, kMemo, kMicOffGlyph},
                 {.shows = [this] { return Shown(); },
                  .hopeless = [](const audio::CaptureState& state) { return Tr(WhyNoSound(state.kind)); },
                  .over = [this] {
                      microphoneWatch_.reset();
                      limit_.reset();
                  },
                  .ended = [this](const ui::Notice& said, const Recorder*) {
                      if (!recording_.Closed()) services_.notices.Show(said);
                  }},
                 parts_.now) {}

Memo::~Memo() { Close(); }

void Memo::Close() { recording_.Close(); }

void Memo::Toggle(HWND window) {
    if (recording_.Closed()) return;
    if (recording_.Busy()) return recording_.End(window);
    microphone_->WhenKnown([this, alive = std::weak_ptr<int>(alive_), window] {
        if (!alive.expired() && !recording_.Closed() && !recording_.Busy()) Begin(window);
    });
}

void Memo::Begin(HWND window) {
    if (microphone_->Now() == Microphone::State::None) return microphone_->SayIfNot(true, audio::MicOutcome::NoMicrophone, window);
    if (microphone_->Silent()) return microphone_->SayMuted(window);
    microphoneWatch_ = microphone_->Watch([this] { recording_.Show(); });
    limit_ = parts_.after(kLongest, [this] {
        Log(L"memo: that is as long as one can be");
        recording_.End(nullptr);
    });
    recording_.Begin(window, Tr(Str::MemoFile), parts_.record);
}

ui::Ongoing Memo::Shown() const {
    ui::Ongoing now{.title = Str::VoiceMemo};
    if (const auto kind = recording_.Now()->State().kind; !ComesIn(kind)) now.trouble = WhyNoSound(kind);
    else if (microphone_->Silent()) now.trouble = Str::Muted;
    return now;
}

// ---------------------------------------------------------------- the sector

namespace {

class RecordMemo : public SectorAction {
public:
    explicit RecordMemo(std::shared_ptr<Memo> memo) : memo_(std::move(memo)) {}
    ~RecordMemo() override { memo_->Close(); }  // SoundHUD exits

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

}  // namespace soundhud
