// A WAV file that grows: whole at every moment, also when the disk is full. Written to a folder of the tests' own.
#include "audio/file_recorder.h"

#include <cstring>

#include "audio/wav.h"
#include "check.h"
#include "core/as_user.h"

using namespace mixbar::audio;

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
        const mixbar::as_user::Pretend none(nullptr);  // which cannot be had: then there is no file, rather than one with more
        CHECK(file.Create(folder.Names()) == ERROR_ACCESS_DENIED && file.Path().empty());
        CHECK(GetFileAttributesW(folder.path.c_str()) == INVALID_FILE_ATTRIBUTES);
    }
    CHECK(CreateDirectoryW(folder.path.c_str(), nullptr));
    {
        const mixbar::as_user::Pretend none(nullptr);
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
