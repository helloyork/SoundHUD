#include "audio/file_recorder.h"

#include <algorithm>
#include <atomic>

#include "audio/streams.h"
#include "audio/wav.h"
#include "core/as_user.h"
#include "core/log.h"
#include "core/ui_thread.h"

namespace soundhud::audio {

namespace {

constexpr int kAttempts = 1000;
constexpr DWORD kEveryMs = 500;
constexpr double kHeld = 30;  // seconds in memory, for a disk that has to wake up first

}  // namespace

// ---------------------------------------------------------------- the file

GrowingWav::GrowingWav(Write write) : write_(std::move(write)) {
    if (!write_) write_ = [](HANDLE file, const void* bytes, DWORD count, DWORD* written) { return WriteFile(file, bytes, count, written, nullptr); };
}

DWORD GrowingWav::Create(const std::function<std::wstring(int)>& name) {
    Close();
    path_.clear();
    frames_ = 0;
    for (int attempt = 1; attempt <= kAttempts; ++attempt) {
        const std::wstring path = name(attempt);
        if (attempt == 1)
            if (const DWORD error = as_user::MakeFolder(path.substr(0, path.find_last_of(L'\\') + 1)); error != ERROR_SUCCESS) return error;
        {
            const as_user::Scope user;  // for opening it; the rest goes through the handle
            if (!user) return GetLastError();
            // DELETE, so that a file without any sound can be removed through this handle.
            file_ = CreateFileW(path.c_str(), GENERIC_WRITE | DELETE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file_ == INVALID_HANDLE_VALUE) {
                if (const DWORD error = GetLastError(); error != ERROR_FILE_EXISTS) return error;
                continue;
            }
        }
        path_ = path;
        const auto header = WavHeader(0);
        size_t written = 0;
        const DWORD error = Put(0, header.data(), header.size(), &written);
        if (error != ERROR_SUCCESS) Close();
        return error;
    }
    return ERROR_FILE_EXISTS;
}

DWORD GrowingWav::Put(uint64_t at, const uint8_t* bytes, size_t count, size_t* written) {
    LARGE_INTEGER to;
    to.QuadPart = static_cast<LONGLONG>(at);
    *written = 0;
    if (!SetFilePointerEx(file_, to, nullptr, FILE_BEGIN)) return GetLastError();
    while (*written < count) {
        DWORD done = 0;
        const DWORD part = static_cast<DWORD>(std::min<size_t>(count - *written, 1 << 20));
        if (!write_(file_, bytes + *written, part, &done)) return GetLastError();
        *written += done;
        if (done < part) return ERROR_DISK_FULL;
    }
    return ERROR_SUCCESS;
}

DWORD GrowingWav::Append(const Frame* frames, size_t count) {
    if (file_ == INVALID_HANDLE_VALUE) return ERROR_INVALID_HANDLE;
    const size_t room = std::min<size_t>(count, kMostFrames - frames_);
    bytes_.resize(room * kWavFrameBytes);
    ToPcm24(frames, room, bytes_.data());
    size_t written = 0;
    const uint64_t end = kWavHeaderBytes + static_cast<uint64_t>(frames_) * kWavFrameBytes;
    DWORD error = Put(end, bytes_.data(), bytes_.size(), &written);
    frames_ += static_cast<uint32_t>(written / kWavFrameBytes);
    if (error != ERROR_SUCCESS) {  // part of a frame may have got in
        LARGE_INTEGER to;
        to.QuadPart = static_cast<LONGLONG>(kWavHeaderBytes + static_cast<uint64_t>(frames_) * kWavFrameBytes);
        if (SetFilePointerEx(file_, to, nullptr, FILE_BEGIN)) SetEndOfFile(file_);
    }
    // After the sound, so that the header never speaks of what is not there. It takes no more room than it has.
    const auto header = WavHeader(frames_);
    size_t ignored = 0;
    if (const DWORD last = Put(0, header.data(), header.size(), &ignored); error == ERROR_SUCCESS) error = last;
    return error == ERROR_SUCCESS && room < count ? ERROR_FILE_TOO_LARGE : error;
}

void GrowingWav::Close() {
    if (file_ == INVALID_HANDLE_VALUE) return;
    if (!frames_) {
        FILE_DISPOSITION_INFO remove{TRUE};
        SetFileInformationByHandle(file_, FileDispositionInfo, &remove, sizeof(remove));
        path_.clear();
    }
    CloseHandle(file_);
    file_ = INVALID_HANDLE_VALUE;
}

// ---------------------------------------------------------------- the recording

void SoftenHoles(Frame* sound, size_t count) {
    constexpr size_t kEdge = kRate / 200, kHole = kRate / 1000;
    const auto silent = [&](size_t i) { return sound[i] == Frame{}; };
    const auto fade = [&](size_t i, size_t from) {
        const float gain = static_cast<float>(from) / static_cast<float>(kEdge);
        sound[i] = {sound[i].left * gain, sound[i].right * gain};
    };
    size_t heard = 0;  // where the sound began that goes on at the moment
    for (size_t i = 0; i < count;) {
        size_t end = i;
        while (end < count && silent(end)) ++end;
        if (i && end - i < kHole) {  // a sample or two that happen to be nothing
            i = std::max(end, i + 1);
            continue;
        }
        for (size_t k = 0; i && k < kEdge && i - k > heard; ++k) fade(i - 1 - k, k);
        for (size_t k = 0; k < kEdge && end + k < count; ++k) fade(end + k, k);
        heard = end;
        i = end + 1;
    }
}

int64_t MayBeWritten(const Ring& sound, Ticks now, Ticks stop) {
    if (stop) return std::min(sound.EdgeAt(stop), sound.PositionAt(stop));  // the last few milliseconds have not come, and will not
    // While nothing comes, time passes all the same. But what belongs to this second may still be on its way.
    return std::max(sound.End(), sound.PositionAt(now - kSecond));
}

struct FileRecorder::Job {
    std::shared_ptr<const Ring> sound;
    std::function<std::wstring(int)> name;
    const HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::atomic<Ticks> stop = 0;  // when; 0 while it goes on
    std::atomic<uint32_t> frames = 0;

