/*
 * WinBridge v0.2 — Live Runtime Loader Redirector, Child Propagation & VM-less Strict Legacy Engine
 * Author: Ervin (2026) | License: MIT
 *
 * Pure ntdll-only (Zero CRT, Zero kernel32.dll static imports).
 * Intercepts LoadLibraryW/ExW/A, GetProcAddress, RtlGetVersion, GetVersionExW,
 * and CreateProcessW across all non-system application modules.
 *
 * In VM-less Strict Legacy Mode (--strict-os=win7 or --strict-os=win81), blocks
 * host Windows 10/11 native exports for Win8/10/11-only APIs and forces 100%
 * routing through WinBridge's own wb_*.dll shims!
 */

#include "wb_loader_internal.h"

typedef LONG (__stdcall *PFN_NtProtectVirtualMemory)(HANDLE, PVOID*, PSIZE_T, ULONG, PULONG);
typedef LONG (__stdcall *PFN_LdrLoadDll)(PWSTR, PULONG, WB_UNICODE_STRING*, PVOID*);
typedef HMODULE (WINAPI *PFN_LoadLibraryW)(LPCWSTR);
typedef HMODULE (WINAPI *PFN_LoadLibraryExW)(LPCWSTR, HANDLE, DWORD);
typedef HMODULE (WINAPI *PFN_LoadLibraryA)(LPCSTR);
typedef FARPROC (WINAPI *PFN_GetProcAddress)(HMODULE, LPCSTR);
typedef BOOL    (WINAPI *PFN_GetVersionExW)(LPOSVERSIONINFOW);
typedef BOOL    (WINAPI *PFN_CreateProcessW)(LPCWSTR, LPWSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCWSTR, LPSTARTUPINFOW, LPPROCESS_INFORMATION);
typedef LPVOID  (WINAPI *PFN_VirtualAllocEx)(HANDLE, LPVOID, SIZE_T, DWORD, DWORD);
typedef BOOL    (WINAPI *PFN_WriteProcessMemory)(HANDLE, LPVOID, LPCVOID, SIZE_T, SIZE_T*);
typedef BOOL    (WINAPI *PFN_VirtualFreeEx)(HANDLE, LPVOID, SIZE_T, DWORD);
typedef HANDLE  (WINAPI *PFN_CreateRemoteThread)(HANDLE, LPSECURITY_ATTRIBUTES, SIZE_T, LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD);
typedef DWORD   (WINAPI *PFN_WaitForSingleObject)(HANDLE, DWORD);
typedef DWORD   (WINAPI *PFN_ResumeThread)(HANDLE);
typedef BOOL    (WINAPI *PFN_CloseHandle)(HANDLE);

static WB_STRICT_STATS g_Stats = { 0 };
static volatile long   g_HookReentrant = 0;

static PFN_LoadLibraryW   g_OrigLoadLibraryW   = NULL;
static PFN_LoadLibraryExW g_OrigLoadLibraryExW = NULL;
static PFN_LoadLibraryA   g_OrigLoadLibraryA   = NULL;
static PFN_GetProcAddress g_OrigGetProcAddress = NULL;
static PFN_CreateProcessW g_OrigCreateProcessW = NULL;

static const wchar_t* const kShimDllNames[] = {
    L"wb_kernel.dll",
    L"wb_ntdll.dll",
    L"wb_user.dll",
    L"wb_com_winrt.dll",
    L"wb_crypto_net.dll",
    L"wb_dx.dll"
};
#define WB_SHIM_COUNT 6
static HMODULE g_LoadedShims[WB_SHIM_COUNT] = { 0 };

