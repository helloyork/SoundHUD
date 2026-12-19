// The sound of one app, made up here: several processes in one file, and what is left on the disk.
#include "features/app_sound.h"

#include <algorithm>
#include <cmath>

#include "audio/wav.h"
#include "check.h"
#include "recording_at.h"

using namespace soundhud;
using audio::Frame;
using audio::kRate;
using audio::kSecond;
using audio::Ring;
using audio::Ticks;

namespace {

constexpr Ticks kBegin = 1000 * kSecond;

// So many seconds of one value, from this time on, in pieces as Windows delivers them.
void Play(Ring& ring, double from, double seconds, float value) {
    const std::vector<Frame> piece(kRate / 100, Frame{value, value});
    for (int i = 0; i < std::lround(seconds * 100); ++i)
        ring.Append(kBegin + static_cast<Ticks>(from * kSecond) + i * kSecond / 100, piece.data(), piece.size(), false);
}
std::shared_ptr<Ring> Open(double at) { return std::make_shared<Ring>(30, kBegin + static_cast<Ticks>(at * kSecond)); }
Ticks At(double seconds) { return kBegin + static_cast<Ticks>(seconds * kSecond); }
int64_t Frames(double seconds) { return std::llround(seconds * kRate); }

float Heard(const Voices& voices, double at) {
    Frame f;
    voices.Read(Frames(at), &f, 1);
    return f.left;
}

struct Folder {
    std::wstring path;
    Folder() {
        wchar_t temp[MAX_PATH], name[MAX_PATH];
        GetTempPathW(MAX_PATH, temp);
        GetTempFileNameW(temp, L"mxr", 0, name);
        DeleteFileW(name);
        path = name;
    }
    ~Folder() {
        for (int i = 1; i < 10; ++i) DeleteFileW(Name(i).c_str());
        RemoveDirectoryW(path.c_str());
    }
    std::wstring Name(int attempt) const { return path + L"\\app " + std::to_wstring(attempt) + L".wav"; }
    auto Names() const {
        return [this](int attempt) { return Name(attempt); };
    }
    // Seconds of sound in it by its size, or -1 if it is not there.
    double Length(int attempt) const {
        WIN32_FILE_ATTRIBUTE_DATA about{};
        if (!GetFileAttributesExW(Name(attempt).c_str(), GetFileExInfoStandard, &about)) return -1;
        return (about.nFileSizeLow - static_cast<double>(audio::kWavHeaderBytes)) / audio::kWavFrameBytes / kRate;
    }
};

}  // namespace

TEST(ProcessesOfOneAppComeTogetherInTime) {
    Voices voices;
    const auto one = Open(0), two = Open(2);
    voices.Add(1, one, At(0));
    Play(*one, 0, 4, 0.25f);
    voices.Add(2, two, At(2));
    Play(*two, 2, 1, 0.5f);
    CHECK(Heard(voices, 1.9) == 0.25f && Heard(voices, 2.5) == 0.75f && Heard(voices, 3.5) == 0.25f);
    // Not beyond what has come of each, nor longer than a second behind the clock where nothing comes.
    CHECK(voices.MayBeWritten(At(3.1), 0) == Frames(3) && voices.MayBeWritten(At(4), 0) == Frames(3) && voices.MayBeWritten(At(4.5), 0) == Frames(3.5));
    CHECK(voices.MayBeWritten(At(9), At(4)) == Frames(4));  // all are stopped: the one that had more
    std::vector<audio::Column> wave(5);
    voices.Envelope(At(4), 5, wave.data(), wave.size());
    CHECK(wave[0] == audio::Column{} && wave[2].high.left == 0.25f && wave[3].high.left == 0.75f && wave[4].high.left == 0.25f);
}

TEST(AnAppThatIsStartedAgainGoesOnWhereTheClockIs) {
    Voices voices;
    const auto before = Open(0), after = Open(6);
    voices.Add(1, before, At(0));
    Play(*before, 0, 3, 0.25f);
    // The process is gone, and Windows goes on delivering silence for it. The clock of the sound is 10 ms ahead by now.
    Play(*before, 3, 3, 0);
    voices.Add(2, after, At(6));
    voices.Drop(1, At(6));
    Play(*after, 6, 2, 0.5f);
    Play(*before, 6, 2, 0.25f);  // would be twice what it is
    CHECK(Heard(voices, 2.9) == 0.25f && Heard(voices, 4) == 0 && Heard(voices, 6.5) == 0.5f);
    CHECK(voices.MayBeWritten(At(8), 0) == Frames(8) && voices.Count() == 2);
    voices.Forget(Frames(20), 30);
    CHECK(voices.Count() == 2);  // it can still be seen in the wave
    voices.Forget(Frames(36.1), 30);
    CHECK(voices.Count() == 1 && Heard(voices, 7) == 0.5f && voices.PositionAt(At(8)) == Frames(8));
}

