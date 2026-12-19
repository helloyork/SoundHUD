#include "features/app_sound.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <iterator>
#include <optional>
#include <utility>

#include "audio/capture.h"
#include "audio/file_recorder.h"
#include "audio/streams.h"
#include "core/as_user.h"
#include "core/log.h"
#include "core/ui_thread.h"

namespace soundhud {

using audio::CaptureState;
using audio::Column;
using audio::Frame;
using audio::kRate;
using audio::Ticks;

namespace {

constexpr DWORD kEveryMs = 500;
constexpr double kHeld = 30;  // seconds in memory, for a disk that has to wake up first, and for drawing

Frame Sum(Frame a, Frame b) { return {a.left + b.left, a.right + b.right}; }

// Whether this is anything but nought in a file of 24 bits.
bool Sounds(Frame f) { return std::max(std::abs(f.left), std::abs(f.right)) >= 0.5f / (1 << 23); }

}  // namespace

// ---------------------------------------------------------------- several as one

std::vector<Voices::Voice> Voices::All() const {
    const std::lock_guard<std::mutex> hold(lock_);
    return voices_;
}

size_t Voices::Count() const { return All().size(); }

// By one that goes on: the clocks of the sound and of the computer drift apart in hours, and each recording keeps to the sound.
int64_t Voices::PositionIn(const std::vector<Voice>& all, Ticks time) {
    const Voice* by = nullptr;
    for (const Voice& v : all)
        if (!by || by->until != kOpen) by = &v;
    return by ? by->at + by->sound->PositionAt(time) : 0;
}

int64_t Voices::PositionAt(Ticks time) const { return PositionIn(All(), time); }

void Voices::Add(DWORD id, std::shared_ptr<const audio::Ring> sound, Ticks now) {
    const std::lock_guard<std::mutex> hold(lock_);
    const int64_t at = voices_.empty() ? 0 : PositionIn(voices_, now) - sound->PositionAt(now);
    voices_.push_back({id, std::move(sound), at});
}

void Voices::Drop(DWORD id, Ticks now) {
    const std::lock_guard<std::mutex> hold(lock_);
    const int64_t at = PositionIn(voices_, now);
    for (Voice& v : voices_)
        if (v.id == id && v.until == kOpen) v.until = at;
}

int64_t Voices::MayBeWritten(Ticks now, Ticks stop) const {
    const std::vector<Voice> all = All();
    // All have been stopped, so what one of them has not got any more is not waited for.
    if (stop) {
        int64_t most = 0;
        for (const Voice& v : all) most = std::max(most, std::min(v.until, v.at + audio::MayBeWritten(*v.sound, now, stop)));
        return most;
    }
    int64_t least = kOpen;
    for (const Voice& v : all)
        if (v.until == kOpen) least = std::min(least, v.at + audio::MayBeWritten(*v.sound, now, 0));
    return least == kOpen ? 0 : least;
}

size_t Voices::Read(int64_t from, Frame* out, size_t count) const {
    std::fill(out, out + count, Frame{});
    size_t lost = 0;
    Frame part[1024];
    for (const Voice& v : All()) {
        const int64_t to = std::min(from + static_cast<int64_t>(count), v.until);
        for (int64_t at = std::max(from, v.at); at < to;) {
            const size_t n = static_cast<size_t>(std::min<int64_t>(to - at, std::size(part)));
            lost += v.sound->Read(at - v.at, part, n);
            Frame* const in = out + (at - from);
            for (size_t i = 0; i < n; ++i) in[i] = Sum(in[i], part[i]);
            at += static_cast<int64_t>(n);
        }
    }
    return lost;
}

double Voices::Envelope(Ticks now, double seconds, Column* out, size_t count) const {
    std::fill(out, out + count, Column{});
    double on = 0;
    std::vector<Column> part(count);
    bool first = true;
    for (const Voice& v : All()) {
        const double its = v.sound->Envelope(now, seconds, part.data(), count);
        if (std::exchange(first, false) || v.until == kOpen) on = its;
        // Not exactly the sum of two that play at the same time, but as high as it can get.
        for (size_t i = 0; i < count; ++i) out[i] = {Sum(out[i].low, part[i].low), Sum(out[i].high, part[i].high)};
    }
    return on;
}

void Voices::Forget(int64_t before, double seconds) {
    const std::lock_guard<std::mutex> hold(lock_);
    std::erase_if(voices_, [&](const Voice& v) { return v.until != kOpen && v.until <= before - std::llround(seconds * kRate); });
}

// ---------------------------------------------------------------- into files

VoiceFiles::VoiceFiles(const Voices& voices, RecordingFileName name, uint32_t most, audio::GrowingWav::Write write)
    : voices_(voices), name_(std::move(name)), most_(most), write_(std::move(write)), part_(kRate / 2) {}

DWORD VoiceFiles::Begin() {
    file_.emplace(write_);
    const DWORD error = file_->Create(name_);
    if (error == ERROR_SUCCESS) made_.push_back(file_->Path());
    return error;
}

DWORD VoiceFiles::WriteUpTo(int64_t position) {
    while (at_ < position) {
        if (file_->Frames() >= most_) {
            file_->Close();
            if (const DWORD error = Begin(); error != ERROR_SUCCESS) return error;
        }
        const uint32_t before = file_->Frames();
        const size_t count = static_cast<size_t>(std::min<int64_t>({position - at_, static_cast<int64_t>(part_.size()), most_ - before}));
        lost_ += voices_.Read(at_, part_.data(), count);
        sounded_ = sounded_ || std::any_of(part_.begin(), part_.begin() + static_cast<ptrdiff_t>(count), Sounds);
        const DWORD error = file_->Append(part_.data(), count);
        at_ += file_->Frames() - before;
        if (error != ERROR_SUCCESS) return error;
    }
    return ERROR_SUCCESS;
}

void VoiceFiles::End() {
    const bool open = !file_->Path().empty();
    file_->Close();  // and removes it if there is nothing in it
    if (open && file_->Path().empty()) made_.pop_back();
    if (sounded_) return;
    // They are its own, and nobody has been told of them yet.
    if (const as_user::Scope user; user)
        for (const std::wstring& path : made_) DeleteFileW(path.c_str());
    made_.clear();
}

const std::wstring& VoiceFiles::Path() const {
    static const std::wstring none;
    return made_.empty() ? none : made_.back();
}

// ---------------------------------------------------------------- whom

// Whether `of` started `pid`, or started who did, and so on.
static bool ComesFrom(audio::ProcessFacts& processes, DWORD pid, DWORD of) {
    std::optional<audio::Process> p = processes.Find(pid);
    for (int generations = 0; p && p->parent && generations < 16; ++generations) {
        const std::optional<audio::Process> parent = processes.Find(p->parent);
        if (parent && p->start && parent->start && p->start < parent->start) return false;  // the parent is gone and its id was reused
        if (p->parent == of) return true;
        p = parent;
    }
    return false;
}

Followed WhomToRecord(const std::vector<RecordedProcess>& have, const std::vector<DWORD>& now, audio::ProcessFacts& processes) {
    const auto brought = [&](DWORD pid, const std::vector<DWORD>& by) {
        return std::ranges::any_of(by, [&](DWORD of) { return pid == of || ComesFrom(processes, pid, of); });
    };
    std::vector<DWORD> all, living;
    for (const RecordedProcess& h : have) {
        all.push_back(h.pid);
        if (!h.ended) living.push_back(h.pid);
    }
    if (std::ranges::all_of(now, [&](DWORD pid) { return brought(pid, all); })) return {};
    // There is another one. From now on it and those that live are the app, and whatever else plays is in `now` by itself.
    Followed change;
    for (const DWORD pid : now) {
        if (brought(pid, living)) continue;
        std::erase_if(living, [&](DWORD other) { return ComesFrom(processes, other, pid); });
        living.push_back(pid);
    }
    for (const DWORD pid : living)
        if (std::ranges::find(all, pid) == all.end()) change.add.push_back(pid);
    for (const DWORD pid : all)
        if (std::ranges::find(living, pid) == living.end()) change.drop.push_back(pid);
    return change;
}

// ---------------------------------------------------------------- the file

namespace {

struct Job {
    static constexpr int64_t kNowhere = std::numeric_limits<int64_t>::max();