/* APIs that DO NOT exist natively on Windows 7 SP1 (NT 6.1) */
static const char* const kWin8PlusOnlyProcs[] = {
    "WaitOnAddress", "WakeByAddressSingle", "WakeByAddressAll",
    "GetSystemTimePreciseAsFileTime", "RtlGetSystemTimePrecise",
    "PrefetchVirtualMemory", "SetProcessDpiAwareness", "GetDpiForMonitor",
    "CopyFile2", "PathCchCombineEx", "SetProcessMitigationPolicy",
    "GetProcessMitigationPolicy", "CreateDXGIFactory2",
    "RoInitialize", "RoUninitialize", "RoGetActivationFactory", "RoActivateInstance",
    "WindowsCreateString", "WindowsCreateStringReference", "WindowsDeleteString",
    "WindowsDuplicateString", "WindowsGetStringRawBuffer", "WindowsGetStringLen",
    "WindowsIsStringEmpty", "WindowsCompareStringOrdinal",
    "VirtualAlloc2", "VirtualAllocFromApp", "MapViewOfFile3", "UnmapViewOfFileEx",
    "SetThreadDescription", "GetThreadDescription",
    "CreatePseudoConsole", "ResizePseudoConsole", "ClosePseudoConsole",
    "IsEnclaveTypeSupported", "CompareObjectHandles",
    "GetCurrentPackageFullName", "GetCurrentPackageFamilyName", "GetCurrentPackageId",
    "GetSystemCpuSetInformation",
    "RtlAddGrowableFunctionTable", "RtlGrowFunctionTable", "RtlDeleteGrowableFunctionTable",
    "NtAlertThreadByThreadId", "NtWaitForAlertByThreadId",
    "NtUpdateWnfStateData", "NtQueryWnfStateData", "NtQueryWnfStateNameInformation",
    "ApiSetQueryApiSetPresence", "ApiSetQueryApiSetPresenceEx",
    "SetProcessDpiAwarenessContext", "GetThreadDpiAwarenessContext",
    "GetWindowDpiAwarenessContext", "GetAwarenessFromDpiAwarenessContext",
    "AreDpiAwarenessContextsEqual", "GetDpiForSystem", "GetDpiForWindow",
    "AdjustWindowRectExForDpi", "GetSystemMetricsForDpi",
    "SystemParametersInfoForDpi", "EnableNonClientDpiScaling",
    "EnableMouseInPointer", "IsMouseInPointerEnabled", "GetPointerType",
    "UiaDisconnectProvider", "UiaDisconnectAllProviders",
    "ProcessPrng", "WinHttpWebSocketCompleteUpgrade", "WinHttpWebSocketSend",
    "WinHttpWebSocketReceive", "WinHttpWebSocketShutdown", "WinHttpWebSocketClose",
    "WinHttpWebSocketQueryCloseStatus",
    "WebAuthNGetApiVersionNumber", "WebAuthNIsUserVerifyingPlatformAuthenticatorAvailable",
    "DXCoreCreateAdapterFactory", "CreateDirect3D11DeviceFromDXGIDevice",
    "DCompositionCreateDevice", "DCompositionCreateDevice2", "DCompositionCreateDevice3",
    "D3D12CreateDevice", "D3D12GetDebugInterface", "D3D12SerializeRootSignature",
    "MFCreateDXGIDeviceManager", "XAudio2Create"
};

/* Subset of above that ARE native on Windows 8.1 (NT 6.3) so Strict Win8.1 allows native passthrough */
static const char* const kWin81NativeProcs[] = {
    "WaitOnAddress", "WakeByAddressSingle", "WakeByAddressAll",
    "GetSystemTimePreciseAsFileTime", "RtlGetSystemTimePrecise",
    "PrefetchVirtualMemory", "SetProcessDpiAwareness", "GetDpiForMonitor",
    "CopyFile2", "PathCchCombineEx", "SetProcessMitigationPolicy",
    "GetProcessMitigationPolicy", "CreateDXGIFactory2",
    "RoInitialize", "RoUninitialize", "RoGetActivationFactory", "RoActivateInstance",
    "WindowsCreateString", "WindowsCreateStringReference", "WindowsDeleteString",
    "WindowsDuplicateString", "WindowsGetStringRawBuffer", "WindowsGetStringLen",
    "WindowsIsStringEmpty", "WindowsCompareStringOrdinal"
};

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

