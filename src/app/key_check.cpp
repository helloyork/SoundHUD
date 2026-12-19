#include "app/key_check.h"

#include <windows.h>

#include <initializer_list>

#include "core/log.h"
#include "wheel/keys.h"

namespace soundhud {

KeyCheck::KeyCheck(Keys& keys) : keys_(keys) {
    for (const uint32_t key : std::initializer_list<uint32_t>{VK_RCONTROL, VK_LSHIFT, 'V', VK_CAPITAL})
        held_.push_back(keys_.Hold(key, [key](bool down) { Log(L"keys: %ls %ls", wheel::KeyId(key).c_str(), down ? L"down" : L"up"); }));
    TakeVolume();
    commands_ = keys_.Take({VK_F8, VK_F9}, [this](uint32_t key, bool repeat) {
        if (repeat) return;
        if (key == VK_F8) {
            Log(L"keys: ask");
            pick_ = keys_.Pick([](uint32_t picked) { Log(L"keys: picked %ls", picked ? wheel::KeyId(picked).c_str() : L"none"); });
        } else if (volume_) {
            volume_ = nullptr;
            Log(L"keys: gave back");
        } else {
            TakeVolume();
        }
    });
}

void KeyCheck::TakeVolume() {
    Log(L"keys: take");
    volume_ = keys_.Take({VK_VOLUME_UP, VK_VOLUME_DOWN, VK_VOLUME_MUTE}, [](uint32_t key, bool repeat) {
        Log(L"keys: took %ls%ls", wheel::KeyId(key).c_str(), repeat ? L" again" : L"");
    });
}

}  // namespace soundhud
