// A WAV file that grows: whole at every moment, also when the disk is full. Written to a folder of the tests' own.
#include "audio/file_recorder.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "audio/wav.h"
#include "check.h"
#include "core/as_user.h"

using namespace soundhud::audio;

namespace {

struct Folder {
    std::wstring path;
    Folder() {
        wchar_t temp[MAX_PATH], name[MAX_PATH];
        GetTempPathW(MAX_PATH, temp);
        GetTempFileNameW(temp, L"mix", 0, name);
        DeleteFileW(name);
        path = name;
    }
    ~Folder() {
        for (int i = 1; i < 10; ++i) DeleteFileW(Name(i).c_str());
        RemoveDirectoryW(path.c_str());
    }
    std::wstring Name(int attempt) const { return path + L"\\memo " + std::to_wstring(attempt) + L".wav"; }
    auto Names() const {
        return [this](int attempt) { return Name(attempt); };
    }
};

std::vector<uint8_t> Contents(const std::wstring& path) {
    std::vector<uint8_t> bytes;
    // As a player would open it while it is being written.
    const HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return bytes;
    bytes.resize(GetFileSize(h, nullptr));
    DWORD n = 0;
    if (!ReadFile(h, bytes.data(), static_cast<DWORD>(bytes.size()), &n, nullptr)) bytes.clear();
    CloseHandle(h);
    return bytes;
}

// Whether the header speaks of exactly these frames, and they are there: each is its own number.
bool Holds(const std::vector<uint8_t>& bytes, uint32_t frames) {
    const auto header = WavHeader(frames);
    if (bytes.size() < header.size() + frames * kWavFrameBytes || std::memcmp(bytes.data(), header.data(), header.size())) return false;
    for (uint32_t i = 0; i < frames; ++i) {
        const uint8_t* b = &bytes[header.size() + i * kWavFrameBytes];
        if ((b[0] | b[1] << 8 | b[2] << 16) != static_cast<int>(i)) return false;
    }
    return true;
}

std::vector<Frame> Numbered(uint32_t from, uint32_t count) {
    std::vector<Frame> frames(count);
    for (uint32_t i = 0; i < count; ++i) frames[i] = {static_cast<float>(from + i) / 8388608, 0};
    return frames;
}

}  // namespace

TEST(AGrowingFileIsWholeAtEveryMoment) {
    const Folder folder;
    GrowingWav file;
    CHECK(file.Create(folder.Names()) == ERROR_SUCCESS && file.Path() == folder.Name(1));
    CHECK(Holds(Contents(folder.Name(1)), 0));
    uint32_t at = 0;
    for (const uint32_t count : {480u, 1u, 24000u, 0u, 7777u}) {
        CHECK(file.Append(Numbered(at, count).data(), count) == ERROR_SUCCESS);
        at += count;
        const std::vector<uint8_t> bytes = Contents(folder.Name(1));
        CHECK(file.Frames() == at && Holds(bytes, at) && bytes.size() == kWavHeaderBytes + at * kWavFrameBytes);
    }
    file.Close();
    CHECK(Holds(Contents(folder.Name(1)), at) && file.Path() == folder.Name(1) && file.Frames() == at);
    CHECK(file.Append(Numbered(0, 1).data(), 1) != ERROR_SUCCESS);
}

TEST(AGrowingFileTakesNobodysPlace) {
    const Folder folder;
    GrowingWav first, second;
    CHECK(first.Create(folder.Names()) == ERROR_SUCCESS && first.Append(Numbered(0, 10).data(), 10) == ERROR_SUCCESS);
    CHECK(second.Create(folder.Names()) == ERROR_SUCCESS && second.Path() == folder.Name(2));
    second.Close();  // nothing was recorded: no file is left
    CHECK(second.Path().empty() && GetFileAttributesW(folder.Name(2).c_str()) == INVALID_FILE_ATTRIBUTES);
    CHECK(Holds(Contents(folder.Name(1)), 10));
    GrowingWav inside;  // a folder that is a file
    CHECK(inside.Create([&](int) { return folder.Name(1) + L"\\x.wav"; }) != ERROR_SUCCESS && inside.Path().empty());
}

TEST(AGrowingFileIsMadeWithTheRightsOfTheUserOnly) {
    const Folder folder;
    GrowingWav file;
    {
        const soundhud::as_user::Pretend none(nullptr);  // which cannot be had: then there is no file, rather than one with more
        CHECK(file.Create(folder.Names()) == ERROR_ACCESS_DENIED && file.Path().empty());
        CHECK(GetFileAttributesW(folder.path.c_str()) == INVALID_FILE_ATTRIBUTES);
    }
    CHECK(CreateDirectoryW(folder.path.c_str(), nullptr));
    {
        const soundhud::as_user::Pretend none(nullptr);
        CHECK(file.Create(folder.Names()) == ERROR_ACCESS_DENIED && GetFileAttributesW(folder.Name(1).c_str()) == INVALID_FILE_ATTRIBUTES);
    }
    CHECK(file.Create(folder.Names()) == ERROR_SUCCESS);
}

