// The names of keys: in the settings file, and for people.
#include <windows.h>

#include <cstdio>
#include <set>
#include <string>

#include "check.h"
#include "wheel/keys.h"

using namespace wheel;

TEST(KeysHaveNamesForTheSettingsFile) {
    CHECK(ParseKey(L"rctrl") == VK_RCONTROL && ParseKey(L"capslock") == VK_CAPITAL && ParseKey(L"f13") == VK_F13 && ParseKey(L"v") == 'V');
    CHECK(ParseKey(L" Caps Lock ") == VK_CAPITAL && ParseKey(L"RCtrl") == VK_RCONTROL && ParseKey(L"F24") == VK_F24 && ParseKey(L"7") == '7');
    CHECK(ParseKey(L"num0") == VK_NUMPAD0 && ParseKey(L"volumeup") == VK_VOLUME_UP && ParseKey(L"0x87") == VK_F24);
    for (const wchar_t* none : {L"", L"none", L"ctrl", L"f0", L"f25", L"f1x", L"rctrl+v", L"0x", L"0x01", L"0x11", L"0xFF", L"0x1234", L"é", L"vv"})
        CHECK(ParseKey(none) == 0);
    CHECK(KeyId(0).empty() && KeyId(VK_RCONTROL) == L"rctrl" && KeyId('V') == L"v" && KeyId(VK_F13) == L"f13");
    // Whatever can be picked can be written down and read again, and has something to be called.
    std::set<std::wstring> ids;
    for (uint32_t vk = VK_BACK; vk < 0xFF; ++vk) {
        if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) continue;
        const bool good = ParseKey(KeyId(vk)) == vk && !KeyName(vk).empty();
        if (!good) std::printf("    key 0x%02X is written %ls and called %ls\n", vk, KeyId(vk).c_str(), KeyName(vk).c_str());
        CHECK(good);
        ids.insert(KeyId(vk));
    }
    CHECK(ids.size() == 0xFF - VK_BACK - 3);
}

TEST(KeysHaveNamesForPeople) {
    CHECK(KeyName(VK_RCONTROL) == L"Right Ctrl" && KeyName(VK_CAPITAL) == L"Caps Lock" && KeyName(VK_F13) == L"F13" && KeyName('V') == L"V");
    CHECK(KeyName(VK_NUMPAD5) == L"Num 5" && KeyName(VK_LEFT) == L"←" && KeyName(0).empty());
    CHECK(IsModifier(VK_LSHIFT) && IsModifier(VK_RMENU) && IsModifier(VK_LWIN) && !IsModifier(VK_CAPITAL) && !IsModifier('V'));
}
