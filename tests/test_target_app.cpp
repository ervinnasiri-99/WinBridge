/*
 * WinBridge — End-to-End Portable Injection & VM-less Strict Win7 Verification Target
 * Author: Ervin (2026) | License: MIT
 */

#include <windows.h>
#include <iostream>
#include "winbridge/wb_common.h"

static FARPROC GetLoaderFn(HMODULE h, const char* x64Name, const char* x86Name) {
    FARPROC p = GetProcAddress(h, x64Name);
    if (!p && x86Name) p = GetProcAddress(h, x86Name);
    return p;
}

int main() {
    HMODULE hLoader = GetModuleHandleW(L"wb_loader.dll");
    if (!hLoader) {
        std::cerr << "[test_target_app] FAIL: wb_loader.dll was not injected!\n";
        return 10;
    }

    typedef uint32_t (__stdcall *PFN_GetU32)(void);
    typedef void (__stdcall *PFN_GetEffVer)(const void*, WB_OS_VERSION_INFO*);
    typedef void (__stdcall *PFN_GetStats)(WB_STRICT_STATS*);

    auto pGetHost  = reinterpret_cast<PFN_GetU32>(GetLoaderFn(hLoader, "WbGetHostOs", "_WbGetHostOs@0"));
    auto pGetDelta = reinterpret_cast<PFN_GetU32>(GetLoaderFn(hLoader, "WbGetActiveDeltaMask", "_WbGetActiveDeltaMask@0"));
    auto pGetEff   = reinterpret_cast<PFN_GetEffVer>(GetLoaderFn(hLoader, "WbGetEffectiveVersion", "_WbGetEffectiveVersion@8"));
    auto pGetStrict = reinterpret_cast<PFN_GetU32>(GetLoaderFn(hLoader, "WbGetStrictLegacyMode", "_WbGetStrictLegacyMode@0"));
    auto pGetStats  = reinterpret_cast<PFN_GetStats>(GetLoaderFn(hLoader, "WbGetStrictStats", "_WbGetStrictStats@4"));

    if (!pGetHost || !pGetDelta || !pGetEff) {
        std::cerr << "[test_target_app] FAIL: Could not resolve wb_loader exports.\n";
        return 11;
    }

    uint32_t host   = pGetHost();
    uint32_t delta  = pGetDelta();
    uint32_t strict = pGetStrict ? pGetStrict() : 0;
    WB_OS_VERSION_INFO eff = {};
    pGetEff((const void*)&main, &eff);

    if (eff.major != 10 || eff.build != 19045) {
        std::cerr << "[test_target_app] FAIL: Expected spoofed 10.0.19045!\n";
        return 12;
    }

    if (strict == WB_HOST_WIN7_SP1) {
        /* Exercise live IAT hooks in VM-less Strict Win7 Mode! */
        HMODULE hDx = LoadLibraryW(L"dxcore.dll");
        if (!hDx) {
            std::cerr << "[test_target_app] FAIL: Strict Win7 LoadLibraryW(dxcore.dll) returned NULL\n";
            return 13;
        }
        FARPROC pVa2 = GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "VirtualAlloc2");
        if (!pVa2) {
            std::cerr << "[test_target_app] FAIL: Strict Win7 GetProcAddress(VirtualAlloc2) returned NULL\n";
            return 14;
        }
        WB_STRICT_STATS st = {};
        if (pGetStats) pGetStats(&st);
        std::cout << "[test_target_app] STRICT-WIN7 OK | IAT_Thunks=" << st.iat_thunks_patched
                  << " | DllRedir=" << st.dll_redirects << " | ProcRedir=" << st.proc_redirects << "\n";
        if (st.dll_redirects == 0 || st.proc_redirects == 0) {
            std::cerr << "[test_target_app] FAIL: Expected live strict redirects > 0\n";
            return 15;
        }
    } else {
        std::cout << "[test_target_app] Injected OK | Host=" << host
                  << " Delta=0x" << std::hex << delta << std::dec
                  << " | SpoofedVer=" << eff.major << "." << eff.minor << "." << eff.build << "\n";
    }
    return 0;
}