TEST(NobodyIsRecordedTwice) {
    const auto plan = [](std::vector<RecordedProcess> have, std::vector<DWORD> now, std::map<DWORD, DWORD> parents) {
        FakeProcesses processes(parents);
        return WhomToRecord(have, now, processes);
    };
    const auto is = [](const Followed& f, std::vector<DWORD> add, std::vector<DWORD> drop) { return f.add == add && f.drop == drop; };
    // Nothing is new; nobody plays; a process that the recorded one started, and one that a process in between started.
    CHECK(is(plan({{10}}, {10}, {{10, 1}}), {}, {}) && is(plan({{10}}, {}, {{10, 1}}), {}, {}));
    CHECK(is(plan({{10}}, {20}, {{10, 1}, {20, 10}}), {}, {}) && is(plan({{10}}, {30}, {{10, 1}, {20, 10}, {30, 20}}), {}, {}));
    // A second one by itself is recorded as well.
    CHECK(is(plan({{10}}, {10, 20}, {{10, 1}, {20, 1}}), {20}, {}));
    // The one that started it, instead of it.
    CHECK(is(plan({{20}}, {10}, {{10, 1}, {20, 10}}), {10}, {20}));
    // It has exited: what it started plays on, or another takes its place.
    CHECK(is(plan({{10, true}}, {20}, {{20, 10}}), {}, {}) && is(plan({{10, true}}, {30}, {{30, 1}}), {30}, {10}));
    // Both: then the one it started is recorded by itself.
    CHECK(is(plan({{10, true}}, {20, 30}, {{20, 10}, {30, 1}}), {20, 30}, {10}));
}

TEST(ARecordingGoesOnInAnotherFileWhenOneIsFull) {
    const Folder folder;
    Voices voices;
    const auto sound = Open(0);
    voices.Add(1, sound, At(0));
    Play(*sound, 0, 5, 0.25f);
    VoiceFiles files(voices, folder.Names(), 2 * kRate);
    CHECK(files.Begin() == ERROR_SUCCESS && files.WriteUpTo(Frames(1.5)) == ERROR_SUCCESS && files.Path() == folder.Name(1));
    CHECK(files.WriteUpTo(Frames(5)) == ERROR_SUCCESS && files.Path() == folder.Name(3) && files.Frames() == Frames(5) && !files.Lost());
    files.End();
    CHECK(folder.Length(1) == 2 && folder.Length(2) == 2 && folder.Length(3) == 1 && files.Path() == folder.Name(3));
}

TEST(OfDigitalSilenceNoFileIsLeft) {
    const Folder folder;
    Voices voices;
    const auto sound = Open(0);
    voices.Add(1, sound, At(0));
    Play(*sound, 0, 5, 1e-9f);  // less than a file can say
    {
        VoiceFiles files(voices, folder.Names(), 2 * kRate);
        CHECK(files.Begin() == ERROR_SUCCESS && files.WriteUpTo(Frames(5)) == ERROR_SUCCESS && folder.Length(3) >= 0);
        files.End();
        CHECK(files.Path().empty() && !files.Sounded() && folder.Length(1) < 0 && folder.Length(2) < 0 && folder.Length(3) < 0);
    }
    // One sample that is not, the softest there is, and all of it stays.
    const Frame soft{1.0f / (1 << 23), 0};
    sound->Append(At(5), &soft, 1, false);
    VoiceFiles files(voices, folder.Names());
    CHECK(files.Begin() == ERROR_SUCCESS && files.WriteUpTo(Frames(5) + 1) == ERROR_SUCCESS);
    files.End();
    CHECK(files.Path() == folder.Name(1) && folder.Length(1) > 5);
}

TEST(WhatIsThereStaysInOrderWhenTheDiskIsFull) {
    const Folder folder;
    Voices voices;
    const auto sound = Open(0);
    voices.Add(1, sound, At(0));
    Play(*sound, 0, 5, 0.25f);
    int64_t room = audio::kWavHeaderBytes + Frames(3) * static_cast<int64_t>(audio::kWavFrameBytes);
    VoiceFiles files(voices, folder.Names(), VoiceFiles::kMost, [&](HANDLE file, const void* bytes, DWORD count, DWORD* done) -> BOOL {
        LARGE_INTEGER at{};
        SetFilePointerEx(file, {}, &at, FILE_CURRENT);
        if (at.QuadPart + count <= room) return WriteFile(file, bytes, count, done, nullptr);
        SetLastError(ERROR_DISK_FULL);
        return FALSE;
    });
    CHECK(files.Begin() == ERROR_SUCCESS && files.WriteUpTo(Frames(5)) == ERROR_DISK_FULL);
    files.End();
    CHECK(files.Path() == folder.Name(1) && folder.Length(1) <= 3 && folder.Length(1) > 2.4 && files.Frames() == Frames(folder.Length(1)));
}
