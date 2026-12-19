// The user's files, touched with the rights of the user's other programs.
//
// The installed SoundHUD runs elevated, for the sake of its hotkeys (core/logon_task.h). The places it reads and writes
// are the user's: the settings, the layout, the log, the recordings. Every other program of that user can change them
// without being elevated: what is in the files, what a file or a folder leads to, where the settings say recordings go,
// even which folder the user's Music is. With its own rights SoundHUD would go along with all that, and read, write or
// replace for such a program what only administrators may touch. Refusing links would neither be enough, as a path in the
// settings needs none, nor right: a Music folder may well be a junction to another drive.
//
// So each of these calls is made in a Scope: by the same user, without what being elevated adds. Windows then checks the
// access as it does for every program of the user, and a link or a path leads nowhere the user could not go alone.
//
//     const as_user::Scope user;
//     if (!user) return false;  // GetLastError says why
//     const HANDLE file = CreateFileW(...);
//
// What to know about a scope:
// - Only plain file calls belong in it: CreateFileW, MoveFileExW, CopyFileW, DeleteFileW, CreateDirectoryW, attributes.
//   Nothing that may load a DLL, no COM, no shell functions: what Windows looks up for a thread in a scope, it looks up
//   where the user's programs can put something, and a DLL from there would run with SoundHUD's full rights.
//   SHGetKnownFolderPath is called outside, and with KF_FLAG_DONT_VERIFY instead of KF_FLAG_CREATE, which would make the
//   folder with full rights wherever the user's registry says it is. MakeFolder is for that.
// - It fails closed. When there is no such token, or the thread cannot take it, the scope is false and the file is left
//   alone; whoever wanted it reports what it reports when access is denied. Never go on without it.
// - What is opened in a scope can be read and written outside: a handle keeps the rights it was opened with.
// - It reaches files on this computer only, on any drive, and nothing by way of the network (\\server\share): access is
//   denied there. A network path can lead back to this computer, where signing in anew would give the thread the full
//   rights again.
// - It is for the calling thread only. Threads and thread pool work started in it do not get it.
// - Where SoundHUD is not elevated, or the user has no lesser rights (UAC is off), it does nothing.
#pragma once

#include <windows.h>

#include <string>

namespace soundhud::as_user {

// From here to the end of the block, this thread has the rights of the user's other programs. What the thread had
// before, another scope included, comes back then. Leaves GetLastError as the calls within set it.
class Scope {
public:
    Scope();
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

    // False: the thread has the rights it had before, and the file must not be touched. GetLastError is
    // ERROR_ACCESS_DENIED.
    explicit operator bool() const { return ready_; }

private:
    bool ready_ = false, taken_ = false;
    HANDLE before_ = nullptr;
};

// Makes the folder, and those above it that are not there, in a scope. ERROR_SUCCESS also when something of that name is
// there already.
DWORD MakeFolder(const std::wstring& path);

// Whether the file is there or may be again: one on a drive that is not there at the moment may come back with it, and one
// that cannot be looked at may well be there. Opens a scope of its own, so paths from the user's files are fine.
bool MayExist(const std::wstring& path);

// The token that scopes put on the thread, made from an elevated one that is open for TOKEN_QUERY, TOKEN_DUPLICATE and
// TOKEN_ADJUST_DEFAULT: the same user in the same logon session, medium integrity, the administrators' groups only to
// deny, no privilege but the one everybody has to pass through folders, restricted, so that the network does not take it,
// and what it makes belongs to the user. Each of these is read back from the finished token. Null if one is not so;
// GetLastError says why.
HANDLE MakeToken(HANDLE elevated);

// For tests: while it lives, scopes on every thread take this token, or fail when it is null.
class Pretend {
public:
    explicit Pretend(HANDLE token);
    ~Pretend();
    Pretend(const Pretend&) = delete;
    Pretend& operator=(const Pretend&) = delete;
};

}  // namespace soundhud::as_user
