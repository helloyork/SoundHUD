// Names for single keys: one for a settings file, which is the same on every computer and in every language, and one for
// people. ParseChord and FormatChord (chord.h) use the same table.
//
// Keys are Windows virtual-key codes as a low-level hook reports them, with left and right modifiers told apart
// (VK_RCONTROL, never VK_CONTROL).
#pragma once

#include <cstdint>
#include <string>

namespace wheel {

// "rctrl" -> VK_RCONTROL, "capslock", "f13", "v", "num0", "volumeup" ... Case and spaces do not matter. "0x87" is the key
// with that code, for those that have no name. 0 for anything else, and for what no keyboard sends.
uint32_t ParseKey(const std::wstring& text);

// What ParseKey reads as this key: "rctrl". Every key has one; empty for 0.
std::wstring KeyId(uint32_t vk);

// What is printed on the key, or what people call it: "Right Ctrl", "Caps Lock", "F13", "V". Where that depends on the
// keyboard, as with ; and Ö, Windows' layout of the moment says it. In English where it is a word. Empty for 0.
std::wstring KeyName(uint32_t vk);

// Whether the key is a Ctrl, Alt, Shift or Win key.
bool IsModifier(uint32_t vk);

}  // namespace wheel
