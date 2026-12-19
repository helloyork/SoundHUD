// Keys as a feature uses them (Keys in features/feature.h), to be tried with real ones: tools/vm/check-keys.ps1. Exists only
// when SoundHUD is started with --check-keys, and does nothing but write down what it hears:
//
//   keys: rctrl down            right Ctrl, left Shift, V and Caps Lock are held; "up" when they are
//   keys: took volumeup         the volume keys are taken; "took volumeup again" for a repeat
//   keys: gave back             F9 gives the volume keys back, and the next time takes them: "keys: take"
//   keys: ask                   F8 asks for a key, and then
//   keys: picked f13            this was the answer; "picked none" if there was none
#pragma once

#include <vector>

#include "features/feature.h"

namespace soundhud {

class KeyCheck {
public:
    explicit KeyCheck(Keys& keys);

private:
    void TakeVolume();

    Keys& keys_;
    std::vector<Keys::Listening> held_;
    Keys::Listening commands_, volume_, pick_;
};

}  // namespace soundhud