    Job(RecordingFileName n, std::function<void()> c) : name(std::move(n)), changed(std::move(c)) {}
    ~Job() {
        CloseHandle(wake);
        CloseHandle(whole);
    }

    const RecordingFileName name;
    const HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    const HANDLE whole = CreateEventW(nullptr, TRUE, FALSE, nullptr);  // the thread is done with the file
    Voices voices;
    std::atomic<Ticks> stop = 0;             // when; 0 while it goes on
    std::atomic<int64_t> hold = kNowhere;    // it does not go on from here
    std::atomic<int64_t> frames = 0;         // in all files
    std::atomic<bool> sounded = false;

    // UI thread only.
    struct Source {
        DWORD pid = 0;
        std::unique_ptr<audio::Capture> capture;
    };
    std::vector<Source> sources;  // until it ends
    CaptureState last;
    std::function<void()> changed;
    std::wstring path;
    DWORD error = ERROR_SUCCESS;
    bool ended = false;

    void Run(const std::shared_ptr<Job>& self) {
        VoiceFiles files(voices, name);
        std::wstring told;
        DWORD wrong = files.Begin();
        for (Ticks end = 0; wrong == ERROR_SUCCESS && !end;) {
            if (files.Path() != told) {
                told = files.Path();
                ui_thread::Post([self, told] {
                    self->path = told;
                    self->Tell();
                });
            }
            WaitForSingleObject(wake, kEveryMs);
            end = stop;
            wrong = files.WriteUpTo(std::min<int64_t>(voices.MayBeWritten(audio::Now(), end), hold));
            frames = files.Frames();
            sounded = files.Sounded();
            voices.Forget(files.Frames(), kHeld);
        }
        files.End();
        Log(L"recorded %.1f s to %ls (%u)%ls", static_cast<double>(files.Frames()) / kRate, files.Path().empty() ? L"no file" : files.Path().c_str(),
            wrong, files.Lost() ? Fmt(L"; the disk was too slow for %zu samples", files.Lost()).c_str() : L"");
        SetEvent(whole);
        ui_thread::Post([self, kept = files.Path(), wrong] {
            self->LetGo();
            self->path = kept;
            self->error = wrong;
            self->ended = true;
            self->Tell();
        });
    }

