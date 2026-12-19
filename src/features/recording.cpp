#include "features/recording.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "audio/wav.h"
#include "core/as_user.h"
#include "core/log.h"
#include "features/replay.h"

namespace soundhud {

using Kind = audio::CaptureState::Kind;
using Tone = ui::Notice::Tone;

namespace {

constexpr wchar_t kSave = 0xE74E;  // Save
constexpr DWORD kExitWaitMs = 3000;

std::vector<Recording*>& All() {
    static std::vector<Recording*> all;
    return all;
}

}  // namespace

bool ComesIn(Kind kind) { return kind == Kind::Recording || kind == Kind::Starting; }

Recording::Recording(Services& services, About about, Owner owner, std::function<double()> now)
    : services_(services), about_(std::move(about)), owner_(std::move(owner)), now_(std::move(now)) {
    All().push_back(this);
}

Recording::~Recording() {
    Close();
    std::erase(All(), this);
}

void Recording::Close() {
    if (std::exchange(closed_, true)) return;
    const bool going = Going();
    stopping_ = true;
    if (going) owner_.over();
    if (!recorder_) return;
    if (going) services_.notices.Stay(std::nullopt, about_.line);
    // All of them end now, not each when its turn comes: Windows does not wait for long when the user signs out.
    for (const Recording* r : All())
        if (r->recorder_) r->recorder_->Stop();
    if (!recorder_->WaitUntilWhole(kExitWaitMs)) Log(L"%ls: the last moments may be missing from the file", about_.log.c_str());
    if (heard_ && recorder_->Sounded() && !recorder_->Path().empty())
        owner_.ended({.title = Tr(about_.saved), .text = ReplayLength(recorder_->Seconds()), .glyph = kSave, .window = window_}, recorder_.get());
    recorder_.reset();
}

void Recording::Begin(HWND window, const std::wstring& what, const MakeRecorder& make) {
    if (closed_ || recorder_) return;
    SYSTEMTIME at;
    GetLocalTime(&at);
    // Called on the recorder's thread.
    auto name = [chosen = services_.settings.Root()[L"replay"][L"folder"].AsString(), what, at](int attempt) {
        const std::wstring folder = ReplayFolder(chosen, MusicFolder());
        return folder.empty() ? std::wstring() : folder + L"\\" + audio::RecordingName(what, at, attempt);
    };
    window_ = window;
    stopping_ = heard_ = dropped_ = false;
    began_ = now_();
    Log(L"%ls: begins", about_.log.c_str());
    recorder_ = make(std::move(name), [this, alive = std::weak_ptr<int>(alive_)] {
        if (!alive.expired()) Changed();
    });
    Show();
    Changed();  // it may have ended at once
}

// What is seen while it records.
void Recording::Show() {
    if (!Going()) return;
    ui::Ongoing now = owner_.shows();
    now.seconds = [this] { return Seconds(); };
    now.window = window_;
    services_.notices.Stay(now, about_.line);
}

void Recording::End(HWND window) {
    if (!Going()) return;
    window_ = window;
    stopping_ = true;
    owner_.over();
    services_.notices.Stay(std::nullopt, about_.line);
    recorder_->Stop();
    Changed();
}

void Recording::Changed() {
    if (closed_ || !recorder_) return;
    const audio::CaptureState state = recorder_->State();
    if (state.kind == Kind::Recording) heard_ = true;
    if (recorder_->Ended()) return Finish();
    if (stopping_) return;
    // A device that goes while it records may come back, and what is there already is worth keeping. One that has never
    // given anything is the answer: nothing was recorded, and nothing is kept.
    if (const std::wstring why = heard_ || ComesIn(state.kind) ? std::wstring() : owner_.hopeless(state); !why.empty()) {
        const HWND window = window_;
        dropped_ = true;
        End(window);
        owner_.ended({.title = why, .glyph = about_.unable, .tone = Tone::Quiet, .window = window}, nullptr);
        return;
    }
    owner_.news();
    Show();
}

// All of it is in the file, or nothing more can be.
void Recording::Finish() {
    const std::unique_ptr<Recorder> done = std::move(recorder_);
    const bool byItself = !std::exchange(stopping_, false);
    if (byItself) {
        owner_.over();
        services_.notices.Stay(std::nullopt, about_.line);
    }
    const DWORD error = done->Error();
    const double seconds = done->Seconds();
    Log(L"%ls: %.2f s in %ls (%u)", about_.log.c_str(), seconds, done->Path().empty() ? L"no file" : done->Path().c_str(), error);
    if (!heard_ || !done->Sounded()) {
        // Silence of something that was never there. This file is not a minute old, and has nobody else's name.
        if (!done->Path().empty()) {
            const as_user::Scope user;
            if (user) DeleteFileW(done->Path().c_str());
        }
        if (dropped_) return;  // and it has been said why
        const bool failed = error != ERROR_SUCCESS;
        owner_.ended({.title = Tr(failed ? Str::CouldNotSave : about_.nothing), .text = failed ? WhyNotSaved(error) : L"",
                      .glyph = about_.glyph, .tone = Tone::Quiet, .window = window_}, nullptr);
        return;
    }
    ui::Notice n{.title = Tr(about_.saved), .text = ReplayLength(seconds), .glyph = kSave, .window = window_};
    if (done->Path().empty()) {
        if (error == ERROR_SUCCESS) return;  // chosen twice in a row
        n.title = Tr(Str::CouldNotSave);
        n.glyph = about_.glyph;
        n.tone = Tone::Quiet;
    }
    if (error != ERROR_SUCCESS) n.text = WhyNotSaved(error);
    owner_.ended(n, done->Path().empty() ? nullptr : done.get());
}

}  // namespace soundhud
