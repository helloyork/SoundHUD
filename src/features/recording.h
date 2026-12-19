// A recording into a file that goes on until somebody ends it: what the voice memo (memo.h) and the app recorder
// (app_recording.h) have in common.
//
// The file is in the folder of the replays, and its name says when it was begun. It is always seen: the notice that stays
// (ui/notice.h) is there for as long as it goes on. It ends when it is asked to, by itself when nothing more can be written,
// and when SoundHUD exits. What there is by then is kept, and it is said what came of it.
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "audio/capture.h"
#include "features/feature.h"

namespace soundhud {

// Who writes the file: audio::FileRecorder for the microphone (see there), the one in app_sound.h for apps, others in tests.
class Recorder {
public:
    virtual ~Recorder() = default;  // as Stop
    virtual void Stop() = 0;
    virtual const audio::CaptureState& State() const = 0;
    virtual bool Ended() const = 0;
    virtual DWORD Error() const = 0;
    virtual const std::wstring& Path() const = 0;
    virtual double Seconds() const = 0;
    // Whether what came was ever anything but silence. One that does not look says yes.
    virtual bool Sounded() const { return true; }
    // For the way out of the program, after Stop: waits until the file is whole. False if that took longer than `ms`.
    virtual bool WaitUntilWhole(DWORD ms) { return audio::WaitForCapturesToEnd(ms); }
};
using RecordingFileName = std::function<std::wstring(int attempt)>;
using MakeRecorder = std::function<std::unique_ptr<Recorder>(RecordingFileName name, std::function<void()> changed)>;

// UI thread only.
class Recording {
public:
    struct About {
        std::wstring log;        // what it is called in the log
        ui::Going line{};        // which of the lines that stay is its own
        Str saved{}, nothing{};  // "Memo saved", and that there is nothing in it
        wchar_t glyph = 0, unable = 0;  // of the notice that nothing came of it, and that it could not even begin
    };
    // What the owner decides.
    struct Owner {
        // What is to be seen while it goes on. For how long, and on which monitor, is filled in here.
        std::function<ui::Ongoing()> shows;
        // The recorder has news. Called before anything is done about it.
        std::function<void()> news = [] {};
        // Nothing has ever come, and this is the state: why nothing ever will. Empty while something may.
        std::function<std::wstring(const audio::CaptureState&)> hopeless;
        // It goes on no longer; the file may not be whole yet.
        std::function<void()> over = [] {};
        // What has come of it. `file` is null when nothing was kept.
        std::function<void(const ui::Notice& said, const Recorder* file)> ended;
    };
    Recording(Services& services, About about, Owner owner, std::function<double()> now);
    ~Recording();  // as Close
    Recording(const Recording&) = delete;
    Recording& operator=(const Recording&) = delete;

    bool Going() const { return recorder_ && !stopping_; }
    // From the beginning until the file is whole: no other begins meanwhile.
    bool Busy() const { return recorder_ != nullptr; }
    double Seconds() const { return Going() ? now_() - began_ : 0; }  // since it began
    Recorder* Now() const { return recorder_.get(); }                // while it is Busy

    // `what` is in the name of the file, before the date. What comes of it is said on the monitor of `window`.
    void Begin(HWND window, const std::wstring& what, const MakeRecorder& make);
    void End(HWND window);
    // What is to be seen has changed.
    void Show();

    // SoundHUD exits: ends it, and waits until it is in the file. Says nothing, but calls Owner::ended if there is a file.
    void Close();
    bool Closed() const { return closed_; }

private:
    void Changed();
    void Finish();

    Services& services_;
    const About about_;
    const Owner owner_;
    const std::function<double()> now_;
    const std::shared_ptr<int> alive_ = std::make_shared<int>();

    std::unique_ptr<Recorder> recorder_;  // from the beginning until the file is whole
    bool stopping_ = false;
    bool heard_ = false;    // it has got sound, or silence, from where it is to come from
    bool dropped_ = false;  // because it had not, and that has been said
    double began_ = 0;
    HWND window_ = nullptr;
    bool closed_ = false;
};

// Whether something is being recorded in this state, or will be in a moment.
bool ComesIn(audio::CaptureState::Kind kind);

}  // namespace soundhud
