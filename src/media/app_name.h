#pragma once

#include <string>

namespace soundhud::media {

// The name people know a program by, from its application user model id: what Start calls it; or, for a
// desktop program that Windows identifies by its file ("foobar2000.exe"), the description in that
// file, as long as it is running; or else the id without ".exe". Reads files and the shell's list of
// programs, so not for the UI thread.
std::wstring AppName(const std::wstring& id);

// Where the icon of that program is to be had, as ui::program_icons takes it: its file while it runs, if that is what
// Windows identifies it by, or else its place in Start (start::kApps), which may turn out not to exist. Not for the UI
// thread either.
std::wstring AppPath(const std::wstring& id);

}  // namespace soundhud::media
