#include "wheel/keys.h"

#include <windows.h>

#include <cwchar>
#include <cwctype>

namespace wheel {

namespace {

struct Key {
    uint32_t vk;
    const wchar_t* id;
    const wchar_t* name;  // null: what the keyboard layout has on it
};

// Every key with a name of its own. Letters, digits and the F keys are worked out.
constexpr Key kKeys[] = {
    {VK_LCONTROL, L"lctrl", L"Left Ctrl"},
    {VK_RCONTROL, L"rctrl", L"Right Ctrl"},
    {VK_LMENU, L"lalt", L"Left Alt"},
    {VK_RMENU, L"ralt", L"Right Alt"},
    {VK_LSHIFT, L"lshift", L"Left Shift"},
    {VK_RSHIFT, L"rshift", L"Right Shift"},
    {VK_LWIN, L"lwin", L"Left Win"},
    {VK_RWIN, L"rwin", L"Right Win"},
    {VK_CAPITAL, L"capslock", L"Caps Lock"},
    {VK_NUMLOCK, L"numlock", L"Num Lock"},
    {VK_SCROLL, L"scrolllock", L"Scroll Lock"},
    {VK_ESCAPE, L"esc", L"Esc"},
    {VK_TAB, L"tab", L"Tab"},
    {VK_SPACE, L"space", L"Space"},
    {VK_RETURN, L"enter", L"Enter"},
    {VK_BACK, L"backspace", L"Backspace"},
    {VK_INSERT, L"insert", L"Insert"},
    {VK_DELETE, L"delete", L"Delete"},
    {VK_HOME, L"home", L"Home"},
    {VK_END, L"end", L"End"},
    {VK_PRIOR, L"pageup", L"Page Up"},
    {VK_NEXT, L"pagedown", L"Page Down"},
    {VK_LEFT, L"left", L"←"},
    {VK_UP, L"up", L"↑"},
    {VK_RIGHT, L"right", L"→"},
    {VK_DOWN, L"down", L"↓"},
    {VK_SNAPSHOT, L"printscreen", L"Print Screen"},
    {VK_PAUSE, L"pause", L"Pause"},
    {VK_APPS, L"menu", L"Menu"},
    {VK_NUMPAD0, L"num0", L"Num 0"},
    {VK_NUMPAD1, L"num1", L"Num 1"},
    {VK_NUMPAD2, L"num2", L"Num 2"},
    {VK_NUMPAD3, L"num3", L"Num 3"},
    {VK_NUMPAD4, L"num4", L"Num 4"},
    {VK_NUMPAD5, L"num5", L"Num 5"},
    {VK_NUMPAD6, L"num6", L"Num 6"},
    {VK_NUMPAD7, L"num7", L"Num 7"},
    {VK_NUMPAD8, L"num8", L"Num 8"},
    {VK_NUMPAD9, L"num9", L"Num 9"},
    {VK_MULTIPLY, L"nummultiply", L"Num *"},
    {VK_ADD, L"numadd", L"Num +"},
    {VK_SUBTRACT, L"numsubtract", L"Num -"},
    {VK_DECIMAL, L"numdecimal", L"Num ."},
    {VK_DIVIDE, L"numdivide", L"Num /"},
    {VK_VOLUME_MUTE, L"volumemute", L"Volume Mute"},
    {VK_VOLUME_DOWN, L"volumedown", L"Volume Down"},
    {VK_VOLUME_UP, L"volumeup", L"Volume Up"},
    {VK_MEDIA_NEXT_TRACK, L"medianext", L"Media Next"},
    {VK_MEDIA_PREV_TRACK, L"mediaprevious", L"Media Previous"},
    {VK_MEDIA_STOP, L"mediastop", L"Media Stop"},
    {VK_MEDIA_PLAY_PAUSE, L"mediaplaypause", L"Media Play/Pause"},
    {VK_BROWSER_BACK, L"browserback", L"Browser Back"},
    {VK_BROWSER_FORWARD, L"browserforward", L"Browser Forward"},
    {VK_BROWSER_REFRESH, L"browserrefresh", L"Browser Refresh"},
    {VK_BROWSER_STOP, L"browserstop", L"Browser Stop"},
    {VK_BROWSER_SEARCH, L"browsersearch", L"Browser Search"},
    {VK_BROWSER_FAVORITES, L"browserfavorites", L"Browser Favorites"},
    {VK_BROWSER_HOME, L"browserhome", L"Browser Home"},
    {VK_LAUNCH_MAIL, L"mail", L"Mail"},
    {VK_LAUNCH_MEDIA_SELECT, L"mediaselect", L"Media Select"},
    {VK_LAUNCH_APP1, L"app1", L"App 1"},
    {VK_LAUNCH_APP2, L"app2", L"App 2"},
    // These four have the same code wherever they are on the keyboard. The others are numbered by Windows, and what is on
    // them differs from country to country: oem1 is ; in the US, Ü in Germany.
    {VK_OEM_PLUS, L"plus", nullptr},
    {VK_OEM_MINUS, L"minus", nullptr},
    {VK_OEM_COMMA, L"comma", nullptr},
    {VK_OEM_PERIOD, L"period", nullptr},
    {VK_OEM_1, L"oem1", nullptr},
    {VK_OEM_2, L"oem2", nullptr},
    {VK_OEM_3, L"oem3", nullptr},
    {VK_OEM_4, L"oem4", nullptr},
    {VK_OEM_5, L"oem5", nullptr},
    {VK_OEM_6, L"oem6", nullptr},
    {VK_OEM_7, L"oem7", nullptr},
    {VK_OEM_8, L"oem8", nullptr},
    {VK_OEM_102, L"oem102", nullptr},
};

const Key* Find(uint32_t vk) {
    for (const Key& k : kKeys)
        if (k.vk == vk) return &k;
    return nullptr;
}

bool LetterOrDigit(uint32_t vk) {
    return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9');
}

// A low-level hook never says VK_CONTROL and its like, and the first codes are the mouse's buttons.
bool OfAKeyboard(uint32_t vk) {
    return vk >= VK_BACK && vk < 0xFF && vk != VK_SHIFT && vk != VK_CONTROL && vk != VK_MENU;
}

std::wstring Code(uint32_t vk) {
    wchar_t text[8];
    swprintf_s(text, L"0x%02X", vk);
    return text;
}

// What the layout types with the key, or calls it; empty when it has neither.
std::wstring FromTheLayout(uint32_t vk) {
    // The high bit marks an accent that waits for its letter, which is what is on the key all the same.
    if (const wchar_t typed = static_cast<wchar_t>(MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR)); typed > L' ')
        return std::wstring(1, static_cast<wchar_t>(std::towupper(typed)));
    const UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX);
    wchar_t name[64];
    const LONG where = static_cast<LONG>((scan & 0xFF) << 16 | ((scan & 0xFF00) == 0xE000 ? 1u << 24 : 0));
    return scan && GetKeyNameTextW(where, name, 64) > 0 ? name : std::wstring();
}

}  // namespace

