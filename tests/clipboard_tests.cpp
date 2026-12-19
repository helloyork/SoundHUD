#include "core/clipboard.h"

#include <windows.h>

#include <optional>
#include <string>

#include "check.h"
#include "core/reach.h"
#include "core/utf8.h"
#include "posted.h"

using namespace soundhud;

namespace {

// A file of its own in the temporary folder, gone in the end.
struct ClipboardFile {
    ClipboardFile() {
        wchar_t folder[MAX_PATH] = L"";
        GetTempPathW(MAX_PATH, folder);
        path = std::wstring(folder) + L"soundhud-clipboard-" + std::to_wstring(GetCurrentProcessId()) + L".txt";
        DeleteFileW(path.c_str());
        clipboard = FileClipboard(path);
    }
    ~ClipboardFile() { DeleteFileW(path.c_str()); }

    bool Put(const std::wstring& text) {
        std::optional<bool> answer;
        clipboard->Put(text, [&](bool put) { answer = put; });
        CHECK(!answer);  // later, always
        CHECK(HandleUntil([&] { return answer.has_value(); }));
        return answer.value_or(false);
    }
    std::optional<std::wstring> Take(size_t most) {
        bool answered = false;
        std::optional<std::wstring> text;
        clipboard->Take(most, [&](std::optional<std::wstring> there) { text = std::move(there), answered = true; });
        CHECK(!answered);
        CHECK(HandleUntil([&] { return answered; }));
        return text;
    }
    void Write(const std::string& bytes) {
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        DWORD written = 0;
        WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
        CloseHandle(file);
    }

    UiThread thread;
    std::wstring path;
    std::shared_ptr<Clipboard> clipboard;
};

}  // namespace

TEST(ClipboardInAFileGivesBackWhatWasPutThere) {
    ClipboardFile c;
    CHECK(!c.Take(100));  // there is none yet
    CHECK(c.Put(L"one"));
    CHECK(c.Take(100) == L"one");
    CHECK(c.Put(L"二 \U0001F3B5"));  // in place of it
    CHECK(c.Take(100) == L"二 \U0001F3B5" && c.Take(4) == L"二 \U0001F3B5");
    CHECK(!c.Take(3));
    CHECK(c.Put(L"") && c.Take(0) == L"");
}

TEST(ClipboardInAFileTakesNoMoreThanWanted) {
    ClipboardFile c;
    c.Write(std::string(5'000'000, 'a'));
    CHECK(!c.Take(16));
    c.Write("a\xFF\xFE");
    CHECK(!c.Take(16));
    c.Write(std::string(16, 'b'));
    CHECK(c.Take(16) == std::wstring(16, L'b') && !c.Take(15));
}

TEST(ClipboardInAFileSaysWhenItCannotBeWritten) {
    ClipboardFile c;
    const auto nowhere = FileClipboard(c.path + L"\\there\\is\\no\\such\\folder.txt");
    std::optional<bool> answer;
    nowhere->Put(L"one", [&](bool put) { answer = put; });
    CHECK(HandleUntil([&] { return answer.has_value(); }) && !*answer);
}

// That of Windows is whoever's computer this is. So only the question is asked here, and nothing of it is touched.
TEST(ClipboardOfWindowsIsNotForChecks) {
    const Reach before = CurrentReach();
    SetReach(Reach::OwnOnly);
    CHECK(!MayUseClipboard());
    SetReach(Reach::Everything);
    CHECK(MayUseClipboard());
    SetReach(before);
}

TEST(Utf8ThereAndBack) {
    CHECK(ToUtf8(L"é二") == "\xC3\xA9\xE4\xBA\x8C" && FromUtf8("\xC3\xA9\xE4\xBA\x8C") == L"é二");
    CHECK(ToUtf8(L"").empty() && FromUtf8("") == L"");
    CHECK(!FromUtf8("\xC3") && ToUtf8(std::wstring(1, static_cast<wchar_t>(0xD800))) == "\xEF\xBF\xBD");
}