    void Tell() {
        if (const auto call = changed) call();
    }
    CaptureState State() const {
        if (sources.empty()) return last;
        // What is the matter with one is not worth a word while another is recorded.
        const CaptureState* state = &sources.front().capture->State();
        for (const Source& s : sources)
            if (s.capture->State().kind == CaptureState::Kind::Recording) state = &s.capture->State();
        return *state;
    }
    void LetGo() {
        if (sources.empty()) return;
        last = State();
        sources.clear();
    }
    void Add(const audio::CaptureSource& source) {
        auto capture = std::make_unique<audio::Capture>(source, kHeld, [this] { Tell(); });
        voices.Add(source.pid, capture->Sound(), audio::Now());
        sources.push_back({source.pid, std::move(capture)});
    }
};

class ToFile : public AppRecorder {
public:
    ToFile(const std::vector<DWORD>& processes, RecordingFileName name, std::function<void()> changed)
        : job_(std::make_shared<Job>(std::move(name), std::move(changed))) {
        if (processes.empty()) job_->Add({audio::CaptureSource::Kind::DefaultOutput});
        for (const DWORD pid : processes) job_->Add({audio::CaptureSource::Kind::Program, {}, pid});
        if (audio::StartSoundThread(L"SoundHUD recording an app", false, [job = job_] { job->Run(job); })) return;
        job_->error = GetLastError();
        job_->ended = true;
        job_->LetGo();
        SetEvent(job_->whole);
    }
    ~ToFile() override {
        job_->changed = nullptr;
        Stop();
    }
    void Stop() override {
        if (job_->sources.empty()) return;
        job_->LetGo();
        job_->stop = audio::Now();
        SetEvent(job_->wake);
    }
    const CaptureState& State() const override { return state_ = job_->State(); }
    bool Ended() const override { return job_->ended; }
    DWORD Error() const override { return job_->error; }
    const std::wstring& Path() const override { return job_->path; }
    double Seconds() const override { return static_cast<double>(job_->frames) / kRate; }
    bool Sounded() const override { return job_->sounded; }
    bool WaitUntilWhole(DWORD ms) override { return WaitForSingleObject(job_->whole, ms) == WAIT_OBJECT_0; }

    std::vector<RecordedProcess> Processes() const override {
        std::vector<RecordedProcess> all;
        for (const Job::Source& s : job_->sources)
            if (s.pid) all.push_back({s.pid, s.capture->State().ended});
        return all;
    }
    void Follow(const Followed& change) override {
        if (job_->sources.empty()) return;  // it has ended
        // Those that come first, for they take their place in time from those that are there.
        for (const DWORD pid : change.add) job_->Add({audio::CaptureSource::Kind::Program, {}, pid});
        for (const DWORD pid : change.drop) job_->voices.Drop(pid, audio::Now());
        std::erase_if(job_->sources, [&](const Job::Source& s) { return std::ranges::find(change.drop, s.pid) != change.drop.end(); });
    }
    void Hold(bool hold) override { job_->hold = hold ? job_->voices.PositionAt(audio::Now()) : Job::kNowhere; }
    double Envelope(double seconds, Column* out, size_t count) const override {
        return job_->voices.Envelope(audio::Now(), seconds, out, count);
    }

private:
    const std::shared_ptr<Job> job_;
    mutable CaptureState state_;
};

}  // namespace

MakeAppRecorder AppToFile() {
    return [](const std::vector<DWORD>& processes, RecordingFileName name, std::function<void()> changed) {
        return std::make_unique<ToFile>(processes, std::move(name), std::move(changed));
    };
}

}  // namespace soundhud
