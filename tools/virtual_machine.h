// Whether this computer is a virtual machine, where nobody is listening or talking. The tools ask it before they do what
// would take something away from whoever sits at a real one.
#pragma once

#include <windows.h>

#include <cwchar>

inline bool OnAVirtualMachine() {
    wchar_t model[256] = {};
    DWORD size = sizeof(model);
    RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemProductName", RRF_RT_REG_SZ, nullptr, model, &size);
    for (const wchar_t* name : {L"Virtual", L"VMware", L"KVM", L"QEMU"})
        if (wcsstr(model, name)) return true;
    return false;
}
