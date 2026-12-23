/*
 * WinBridge — Lightweight Runtime Hook & Safe IAT Engine (x64 & x86)
 * Author: Ervin (2026) | License: MIT
 */

#include "wb_loader_internal.h"

typedef LONG (__stdcall *PFN_NtProtectVirtualMemory)(
    HANDLE ProcessHandle,
    PVOID* BaseAddress,
    PSIZE_T RegionSize,
    ULONG NewProtect,
    PULONG OldProtect
);

static int WbStrICmpA(const char* a, const char* b) {
    while (*a && *b) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b + 32) : *b;
        if (ca != cb) return (unsigned char)ca - (unsigned char)cb;
        ++a; ++b;
    }
    char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
    char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b + 32) : *b;
    return (unsigned char)ca - (unsigned char)cb;
}

int WbHookPatchIat(HMODULE targetModule, const char* importDll, const char* funcName, void* replacement, void** outOriginal) {
    if (!targetModule || !importDll || !funcName || !replacement) return 0;

    PFN_NtProtectVirtualMemory pNtProtect = (PFN_NtProtectVirtualMemory)WbGetNtdllProc("NtProtectVirtualMemory");
    if (!pNtProtect) return 0;

    BYTE* base = (BYTE*)targetModule;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;

    DWORD impRva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!impRva) return 0;

    IMAGE_IMPORT_DESCRIPTOR* desc = (IMAGE_IMPORT_DESCRIPTOR*)(base + impRva);
    for (; desc->Name != 0; ++desc) {
        const char* curDll = (const char*)(base + desc->Name);
        if (WbStrICmpA(curDll, importDll) != 0) continue;

        IMAGE_THUNK_DATA* origThunk = (IMAGE_THUNK_DATA*)(base + (desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk));
        IMAGE_THUNK_DATA* iatThunk  = (IMAGE_THUNK_DATA*)(base + desc->FirstThunk);

        for (; origThunk->u1.AddressOfData != 0; ++origThunk, ++iatThunk) {
            if (IMAGE_SNAP_BY_ORDINAL(origThunk->u1.Ordinal)) continue;
            IMAGE_IMPORT_BY_NAME* ibn = (IMAGE_IMPORT_BY_NAME*)(base + origThunk->u1.AddressOfData);
            if (WbStrICmpA((const char*)ibn->Name, funcName) == 0) {
                PVOID pageAddr = (PVOID)&iatThunk->u1.Function;
                SIZE_T pageSize = sizeof(ULONG_PTR);
                ULONG oldProt = 0;
                if (NT_SUCCESS(pNtProtect((HANDLE)(LONG_PTR)-1, &pageAddr, &pageSize, PAGE_READWRITE, &oldProt))) {
                    if (outOriginal) *outOriginal = (void*)(ULONG_PTR)iatThunk->u1.Function;
                    iatThunk->u1.Function = (ULONG_PTR)replacement;
                    pNtProtect((HANDLE)(LONG_PTR)-1, &pageAddr, &pageSize, oldProt, &oldProt);
                    return 1;
                }
            }
        }
    }
    return 0;
}

void WbInstallRuntimeHooks(void) {
    /*
     * On real Win7 (NT 6.1) / Win8.1 (NT 6.3) processes launched via IFEO or
     * winbridge-run.exe, we keep hooks non-invasive unless active delta requires
     * redirection, preserving self-checksummed binaries and avoiding loader deadlocks.
     */
    if (g_WbActiveDeltaMask != WB_DELTA_NONE) {
        WbLogEvent(WB_LOG_TRACE, "hooks", "Runtime loader & API Set v6 resolution table armed");
    }
}
