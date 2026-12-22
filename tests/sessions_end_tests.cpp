// Waiting for the end of a process and of all it has started, with real processes: cmd, which has no window here and makes
// no sound. Each of them waits for a line that never comes, and exits when the test closes the pipe it waits at: so nothing
// depends on how fast the computer is.
#include <windows.h>

#include <functional>
#include <string>

#include "audio/sessions.h"
#include "check.h"
#include "posted.h"

using namespace soundhud::audio;

namespace {

constexpr wchar_t kWait[] = L"set /p line=";

// Runs a line of cmd, and what that starts, all with the same pipe to read from.
struct Command {
    explicit Command(std::wstring line) {
        SECURITY_ATTRIBUTES inherited{sizeof(inherited), nullptr, TRUE};
        HANDLE read = nullptr;
        CreatePipe(&read, &write, &inherited, 0);
        SetHandleInformation(write, HANDLE_FLAG_INHERIT, 0);
        const HANDLE nowhere = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherited, OPEN_EXISTING, 0, nullptr);
        STARTUPINFOW start{sizeof(start)};
        start.dwFlags = STARTF_USESTDHANDLES;
        start.hStdInput = read;
        start.hStdOutput = start.hStdError = nowhere;
        line = L"cmd.exe /d /c " + line;
        started = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &process);
        CloseHandle(read);
        CloseHandle(nowhere);
    }
    ~Command() {
        Finish();
        if (!started) return;
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    // All that still wait exit.
    void Finish() {
        if (write) CloseHandle(write);
        write = nullptr;
    }
    bool Runs() const { return WaitForSingleObject(process.hProcess, 0) == WAIT_TIMEOUT; }

    bool started = false;
    PROCESS_INFORMATION process{};
    HANDLE write = nullptr;
};

// However long a busy computer takes to start a few processes.
bool Comes(const std::function<bool()>& what) {
    for (int i = 0; i < 24; ++i)
        if (LookUntil(what)) return true;
    return false;
}

}  // namespace

TEST(TheEndOfAProcessThatHasStartedNothing) {
    UiThread ui;
    const auto sessions = OpenSessions();
    Command alone(kWait);
    CHECK(alone.started);
    int told = 0;
    const auto end = sessions->WhenAllEnd(alone.process.dwProcessId, [&] { ++told; });
    Sleep(100);
    HandlePosted();
    CHECK(told == 0 && alone.Runs());
    alone.Finish();
    CHECK(Comes([&] { return told > 0; }) && !alone.Runs());
    Sleep(20);
    HandlePosted();
    CHECK(told == 1);
}

TEST(TheEndOfAProcessComesAfterThatOfAllItHasStarted) {
    UiThread ui;
    const auto sessions = OpenSessions();
    // It starts another one and exits, and that one starts a third and exits.
    Command first(L"start \"\" /b cmd /d /c \"start \"\" /b cmd /d /c " + std::wstring(kWait) + L"\"");
    CHECK(first.started);
    bool itself = false, all = false;
    const DWORD pid = first.process.dwProcessId;
    const auto one = sessions->WhenProcessEnds(pid, [&] { itself = true; });
    const auto end = sessions->WhenAllEnd(pid, [&] { all = true; });
    CHECK(Comes([&] { return itself; }));
    Sleep(500);
    HandlePosted();
    CHECK(!all);
    first.Finish();
    CHECK(Comes([&] { return all; }));
}

TEST(NobodyWaitsForTheEndAnyMore) {
    UiThread ui;
    const auto sessions = OpenSessions();
    int told = 0;
    DWORD pid = 0;
    {
        Command some(kWait);
        pid = some.process.dwProcessId;
        for (int i = 0; i < 20; ++i) (void)sessions->WhenAllEnd(pid, [&] { ++told; });
        { const auto end = sessions->WhenAllEnd(pid, [&] { ++told; }); }
        some.Finish();
        WaitForSingleObject(some.process.hProcess, INFINITE);
        Sleep(50);
        HandlePosted();
        CHECK(told == 0);
    }
    // One that is gone before anybody asks.
    const auto end = sessions->WhenAllEnd(pid, [&] { ++told; });
    CHECK(Comes([&] { return told == 1; }));
}