uint32_t ParseKey(const std::wstring& text) {
    std::wstring id;
    for (const wchar_t c : text)
        if (!std::iswspace(c)) id += static_cast<wchar_t>(std::towlower(c));
    if (id.size() == 1 && id[0] < 0x80 && std::iswalnum(id[0])) return std::towupper(id[0]);
    if (id.size() >= 2 && id.size() <= 3 && id[0] == L'f' && id.find_first_not_of(L"0123456789", 1) == std::wstring::npos) {
        const int n = _wtoi(id.c_str() + 1);
        return n >= 1 && n <= 24 ? VK_F1 + n - 1 : 0;
    }
    if (id.size() == 4 && id.starts_with(L"0x") && std::iswxdigit(id[2]) && std::iswxdigit(id[3])) {
        const uint32_t vk = std::wcstoul(id.c_str(), nullptr, 16);
        return OfAKeyboard(vk) ? vk : 0;
    }
    for (const Key& k : kKeys)
        if (id == k.id) return k.vk;
    return 0;
}

std::wstring KeyId(uint32_t vk) {
    if (!vk) return {};
    if (LetterOrDigit(vk)) return std::wstring(1, static_cast<wchar_t>(std::towlower(static_cast<wchar_t>(vk))));
    if (vk >= VK_F1 && vk <= VK_F24) return L"f" + std::to_wstring(vk - VK_F1 + 1);
    const Key* k = Find(vk);
    return k ? k->id : Code(vk);
}

std::wstring KeyName(uint32_t vk) {
    if (!vk) return {};
    if (LetterOrDigit(vk)) return std::wstring(1, static_cast<wchar_t>(vk));
    if (vk >= VK_F1 && vk <= VK_F24) return L"F" + std::to_wstring(vk - VK_F1 + 1);
    if (const Key* k = Find(vk); k && k->name) return k->name;
    const std::wstring name = FromTheLayout(vk);
    return name.empty() ? Code(vk) : name;
}

bool IsModifier(uint32_t vk) {
    return (vk >= VK_LSHIFT && vk <= VK_RMENU) || vk == VK_LWIN || vk == VK_RWIN;
}

}  // namespace wheel
