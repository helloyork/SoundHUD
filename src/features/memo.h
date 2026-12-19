// The voice memo: the `memo` sector records the microphone into a WAV file, and choosing it again saves that.
//
// How a recording goes on, is seen and ends is in recording.h. This one also ends by itself after two hours. While the
// microphone is muted there is nothing to record, so it does not begin then, and says so.
#pragma once

#include <windows.h>

#include <functional>
#include <memory>

#include "features/microphone.h"
#include "features/recording.h"

namespace soundhud {

using MemoRecorder = Recorder;
using MakeMemoRecorder = MakeRecorder;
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

    bool Recording() const { return recording_.Going(); }
    double Seconds() const { return recording_.Seconds(); }  // since it began, or 0
    // Begins one, or ends it and saves it. What comes of it is said on the monitor of `window`.
    void Toggle(HWND window);

    // SoundHUD exits: ends what is going on, and waits until it is in the file.
    void Close();

private:
    void Begin(HWND window);
    ui::Ongoing Shown() const;

    Services& services_;
    const std::shared_ptr<Microphone> microphone_;
    const Parts parts_;
    const std::shared_ptr<int> alive_ = std::make_shared<int>();

    std::shared_ptr<void> microphoneWatch_, limit_;
    soundhud::Recording recording_;
};

std::shared_ptr<Memo> RegisterMemo(Services& services, Actions& actions, std::shared_ptr<Microphone> microphone);
// The same with parts of one's own, for tests.
std::shared_ptr<Memo> RegisterMemo(Services& services, Actions& actions, std::shared_ptr<Microphone> microphone, Memo::Parts parts);

}  // namespace soundhud