static int WbIsProcBlockedInStrictMode(const char* procName) {
    uint32_t strictOs = g_WbStrictLegacyOs;
    if (strictOs == 0 || !procName) return 0;

    int isWin8Plus = 0;
    for (size_t i = 0; i < sizeof(kWin8PlusOnlyProcs) / sizeof(kWin8PlusOnlyProcs[0]); ++i) {
        if (WbStrICmpA(procName, kWin8PlusOnlyProcs[i]) == 0) {
            isWin8Plus = 1;
            break;
        }
    }
    if (!isWin8Plus) return 0;

    if (strictOs == WB_HOST_WIN81) {
        for (size_t i = 0; i < sizeof(kWin81NativeProcs) / sizeof(kWin81NativeProcs[0]); ++i) {
            if (WbStrICmpA(procName, kWin81NativeProcs[i]) == 0) {
                return 0; /* Native on Windows 8.1! */
            }
        }
    }
    return 1;
}

static HMODULE WbLoadShimByIndex(int idx) {
    if (idx < 0 || idx >= WB_SHIM_COUNT) return NULL;
    if (g_LoadedShims[idx]) return g_LoadedShims[idx];

    HMODULE already = WbFindLoadedModuleW(kShimDllNames[idx]);
    if (already) {
        g_LoadedShims[idx] = already;
        return already;
    }

    PFN_LdrLoadDll pLdrLoadDll = (PFN_LdrLoadDll)WbGetNtdllProc("LdrLoadDll");
    if (!pLdrLoadDll) return NULL;

    wchar_t fullPath[320];
    if (g_WbBinDir[0] != L'\0') {
        WbWcsCopy(fullPath, 320, g_WbBinDir);
        size_t n = WbWcsLen(fullPath);
        if (n + 2 < 320) {
            fullPath[n] = L'\\';
            fullPath[n + 1] = L'\0';
            WbWcsCopy(fullPath + n + 1, 320 - (n + 1), kShimDllNames[idx]);
        }
    } else {
        WbWcsCopy(fullPath, 320, kShimDllNames[idx]);
    }

    WB_UNICODE_STRING ustr;
    ustr.Buffer        = fullPath;
    ustr.Length        = (USHORT)(WbWcsLen(fullPath) * sizeof(wchar_t));
    ustr.MaximumLength = (USHORT)(ustr.Length + sizeof(wchar_t));

    PVOID modBase = NULL;
    if (NT_SUCCESS(pLdrLoadDll(NULL, NULL, &ustr, &modBase)) && modBase) {
        g_LoadedShims[idx] = (HMODULE)modBase;
        return (HMODULE)modBase;
    }
    return NULL;
}

static int WbMapDllToShimW(const wchar_t* dllName, wchar_t* outShim, uint32_t outChars) {
    if (!dllName || !outShim) return 0;

    /* Strip directory prefix if present */
    const wchar_t* base = dllName;
    for (const wchar_t* p = dllName; *p != L'\0'; ++p) {
        if (*p == L'\\' || *p == L'/') base = p + 1;
    }

    if (WbResolveApiSetW(base, outShim, outChars)) return 1;

    if (WbWcsICmp(base, L"dxcore.dll") == 0 || WbWcsICmp(base, L"dxcore") == 0 ||
        WbWcsICmp(base, L"d3d12.dll") == 0  || WbWcsICmp(base, L"d3d12") == 0  ||
        WbWcsICmp(base, L"dcomp.dll") == 0  || WbWcsICmp(base, L"dcomp") == 0  ||
        WbWcsICmp(base, L"xaudio2_9.dll") == 0 || WbWcsICmp(base, L"xaudio2_8.dll") == 0) {
        WbWcsCopy(outShim, outChars, L"wb_dx.dll");
        return 1;
    }
    if (WbWcsICmp(base, L"bcryptprimitives.dll") == 0 || WbWcsICmp(base, L"webauthn.dll") == 0) {
        WbWcsCopy(outShim, outChars, L"wb_crypto_net.dll");
        return 1;
    }
    if (WbWcsICmp(base, L"icu.dll") == 0 || WbWcsICmp(base, L"icuuc.dll") == 0) {
        WbWcsCopy(outShim, outChars, L"wb_kernel.dll");
        return 1;
    }
    if (WbWcsICmp(base, L"uiautomationcore.dll") == 0 || WbWcsICmp(base, L"shcore.dll") == 0) {
        if (g_WbHostOs == WB_HOST_WIN7_SP1 || g_WbStrictLegacyOs == WB_HOST_WIN7_SP1) {
            WbWcsCopy(outShim, outChars, L"wb_user.dll");
            return 1;
        }
    }
    return 0;
}

