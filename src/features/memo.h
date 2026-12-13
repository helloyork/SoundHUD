// The voice memo: the `memo` sector records the microphone into a WAV file, and choosing it again saves that.
//
// The file is in the folder of the replays, and its name says when it was begun. A recording is always seen: the notice
// that stays (ui/notice.h) is there for as long as it goes on. It ends by itself after two hours, when nothing more can
// be written, and when Mixbar exits; what there is by then is kept. While the microphone is muted there is nothing to
// record, so it does not begin then, and says so.
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>

#include "audio/capture.h"
#include "features/microphone.h"

namespace mixbar {

// Who writes the file: audio::FileRecorder, except in tests. See there.
class MemoRecorder {
public:
    virtual ~MemoRecorder() = default;
    virtual void Stop() = 0;
    virtual const audio::CaptureState& State() const = 0;
    virtual bool Ended() const = 0;
    virtual DWORD Error() const = 0;
    virtual const std::wstring& Path() const = 0;
    virtual double Seconds() const = 0;
};
using MakeMemoRecorder =
    std::function<std::unique_ptr<MemoRecorder>(std::function<std::wstring(int attempt)> name, std::function<void()> changed)>;
MakeMemoRecorder MemoToFile();

// UI thread only.
class Memo {
public:
    static constexpr double kLongest = 2 * 60 * 60;  // seconds

    struct Parts {
        MakeMemoRecorder record;
        After after;
        std::function<double()> now;  // seconds, from any fixed start
    };
    Memo(Services& services, std::shared_ptr<Microphone> microphone, Parts parts);
    ~Memo();  // as Close
    Memo(const Memo&) = delete;
    Memo& operator=(const Memo&) = delete;

    bool Recording() const { return recorder_ && !stopping_; }
    double Seconds() const;  // since it began, or 0
    // Begins one, or ends it and saves it. What comes of it is said on the monitor of `window`.
    void Toggle(HWND window);

    // Mixbar exits: ends what is going on, and waits until it is in the file.
    void Close();

private:
    void Begin(HWND window);
    void End(HWND window);
    void Changed();
    void Show();
    void Finish();
    void Drop(const std::wstring& why);

    Services& services_;
    const std::shared_ptr<Microphone> microphone_;
    const Parts parts_;
    const std::shared_ptr<int> alive_ = std::make_shared<int>();

    std::unique_ptr<MemoRecorder> recorder_;  // from the beginning until the file is whole
    bool stopping_ = false;
    bool heard_ = false;    // it has got sound from a device
    bool dropped_ = false;  // because it had not
    double began_ = 0;
    HWND window_ = nullptr;
    std::shared_ptr<void> microphoneWatch_, limit_;
    bool closed_ = false;
};

std::shared_ptr<Memo> RegisterMemo(Services& services, Actions& actions, std::shared_ptr<Microphone> microphone);
// The same with parts of one's own, for tests.
std::shared_ptr<Memo> RegisterMemo(Services& services, Actions& actions, std::shared_ptr<Microphone> microphone, Memo::Parts parts);

}  // namespace mixbar