    // UI thread only.
    std::unique_ptr<Capture> capture;  // until it ends
    CaptureState last;
    std::function<void()> changed;
    std::wstring path;
    DWORD error = ERROR_SUCCESS;
    bool ended = false;

    ~Job() { CloseHandle(wake); }

    void Run(const std::shared_ptr<Job>& self) {
        GrowingWav file;
        DWORD wrong = file.Create(name);
        if (wrong == ERROR_SUCCESS) ui_thread::Post([self, where = file.Path()] {
            self->path = where;
            self->Tell();
        });
        int64_t at = 0, lost = 0;
        bool awake = false;
        constexpr int64_t kWakes = static_cast<int64_t>(kWaking * kRate);
        std::vector<Frame> part(static_cast<size_t>(std::max<int64_t>(kWakes, kRate / 2)));
        for (Ticks end = 0; wrong == ERROR_SUCCESS && !end;) {
            WaitForSingleObject(wake, kEveryMs);
            end = stop;
            const int64_t to = MayBeWritten(*sound, Now(), end);
            while (at < to && wrong == ERROR_SUCCESS) {
                size_t count = static_cast<size_t>(std::min<int64_t>(to - at, static_cast<int64_t>(part.size())));
                lost += static_cast<int64_t>(sound->Read(at, part.data(), count));
                if (!awake) {
                    // The silence before the first sound as it is. Then so much at once that the holes can be seen in it.
                    const auto first = std::find_if(part.begin(), part.begin() + static_cast<ptrdiff_t>(count), [](const Frame& f) { return f != Frame{}; });
                    if (const size_t before = static_cast<size_t>(first - part.begin())) {
                        count = before;
                    } else {
                        if (to - at < kWakes && !end) break;
                        count = std::min(count, static_cast<size_t>(kWakes));
                        SoftenHoles(part.data(), count);
                        awake = true;
                    }
                }
                wrong = file.Append(part.data(), count);
                at += static_cast<int64_t>(count);
                frames = file.Frames();
            }
        }
        file.Close();
        Log(L"recorded %.1f s to %ls (%u)%ls", static_cast<double>(file.Frames()) / kRate, file.Path().c_str(), wrong,
            lost ? Fmt(L"; the disk was too slow for %lld samples", lost).c_str() : L"");
        ui_thread::Post([self, where = file.Path(), wrong] {
            self->LetGo();
            self->path = where;
            self->error = wrong;
            self->ended = true;
            self->Tell();
        });
    }
    void Tell() {
        if (const auto call = changed) call();
    }
    void LetGo() {
        if (capture) last = capture->State();
        capture.reset();
    }
};

FileRecorder::FileRecorder(const CaptureSource& source, std::function<std::wstring(int)> name, std::function<void()> changed)
    : job_(std::make_shared<Job>()) {
    job_->name = std::move(name);
    job_->changed = std::move(changed);
    job_->capture = std::make_unique<Capture>(source, kHeld, [job = job_.get()] { job->Tell(); });
    job_->sound = job_->capture->Sound();
    if (StartSoundThread(L"SoundHUD recording to a file", false, [job = job_] { job->Run(job); })) return;
    job_->error = GetLastError();
    job_->ended = true;
    job_->LetGo();
}

FileRecorder::~FileRecorder() {
    job_->changed = nullptr;
    Stop();
}

void FileRecorder::Stop() {
    if (!job_->capture) return;
    job_->LetGo();
    job_->stop = Now();
    SetEvent(job_->wake);
}

const CaptureState& FileRecorder::State() const { return job_->capture ? job_->capture->State() : job_->last; }
bool FileRecorder::Ended() const { return job_->ended; }
DWORD FileRecorder::Error() const { return job_->error; }
const std::wstring& FileRecorder::Path() const { return job_->path; }
double FileRecorder::Seconds() const { return static_cast<double>(job_->frames) / kRate; }

}  // namespace soundhud::audio
