// The sound of one app, and of nothing else, into a file for as long as one likes.
//
// Windows records a process and those it started (audio/capture.h). An app can be several of these, one after the other when
// it is started again, or at the same time: here they come together into one file. A second on the clock is a second in it.
// The file is whole at any moment, as with audio::FileRecorder, and goes on in another one when it is as long as a WAV file can be.
#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "audio/file_recorder.h"
#include "audio/programs.h"
#include "audio/ring.h"
#include "features/recording.h"

namespace soundhud {

// Several recordings as one, in step with the clock. Position 0 is where the first one begins. Any thread.
class Voices {
public:
    // This one is in it from where it begins. `id` is for Drop.
    void Add(DWORD id, std::shared_ptr<const audio::Ring> sound, audio::Ticks now);
    // And this one no longer is, from now on. What it has had until now stays.
    void Drop(DWORD id, audio::Ticks now);

    int64_t PositionAt(audio::Ticks time) const;
    // Up to where a file may be written: as far as all have come, or, where nothing has come of one for longer, up to a
    // second ago. With `stop`, when all have been stopped at that time: up to then. See audio::MayBeWritten.
    int64_t MayBeWritten(audio::Ticks now, audio::Ticks stop) const;
    // All of them together. Returns how much is lost, as Ring::Read.
    size_t Read(int64_t from, audio::Frame* out, size_t count) const;
    // For drawing, see Ring::Envelope. What was dropped is there for as long as it can still be read.
    double Envelope(audio::Ticks now, double seconds, audio::Column* out, size_t count) const;
    // Nothing before this will be read again, and nothing that lies further back than `seconds` drawn.
    void Forget(int64_t before, double seconds);

    size_t Count() const;

private:
    static constexpr int64_t kOpen = std::numeric_limits<int64_t>::max();
    struct Voice {
        DWORD id = 0;
        std::shared_ptr<const audio::Ring> sound;
        int64_t at = 0;         // where it begins
        int64_t until = kOpen;  // and where it was dropped
    };
    std::vector<Voice> All() const;
    static int64_t PositionIn(const std::vector<Voice>& all, audio::Ticks time);

    mutable std::mutex lock_;  // never held for longer than it takes to copy a few of these
    std::vector<Voice> voices_;
};

// All of that in a file, and in further ones each time one is as long as it can be. Any one thread.
class VoiceFiles {
public:
    static constexpr uint32_t kMost = audio::GrowingWav::kMostFrames;
    // `most` frames in each. The names are those of one recording: `name(2)` is where it goes on after `name(1)`.
    VoiceFiles(const Voices& voices, RecordingFileName name, uint32_t most = kMost, audio::GrowingWav::Write write = {});

    DWORD Begin();
    // Adds everything up to this position. An error is the end; what there is, is in order.
    DWORD WriteUpTo(int64_t position);
    // Closes the file. If all of it, from the beginning on, was digital silence, nothing is left.
    void End();

    const std::wstring& Path() const;  // the file it has got to; empty if there is none
    int64_t Frames() const { return at_; }  // in all of them
    bool Sounded() const { return sounded_; }
    size_t Lost() const { return lost_; }  // the disk was too slow for these

private:
    const Voices& voices_;
    const RecordingFileName name_;
    const uint32_t most_;
    const audio::GrowingWav::Write write_;
    std::optional<audio::GrowingWav> file_;
    std::vector<std::wstring> made_;
    std::vector<audio::Frame> part_;
    int64_t at_ = 0;
    bool sounded_ = false;
    size_t lost_ = 0;
};

// A process that is being recorded with those it started, and whether it has exited.
struct RecordedProcess {
    DWORD pid = 0;
    bool ended = false;
    bool operator==(const RecordedProcess&) const = default;
};

// Who is to be recorded when `now` are the processes that answer for the sound of the app, and `have` are recorded: those that
// begin, and those that end. Nobody is recorded twice: not one whose parent is recorded and so brings it along. One that has
// exited is recorded on, for what it started may go on playing, until there is another one. Pure.
struct Followed {
    std::vector<DWORD> add, drop;
};
Followed WhomToRecord(const std::vector<RecordedProcess>& have, const std::vector<DWORD>& now, audio::ProcessFacts& processes);

// UI thread only. Made up in tests.
class AppRecorder : public Recorder {
public:
    virtual std::vector<RecordedProcess> Processes() const = 0;
    virtual void Follow(const Followed& change) = 0;
    // The app has gone: the file ends here, unless it comes back, and then the time it was away is silence.
    virtual void Hold(bool hold) = 0;
    // As Voices::Envelope, now.
    virtual double Envelope(double seconds, audio::Column* out, size_t count) const = 0;
};
// Without any process: everything that plays.
using MakeAppRecorder =
    std::function<std::unique_ptr<AppRecorder>(const std::vector<DWORD>& processes, RecordingFileName name, std::function<void()> changed)>;

MakeAppRecorder AppToFile();

}  // namespace soundhud