TEST(AGrowingFileEndsInOrderWhenTheDiskIsFull) {
    for (const bool says : {true, false}) {  // Windows fails the call, or writes less than it was asked to
        const Folder folder;
        DWORD left = static_cast<DWORD>(kWavHeaderBytes + 1000 * kWavFrameBytes + 4);
        GrowingWav file([&](HANDLE h, const void* bytes, DWORD count, DWORD* written) -> BOOL {
            LARGE_INTEGER at{}, size{};
            SetFilePointerEx(h, {}, &at, FILE_CURRENT);
            GetFileSizeEx(h, &size);
            const DWORD there = static_cast<DWORD>(size.QuadPart - at.QuadPart);  // what is written over takes no room
            const DWORD can = std::min(count, there + left);
            if (can < count && says) {
                SetLastError(ERROR_DISK_FULL);
                return FALSE;
            }
            left -= can > there ? can - there : 0;
            return WriteFile(h, bytes, can, written, nullptr);
        });
        CHECK(file.Create(folder.Names()) == ERROR_SUCCESS);
        CHECK(file.Append(Numbered(0, 600).data(), 600) == ERROR_SUCCESS);
        CHECK(file.Append(Numbered(600, 600).data(), 600) == ERROR_DISK_FULL);
        const uint32_t kept = file.Frames();
        CHECK(kept == (says ? 600u : 1000u));
        file.Close();
        const std::vector<uint8_t> bytes = Contents(folder.Name(1));
        CHECK(Holds(bytes, kept) && bytes.size() == kWavHeaderBytes + kept * kWavFrameBytes);
    }
}

TEST(AGrowingFileIsNeverLongerThanItCanSay) {
    const uint64_t bytes = kWavHeaderBytes + static_cast<uint64_t>(GrowingWav::kMostFrames) * kWavFrameBytes;
    CHECK(bytes < 0xFFFFFFFFull && GrowingWav::kMostFrames / kRate > 4 * 3600);
    const auto header = WavHeader(GrowingWav::kMostFrames);
    uint32_t riff = 0, data = 0;
    std::memcpy(&riff, &header[4], 4);
    std::memcpy(&data, &header[kWavHeaderBytes - 4], 4);
    CHECK(riff == bytes - 8 && data == bytes - kWavHeaderBytes);
}

TEST(HolesInARecordingDoNotClick) {
    // A tone with what a microphone does when it wakes up: 23 ms of sound, 9 ms of nothing, and it goes on.
    std::vector<Frame> tone(kRate / 5);
    for (size_t i = 0; i < tone.size(); ++i) tone[i].left = tone[i].right = 0.5f * std::cos(static_cast<float>(i) * 2 * 3.14159265f * 1000 / kRate);
    std::vector<Frame> holed = tone;
    const size_t from = 23 * 48, to = 32 * 48, edge = 5 * 48;
    std::fill(holed.begin() + from, holed.begin() + to, Frame{});
    const auto steepest = [](const std::vector<Frame>& s) {
        float most = std::fabs(s[0].left);
        for (size_t i = 1; i < s.size(); ++i) most = std::max(most, std::fabs(s[i].left - s[i - 1].left));
        return most;
    };
    CHECK(steepest(holed) > 0.4f);
    std::vector<Frame> soft = holed;
    SoftenHoles(soft.data(), soft.size());
    CHECK(steepest(soft) < 0.07f);  // as steep as the tone itself
    // Everything else is what it was: no word is cut off.
    CHECK(std::equal(soft.begin() + edge, soft.begin() + from - edge, tone.begin() + edge));
    CHECK(std::equal(soft.begin() + to + edge, soft.end(), tone.begin() + to + edge));
    CHECK(std::fabs(soft[edge / 2].left - tone[edge / 2].left / 2) < 0.01f);

    // Sound that passes through zero has no holes, and silence stays what it is.
    std::vector<Frame> zeros(1000, Frame{0.25f, 0.25f});
    for (size_t i = 300; i < 1000; i += 100) zeros[i] = {};
    const std::vector<Frame> same = zeros;
    SoftenHoles(zeros.data(), zeros.size());
    CHECK(std::equal(zeros.begin() + edge, zeros.end(), same.begin() + edge) && zeros[0] == Frame{});
    std::vector<Frame> nothing(1000);
    SoftenHoles(nothing.data(), nothing.size());
    CHECK(nothing == std::vector<Frame>(1000));
    SoftenHoles(nullptr, 0);
    // Two holes so close to each other that the sound in between is all edge; and one at the end.
    std::vector<Frame> close(1000, Frame{0.5f, 0.5f});
    std::fill(close.begin() + 400, close.begin() + 500, Frame{});
    std::fill(close.begin() + 600, close.begin() + 700, Frame{});
    std::fill(close.begin() + 900, close.end(), Frame{});
    SoftenHoles(close.data(), close.size());
    CHECK(steepest(close) < 0.01f);
}

TEST(AFileIsWrittenUpToWhatHasCome) {
    const Ticks start = 100 * kSecond;
    Ring sound(10, start);
    const std::vector<Frame> piece(480, Frame{0.5f, 0.5f});
    for (int i = 0; i < 200; ++i) sound.Append(start + i * kSecond / 100, piece.data(), piece.size(), false);
    const int64_t end = 2 * kRate;
    CHECK(MayBeWritten(sound, start + 2 * kSecond, 0) == end);
    CHECK(MayBeWritten(sound, start + 2 * kSecond + kSecond / 2, 0) == end);  // some may only be late
    CHECK(MayBeWritten(sound, start + 5 * kSecond, 0) == 4 * kRate);          // the device has gone: silence
    // Stopped: not the last few milliseconds that have not come, but silence if it has been gone for longer.
    CHECK(MayBeWritten(sound, start + 3 * kSecond, start + 2 * kSecond + kSecond / 50) == end);
    CHECK(MayBeWritten(sound, start + 3 * kSecond, start + 2 * kSecond - kSecond / 100) == end - 480);
    CHECK(MayBeWritten(sound, start + 9 * kSecond, start + 6 * kSecond) == 6 * kRate);
}