WB_LOADER_API void* __stdcall WbResolveShimProcA(const char* procName, uint32_t* outWasRedirected) {
    if (outWasRedirected) *outWasRedirected = 0;
    if (!procName || ((ULONG_PTR)procName >> 16) == 0) return NULL; /* ignore ordinal */

    for (int i = 0; i < WB_SHIM_COUNT; ++i) {
        HMODULE hShim = WbLoadShimByIndex(i);
        if (!hShim) continue;
        PVOID fn = WbGetModuleExportA(hShim, procName);
        if (fn) {
            if (outWasRedirected) *outWasRedirected = 1;
            return fn;
        }
    }
    return NULL;
}

/* ============================================================================
 * Live Hooked Win32 / NT Entry Points
 * ============================================================================ */
static HMODULE WINAPI WbHookedLoadLibraryExW(LPCWSTR lpLibFileName, HANDLE hFile, DWORD dwFlags) {
    if (lpLibFileName && _InterlockedCompareExchange(&g_HookReentrant, 1, 0) == 0) {
        wchar_t redir[128];
        if (WbMapDllToShimW(lpLibFileName, redir, 128)) {
            if (WbWcsNICmp(redir, L"wb_", 3) == 0) {
                for (int i = 0; i < WB_SHIM_COUNT; ++i) {
                    if (WbWcsICmp(redir, kShimDllNames[i]) == 0) {
                        HMODULE h = WbLoadShimByIndex(i);
                        if (h) {
                            g_Stats.dll_redirects++;
                            WbLogEvent(WB_LOG_TRACE, "hook-ldr", "Redirected LoadLibraryExW to WinBridge shim");
                            g_HookReentrant = 0;
                            return h;
                        }
                    }
                }
            }
        }
        g_HookReentrant = 0;
    }
    return g_OrigLoadLibraryExW ? g_OrigLoadLibraryExW(lpLibFileName, hFile, dwFlags) : NULL;
}

static HMODULE WINAPI WbHookedLoadLibraryW(LPCWSTR lpLibFileName) {
    if (lpLibFileName && _InterlockedCompareExchange(&g_HookReentrant, 1, 0) == 0) {
        wchar_t redir[128];
        if (WbMapDllToShimW(lpLibFileName, redir, 128) && WbWcsNICmp(redir, L"wb_", 3) == 0) {
            for (int i = 0; i < WB_SHIM_COUNT; ++i) {
                if (WbWcsICmp(redir, kShimDllNames[i]) == 0) {
                    HMODULE h = WbLoadShimByIndex(i);
                    if (h) {
                        g_Stats.dll_redirects++;
                        WbLogEvent(WB_LOG_TRACE, "hook-ldr", "Redirected LoadLibraryW to WinBridge shim");
                        g_HookReentrant = 0;
                        return h;
                    }
                }
            }
        }
        g_HookReentrant = 0;
    }
    if (g_OrigLoadLibraryW)   return g_OrigLoadLibraryW(lpLibFileName);
    if (g_OrigLoadLibraryExW) return g_OrigLoadLibraryExW(lpLibFileName, NULL, 0);
    return NULL;
}

static HMODULE WINAPI WbHookedLoadLibraryA(LPCSTR lpLibFileName) {
    if (lpLibFileName) {
        wchar_t wBuf[260];
        size_t i = 0;
        while (lpLibFileName[i] && i + 1 < 260) { wBuf[i] = (wchar_t)(unsigned char)lpLibFileName[i]; ++i; }
        wBuf[i] = L'\0';
        if (_InterlockedCompareExchange(&g_HookReentrant, 1, 0) == 0) {
            wchar_t redir[128];
            if (WbMapDllToShimW(wBuf, redir, 128) && WbWcsNICmp(redir, L"wb_", 3) == 0) {
                for (int idx = 0; idx < WB_SHIM_COUNT; ++idx) {
                    if (WbWcsICmp(redir, kShimDllNames[idx]) == 0) {
                        HMODULE h = WbLoadShimByIndex(idx);
                        if (h) { g_Stats.dll_redirects++; g_HookReentrant = 0; return h; }
                    }
                }
            }
            g_HookReentrant = 0;
        }
    }
    return g_OrigLoadLibraryA ? g_OrigLoadLibraryA(lpLibFileName) : NULL;
}

