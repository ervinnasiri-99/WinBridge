/*
 * WinBridge — Minimal Zero-CRT Pure-Forwarder DLL Stub (~3 KB)
 * Used for Win10-only DLLs (dxcore, d3d12, webauthn, icu, xaudio2_9)
 * placed in bin/win10_shims/ so Win7/8.1 static PE imports never fail
 * with 0xC0000135 (STATUS_DLL_NOT_FOUND).
 * Author: Ervin (2026) | License: MIT
 */

#include <windows.h>

BOOL WINAPI WbFwdDllMain(HINSTANCE hInst, DWORD reason, LPVOID reserved) {
    (void)hInst;
    (void)reason;
    (void)reserved;
    return TRUE;
}
