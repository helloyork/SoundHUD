// By what a program is known again when it has been updated or plays on.
//
// Windows files a session's volume under the executable's full path. Many programs update themselves into a folder named
// after the version (Discord's app-1.0.9235, packages from the Store), and for Windows each of those is another program,
// which starts at 100 %. Here the numbers of versions in the names of folders do not count.
#pragma once

#include <cstdint>
#include <string>

#include "audio/sessions.h"

namespace soundhud::rules {

// The path in lower case, with a # for every version in a folder's name: "c:\...\discord\app-#\discord.exe". A version is
// at least two numbers with a dot in between. The name of the file stays as it is.
std::wstring WithoutVersions(std::wstring path);

// The executable in an identifier of Windows' ("{0.0.0.…}|\Device\HarddiskVolume3\…\x.exe%b{…}"), as above and without the
// number of the volume, which may be another one after a restart. Empty when there is none.
std::wstring ProgramIn(const std::wstring& identifier);

// Under what the volume of this session is remembered: the output device, the program that answers for it, and which of the
// sessions of that program it is. Empty for what has no volume of its own to remember: the system sounds, and a process
// whose file nobody may know.
std::wstring VolumeId(const audio::Session& session);

// A short stand-in for a long name. Two names can have the same one, though hardly two on one computer.
uint32_t HashOf(const std::wstring& text);

}  // namespace soundhud::rules