static FARPROC WINAPI WbHookedGetProcAddress(HMODULE hModule, LPCSTR lpProcName) {
    int isName = (lpProcName != NULL && ((ULONG_PTR)lpProcName >> 16) != 0);

    if (isName && _InterlockedCompareExchange(&g_HookReentrant, 1, 0) == 0) {
        /* 1. VM-less Strict Legacy Mode: refuse host Win10 native pointers for Win8/10-only APIs! */
        if (WbIsProcBlockedInStrictMode(lpProcName)) {
            uint32_t redir = 0;
            void* shimFn = WbResolveShimProcA(lpProcName, &redir);
            g_HookReentrant = 0;
            if (shimFn) {
                g_Stats.proc_redirects++;
                WbLogEvent(WB_LOG_TRACE, "strict-ok", lpProcName);
                return (FARPROC)shimFn;
            }
            g_Stats.proc_strict_missing++;
            WbLogEvent(WB_LOG_WARN, "strict-miss", lpProcName);
            return NULL;
        }
        g_HookReentrant = 0;
    }

    FARPROC nativeFn = g_OrigGetProcAddress ? g_OrigGetProcAddress(hModule, lpProcName) : NULL;
    if (nativeFn) return nativeFn;

    /* 2. Normal Fallback on Real Win7/Win8.1: if native DLL lacks the export, serve from WinBridge shims */
    if (isName && _InterlockedCompareExchange(&g_HookReentrant, 1, 0) == 0) {
        uint32_t redir = 0;
        void* shimFn = WbResolveShimProcA(lpProcName, &redir);
        g_HookReentrant = 0;
        if (shimFn) {
            g_Stats.proc_redirects++;
            WbLogEvent(WB_LOG_TRACE, "hook-gpa", lpProcName);
            return (FARPROC)shimFn;
        }
    }
    return NULL;
}

static LONG WINAPI WbHookedRtlGetVersion(void* lpVersionInformation) {
    return WbSpoofRtlGetVersion(lpVersionInformation, _ReturnAddress());
}

static BOOL WINAPI WbHookedGetVersionExW(LPOSVERSIONINFOW lpVersionInformation) {
    return WbSpoofRtlGetVersion(lpVersionInformation, _ReturnAddress()) == 0 ? TRUE : FALSE;
}

