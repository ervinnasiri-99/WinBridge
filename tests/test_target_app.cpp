/*
 * WinBridge — End-to-End Portable Injection Verification Target
 * Author: Ervin (2026) | License: MIT
 */

#include <windows.h>
#include <iostream>
#include "winbridge/wb_common.h"

int main() {
    HMODULE hLoader = GetModuleHandleW(L"wb_loader.dll");
    if (!hLoader) {
        std::cerr << "[test_target_app] FAIL: wb_loader.dll was not injected!\n";
        return 10;
    }

    typedef uint32_t (__stdcall *PFN_GetU32)(void);
    typedef void (__stdcall *PFN_GetEffVer)(const void*, WB_OS_VERSION_INFO*);

    auto pGetHost  = reinterpret_cast<PFN_GetU32>(GetProcAddress(hLoader, "WbGetHostOs"));
    auto pGetDelta = reinterpret_cast<PFN_GetU32>(GetProcAddress(hLoader, "WbGetActiveDeltaMask"));
    auto pGetEff   = reinterpret_cast<PFN_GetEffVer>(GetProcAddress(hLoader, "WbGetEffectiveVersion"));

    /* On x86, __declspec(dllexport) __stdcall exports decorated names too if no .def is used; check both! */
    if (!pGetHost)  pGetHost  = reinterpret_cast<PFN_GetU32>(GetProcAddress(hLoader, "_WbGetHostOs@0"));
    if (!pGetDelta) pGetDelta = reinterpret_cast<PFN_GetU32>(GetProcAddress(hLoader, "_WbGetActiveDeltaMask@0"));
    if (!pGetEff)   pGetEff   = reinterpret_cast<PFN_GetEffVer>(GetProcAddress(hLoader, "_WbGetEffectiveVersion@8"));

    if (!pGetHost || !pGetDelta || !pGetEff) {
        std::cerr << "[test_target_app] FAIL: Could not resolve wb_loader exports.\n";
        return 11;
    }

    uint32_t host  = pGetHost();
    uint32_t delta = pGetDelta();
    WB_OS_VERSION_INFO eff = {};
    pGetEff((const void*)&main, &eff);

    std::cout << "[test_target_app] Injected OK | Host=" << host
              << " Delta=0x" << std::hex << delta << std::dec
              << " | SpoofedVer=" << eff.major << "." << eff.minor << "." << eff.build << "\n";

    if (eff.major != 10 || eff.build != 19045) {
        std::cerr << "[test_target_app] FAIL: Expected spoofed 10.0.19045!\n";
        return 12;
    }
    return 0;
}
