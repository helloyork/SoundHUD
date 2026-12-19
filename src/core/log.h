// Logging and the places SoundHUD keeps its files.
#pragma once

#include <string>

namespace soundhud {

// %LOCALAPPDATA%\SoundHUD, created on first use. Everything SoundHUD writes for itself lives here. It is the user's: what is in
// it is only touched in an as_user::Scope (core/as_user.h).
std::wstring DataDir();
// Uses another directory instead, so a test run has files of its own. Call before DataDir.
void SetDataDir(const std::wstring& dir);

// The log file, which is added to. One that has grown beyond `most` bytes becomes <path>.old first, in place of the
// one before. Before this, Log only goes to the debugger, and so it does when the user may not write the file.
void LogInit(const std::wstring& path, unsigned long long most = 1024 * 1024);

// A timestamped line in the log, also sent to the debugger. printf-style, wide. From any thread, and quick
// enough for the UI thread: 0.06 ms, and less than half a millisecond on a busy machine. The line is in the
// file when this returns.
void Log(const wchar_t* fmt, ...);

std::wstring Fmt(const wchar_t* fmt, ...);

// "[class "title" pid 1234 C:\path\app.exe]", for logs.
std::wstring DescribeWindow(void* hwnd);

}  // namespace soundhud