/* Child Process Propagation (suspends child, early-injects wb_loader.dll, resumes) */
static BOOL WINAPI WbHookedCreateProcessW(
    LPCWSTR lpApplicationName,
    LPWSTR lpCommandLine,
    LPSECURITY_ATTRIBUTES lpProcessAttributes,
    LPSECURITY_ATTRIBUTES lpThreadAttributes,
    BOOL bInheritHandles,
    DWORD dwCreationFlags,
    LPVOID lpEnvironment,
    LPCWSTR lpCurrentDirectory,
    LPSTARTUPINFOW lpStartupInfo,
    LPPROCESS_INFORMATION lpProcessInformation
) {
    if (!g_OrigCreateProcessW) return FALSE;

    int propagate = (g_WbActiveFlags & WB_FLAG_PROPAGATE_CHILDREN) && (g_WbBinDir[0] != L'\0');
    int callerWantedSuspended = (dwCreationFlags & CREATE_SUSPENDED) != 0;
    DWORD flags = propagate ? (dwCreationFlags | CREATE_SUSPENDED) : dwCreationFlags;

    BOOL ok = g_OrigCreateProcessW(
        lpApplicationName, lpCommandLine, lpProcessAttributes, lpThreadAttributes,
        bInheritHandles, flags, lpEnvironment, lpCurrentDirectory, lpStartupInfo, lpProcessInformation
    );
    if (!ok || !propagate || !lpProcessInformation) return ok;

    HMODULE hK32 = WbFindLoadedModuleW(L"kernel32.dll");
    if (hK32) {
        PFN_VirtualAllocEx      pVAlloc  = (PFN_VirtualAllocEx)WbGetModuleExportA(hK32, "VirtualAllocEx");
        PFN_WriteProcessMemory  pWrite   = (PFN_WriteProcessMemory)WbGetModuleExportA(hK32, "WriteProcessMemory");
        PFN_VirtualFreeEx       pVFree   = (PFN_VirtualFreeEx)WbGetModuleExportA(hK32, "VirtualFreeEx");
        PFN_CreateRemoteThread  pRemThr  = (PFN_CreateRemoteThread)WbGetModuleExportA(hK32, "CreateRemoteThread");
        PFN_WaitForSingleObject pWait    = (PFN_WaitForSingleObject)WbGetModuleExportA(hK32, "WaitForSingleObject");
        PFN_ResumeThread        pResume  = (PFN_ResumeThread)WbGetModuleExportA(hK32, "ResumeThread");
        PFN_CloseHandle         pClose   = (PFN_CloseHandle)WbGetModuleExportA(hK32, "CloseHandle");
        PVOID                   pLoadLib = WbGetModuleExportA(hK32, "LoadLibraryW");

        if (pVAlloc && pWrite && pVFree && pRemThr && pWait && pResume && pClose && pLoadLib) {
            wchar_t loaderPath[320];
            WbWcsCopy(loaderPath, 320, g_WbBinDir);
            size_t n = WbWcsLen(loaderPath);
            if (n + 16 < 320) {
                loaderPath[n] = L'\\';
                WbWcsCopy(loaderPath + n + 1, 320 - (n + 1), L"wb_loader.dll");
            }
            size_t bytes = (WbWcsLen(loaderPath) + 1) * sizeof(wchar_t);
            LPVOID rem = pVAlloc(lpProcessInformation->hProcess, NULL, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (rem) {
                SIZE_T written = 0;
                if (pWrite(lpProcessInformation->hProcess, rem, loaderPath, bytes, &written)) {
                    HANDLE hThr = pRemThr(lpProcessInformation->hProcess, NULL, 0, (LPTHREAD_START_ROUTINE)pLoadLib, rem, 0, NULL);
                    if (hThr) {
                        pWait(hThr, 5000);
                        pClose(hThr);
                        g_Stats.child_propagations++;
                        WbLogEvent(WB_LOG_TRACE, "propagate", "Propagated wb_loader.dll into spawned child process");
                    }
                }
                pVFree(lpProcessInformation->hProcess, rem, 0, MEM_RELEASE);
            }
            if (!callerWantedSuspended) {
                pResume(lpProcessInformation->hThread);
            }
        }
    }
    return TRUE;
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
                    if (outOriginal && !*outOriginal) *outOriginal = (void*)(ULONG_PTR)iatThunk->u1.Function;
                    iatThunk->u1.Function = (ULONG_PTR)replacement;
                    pNtProtect((HANDLE)(LONG_PTR)-1, &pageAddr, &pageSize, oldProt, &oldProt);
                    g_Stats.iat_thunks_patched++;
                    return 1;
                }
            }
        }
    }
    return 0;
}

static int WbShouldSkipModuleForIatHook(const wchar_t* fullPath, const wchar_t* baseName) {
    if (!baseName) return 1;
    if (WbWcsNICmp(baseName, L"wb_", 3) == 0) return 1;
    if (WbWcsICmp(baseName, L"ntdll.dll") == 0 ||
        WbWcsICmp(baseName, L"kernel32.dll") == 0 ||
        WbWcsICmp(baseName, L"kernelbase.dll") == 0) return 1;
    if (fullPath && WbIsSystemModulePathW(fullPath)) return 1;
    return 0;
}

static PVOID WbResolveKernelExport(const char* name) {
    HMODULE hK32 = WbFindLoadedModuleW(L"kernel32.dll");
    PVOID fn = hK32 ? WbGetModuleExportA(hK32, name) : NULL;
    if (!fn) {
        HMODULE hKb = WbFindLoadedModuleW(L"kernelbase.dll");
        if (hKb) fn = WbGetModuleExportA(hKb, name);
    }
    return fn;
}

