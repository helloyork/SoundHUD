// Recording straight into a file, for as long as one likes: a memo.
//
// The file is a WAV file like those of replays (wav.h), and a whole one at any moment: what its header says is in it is
// brought up to date twice a second, after the sound has been written. Should SoundHUD be ended by force, the last half
// second is missing (in the first two seconds: all there is) and nothing else is wrong. A second on the clock is a second in the file; while nothing can be recorded,
// because the device is unplugged for example, that second is silence. Holes that are there while the device wakes up do not
// click (SoftenHoles).
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "audio/capture.h"

namespace soundhud::audio {

// The file while it grows. Any one thread.
class GrowingWav {
public:
    // How bytes get into the file, as WriteFile does it; for tests.
    using Write = std::function<BOOL(HANDLE, const void*, DWORD, DWORD*)>;
    explicit GrowingWav(Write write = {});
    ~GrowingWav() { Close(); }
    GrowingWav(const GrowingWav&) = delete;
    GrowingWav& operator=(const GrowingWav&) = delete;

    // Makes a new file, under the first of `name(1)`, `name(2)` ... that nobody has yet, and the folder it is in if that is
    // not there. Others may read it meanwhile. It goes where the user may write without being elevated, whatever SoundHUD may
    // (core/as_user.h).
    DWORD Create(const std::function<std::wstring(int attempt)>& name);
    const std::wstring& Path() const { return path_; }

    // Adds sound and, with it, brings the header up to date. If not all of it can be written, the file ends with the last
    // whole frame that could and is in order. ERROR_FILE_TOO_LARGE at 4 GB, which is as much as such a file can say it has:
    // more than four hours.
    DWORD Append(const Frame* frames, size_t count);
    uint32_t Frames() const { return frames_; }

    // A file without any sound is removed, and Path is empty then.
    void Close();

    static constexpr uint32_t kMostFrames = 0xFFFF0000u / 6;

private:
    DWORD Put(uint64_t at, const uint8_t* bytes, size_t count, size_t* written);

    Write write_;
    HANDLE file_ = INVALID_HANDLE_VALUE;
    std::wstring path_;
    uint32_t frames_ = 0;
    std::vector<uint8_t> bytes_;
};

// While a device wakes up, some of what it sends is missing, and in its place there is silence of some milliseconds. Sound
// that stops dead and starts again clicks. This lets it go and come within 5 ms at each such place, and come at the beginning:
// nothing is cut off and nothing is moved. Pure.
void SoftenHoles(Frame* sound, size_t count);
// Seconds after the first sound in which that happens. Most of it is over after 0.1 s, but in one of four awakenings of a
// virtual microphone there was another hole later, the last one after 1.6 s. A file is written from then on.
constexpr double kWaking = 2;

// Up to which position of a recording a file may be written at this moment: to its end, or, where nothing has come for
// longer, up to a second ago. With `stop`, when it has been stopped at that time: up to then. Pure.
int64_t MayBeWritten(const Ring& sound, Ticks now, Ticks stop);

// Make it, and destroy it, on the UI thread. Neither waits: the file is written on a thread of its own, which is gone soon
// after the end. On the way out of the program, WaitForCapturesToEnd (capture.h) waits for it.
class FileRecorder {
public:
    // `name` gives the full path for each attempt, from 1 up (RecordingName in wav.h makes good names); it is called on that
    // thread. `changed` is called on the UI thread when the file is there, when State has changed and when it has ended;
    // it may destroy the object. If there can be no thread, it has Ended at once and nobody is told.
    FileRecorder(const CaptureSource& source, std::function<std::wstring(int attempt)> name, std::function<void()> changed = {});
    ~FileRecorder();  // as Stop
    FileRecorder(const FileRecorder&) = delete;
    FileRecorder& operator=(const FileRecorder&) = delete;

    // Ends it. The device is let go of at once. What has been recorded up to now is in the file when Ended.
    void Stop();

    const CaptureState& State() const;  // of the recording, or as it was at the end
    bool Ended() const;                 // after Stop, or because of Error
    // Why it ended by itself or never began: ERROR_DISK_FULL, ERROR_FILE_TOO_LARGE, ... What there is, is in the file.
    DWORD Error() const;
    const std::wstring& Path() const;   // empty while there is no file
    double Seconds() const;             // how much is in the file; current at any time, without a call of `changed`

    struct Job;

private:
    std::shared_ptr<Job> job_;
};

}  // namespace soundhud::audio
