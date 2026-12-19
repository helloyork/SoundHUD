// The computer itself, as setup::Machine: files, the Start menu, the entry in Apps, running SoundHUDs.
#pragma once

#include <memory>

#include "setup/install.h"

namespace soundhud::setup {

// COM must be initialised on the calling thread (for the Start menu entry).
std::unique_ptr<Machine> RealMachine();

// The setup program's resources: the icon, and the soundhud.exe it carries.
inline constexpr int kIconId = 1;
inline constexpr int kSoundHUDId = 101;

}  // namespace soundhud::setup