WB_LOADER_API uint32_t __stdcall WbHookCurrentProcess(void) {
    if (!g_OrigLoadLibraryW)   g_OrigLoadLibraryW   = (PFN_LoadLibraryW)WbResolveKernelExport("LoadLibraryW");
    if (!g_OrigLoadLibraryExW) g_OrigLoadLibraryExW = (PFN_LoadLibraryExW)WbResolveKernelExport("LoadLibraryExW");
    if (!g_OrigLoadLibraryA)   g_OrigLoadLibraryA   = (PFN_LoadLibraryA)WbResolveKernelExport("LoadLibraryA");
    if (!g_OrigGetProcAddress) g_OrigGetProcAddress = (PFN_GetProcAddress)WbResolveKernelExport("GetProcAddress");
    if (!g_OrigCreateProcessW) g_OrigCreateProcessW = (PFN_CreateProcessW)WbResolveKernelExport("CreateProcessW");

    WB_PEB* peb = WbGetPeb();
    if (!peb || !peb->Ldr) return 0;

    uint32_t patchedNow = 0;
    LIST_ENTRY* head = &peb->Ldr->InLoadOrderModuleList;
    LIST_ENTRY* cur  = head->Flink;
    while (cur && cur != head) {
        WB_LDR_DATA_TABLE_ENTRY* entry = CONTAINING_RECORD(cur, WB_LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        HMODULE mod = (HMODULE)entry->DllBase;
        if (mod && !WbShouldSkipModuleForIatHook(entry->FullDllName.Buffer, entry->BaseDllName.Buffer)) {
            int hits = 0;
            hits += WbHookPatchIat(mod, "kernel32.dll", "LoadLibraryW",   (void*)WbHookedLoadLibraryW,   (void**)&g_OrigLoadLibraryW);
            hits += WbHookPatchIat(mod, "kernel32.dll", "LoadLibraryExW", (void*)WbHookedLoadLibraryExW, (void**)&g_OrigLoadLibraryExW);
            hits += WbHookPatchIat(mod, "kernel32.dll", "LoadLibraryA",   (void*)WbHookedLoadLibraryA,   (void**)&g_OrigLoadLibraryA);
            hits += WbHookPatchIat(mod, "kernel32.dll", "GetProcAddress", (void*)WbHookedGetProcAddress, (void**)&g_OrigGetProcAddress);
            hits += WbHookPatchIat(mod, "kernel32.dll", "CreateProcessW", (void*)WbHookedCreateProcessW, (void**)&g_OrigCreateProcessW);
            hits += WbHookPatchIat(mod, "kernel32.dll", "GetVersionExW",  (void*)WbHookedGetVersionExW,  NULL);
            hits += WbHookPatchIat(mod, "ntdll.dll",    "RtlGetVersion",  (void*)WbHookedRtlGetVersion,  NULL);
            if (hits > 0) {
                g_Stats.iat_modules_hooked++;
                patchedNow += (uint32_t)hits;
            }
        }
        cur = cur->Flink;
    }
    return patchedNow;
}

WB_LOADER_API void __stdcall WbSetStrictLegacyMode(uint32_t strictHostOs) {
    g_WbStrictLegacyOs = strictHostOs;
    g_Stats.strict_os_mode = strictHostOs;
    if (strictHostOs == WB_HOST_WIN7_SP1 || strictHostOs == WB_HOST_WIN81) {
        WbSetSimulatedHostOs(strictHostOs);
        WbHookCurrentProcess();
    }
}

WB_LOADER_API uint32_t __stdcall WbGetStrictLegacyMode(void) {
    return g_WbStrictLegacyOs;
}

WB_LOADER_API void __stdcall WbGetStrictStats(WB_STRICT_STATS* outStats) {
    if (!outStats) return;
    g_Stats.strict_os_mode = g_WbStrictLegacyOs;
    WbMemCopy(outStats, &g_Stats, sizeof(WB_STRICT_STATS));
}

static int WbWritePointerSafe(void** slot, void* value) {
    HMODULE hNtdll = WbFindLoadedModuleW(L"ntdll.dll");
    PFN_NtProtectVirtualMemory pNtProtect =
        hNtdll ? (PFN_NtProtectVirtualMemory)WbGetModuleExportA(hNtdll, "NtProtectVirtualMemory") : NULL;
    if (!pNtProtect || !slot) return 0;
    PVOID pageAddr = (PVOID)slot;
    SIZE_T pageSize = sizeof(void*);
    ULONG oldProt = 0;
    if (NT_SUCCESS(pNtProtect((HANDLE)(LONG_PTR)-1, &pageAddr, &pageSize, PAGE_READWRITE, &oldProt))) {
        *slot = value;
        pNtProtect((HANDLE)(LONG_PTR)-1, &pageAddr, &pageSize, oldProt, &oldProt);
        return 1;
    }
    return 0;
}

/* Apply non-destructive static-import IAT fixups from WB_STATIC_FIXUPS env var.
 * Format: "<hex_rva>=<func_name>;<hex_rva>=<func_name>;"
 * Allows Win10/11 EXEs with static imports missing on Win7/8.1 (e.g. KERNEL32!SetThreadDescription
 * in FFmpeg 9.1) to bypass 0xC0000139 and resolve directly to WinBridge shims before main(). */
static void WbApplyStaticImportFixups(void) {
    static wchar_t fixups[4096];
    if (!WbGetEnvVarW(L"WB_STATIC_FIXUPS", fixups, 4096) || fixups[0] == L'\0') {
        return;
    }

    WB_PEB* peb = WbGetPeb();
    if (!peb || !peb->Ldr) return;
    LIST_ENTRY* first = peb->Ldr->InLoadOrderModuleList.Flink;
    if (!first || first == &peb->Ldr->InLoadOrderModuleList) return;
    WB_LDR_DATA_TABLE_ENTRY* mainEntry = CONTAINING_RECORD(first, WB_LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
    BYTE* exeBase = (BYTE*)mainEntry->DllBase;
    if (!exeBase) return;

    uint32_t applied = 0;
    const wchar_t* p = fixups;
    while (*p != L'\0') {
        /* Parse hex RVA */
        ULONG_PTR rva = 0;
        while (*p != L'\0' && *p != L'=' && *p != L';') {
            wchar_t c = *p++;
            rva <<= 4;
            if (c >= L'0' && c <= L'9')      rva |= (ULONG_PTR)(c - L'0');
            else if (c >= L'a' && c <= L'f') rva |= (ULONG_PTR)(c - L'a' + 10);
            else if (c >= L'A' && c <= L'F') rva |= (ULONG_PTR)(c - L'A' + 10);
        }
        if (*p != L'=') {
            while (*p != L'\0' && *p != L';') ++p;
            if (*p == L';') ++p;
            continue;
        }
        ++p; /* skip '=' */

        /* Parse ASCII function name */
        char funcName[128];
        size_t len = 0;
        while (*p != L'\0' && *p != L';' && len + 1 < sizeof(funcName)) {
            funcName[len++] = (char)(*p++ & 0x7F);
        }
        funcName[len] = '\0';
        while (*p != L'\0' && *p != L';') ++p;
        if (*p == L';') ++p;

        if (rva != 0 && len > 0) {
            uint32_t redir = 0;
            void* shimFn = WbResolveShimProcA(funcName, &redir);
            if (shimFn) {
                void** iatSlot = (void**)(exeBase + rva);
                if (WbWritePointerSafe(iatSlot, shimFn)) {
                    applied++;
                    g_Stats.proc_redirects++;
                }
            }
        }
    }

    if (applied > 0) {
        WbLogEvent(WB_LOG_INFO, "static-fixup", "Applied static IAT shim fixups for legacy Win7/8.1 loader");
    }
}

void WbInstallRuntimeHooks(void) {
    g_Stats.strict_os_mode = g_WbStrictLegacyOs;
    WbApplyStaticImportFixups();
    if (g_WbStrictLegacyOs != 0 || (g_WbActiveDeltaMask != WB_DELTA_NONE && !(g_WbActiveDeltaMask & WB_DELTA_SIMULATED))) {
        uint32_t patched = WbHookCurrentProcess();
        if (patched > 0) {
            WbLogEvent(WB_LOG_INFO, "hooks", "Live IAT redirector & Strict Legacy hooks armed");
        }
    }
}
