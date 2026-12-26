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

#include <intrin.h>
#include "wb_loader_internal.h"

typedef LONG (__stdcall *PFN_NtProtectVirtualMemory)(HANDLE, PVOID*, PSIZE_T, ULONG, PULONG);
typedef LONG (__stdcall *PFN_LdrLoadDll)(PWSTR, PULONG, WB_UNICODE_STRING*, PVOID*);
typedef HMODULE (WINAPI *PFN_LoadLibraryW)(LPCWSTR);
typedef HMODULE (WINAPI *PFN_LoadLibraryExW)(LPCWSTR, HANDLE, DWORD);
typedef HMODULE (WINAPI *PFN_LoadLibraryA)(LPCSTR);
typedef HMODULE (WINAPI *PFN_LoadLibraryExA)(LPCSTR, HANDLE, DWORD);
typedef FARPROC (WINAPI *PFN_GetProcAddress)(HMODULE, LPCSTR);
typedef LPVOID  (WINAPI *PFN_VirtualAlloc)(LPVOID, SIZE_T, DWORD, DWORD);
typedef BOOL    (WINAPI *PFN_VirtualProtect)(LPVOID, SIZE_T, DWORD, PDWORD);
typedef BOOL    (WINAPI *PFN_GetFileVersionInfoW)(LPCWSTR, DWORD, DWORD, LPVOID);
typedef BOOL    (WINAPI *PFN_VerQueryValueW)(LPCVOID, LPCWSTR, LPVOID*, PUINT);
typedef BOOL    (WINAPI *PFN_GetVersionExW)(LPOSVERSIONINFOW);
typedef BOOL    (WINAPI *PFN_CreateProcessW)(LPCWSTR, LPWSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCWSTR, LPSTARTUPINFOW, LPPROCESS_INFORMATION);
typedef BOOL    (WINAPI *PFN_UpdateProcThreadAttribute)(PVOID, DWORD, DWORD_PTR, PVOID, SIZE_T, PVOID, PSIZE_T);
typedef BOOL    (WINAPI *PFN_IsProcessorFeaturePresent)(DWORD);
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
static PFN_LoadLibraryExA g_OrigLoadLibraryExA = NULL;
static PFN_GetProcAddress g_OrigGetProcAddress = NULL;
static PFN_VirtualAlloc   g_OrigVirtualAlloc   = NULL;
static PFN_VirtualProtect      g_OrigVirtualProtect      = NULL;
static PFN_GetFileVersionInfoW g_OrigGetFileVersionInfoW = NULL;
static PFN_VerQueryValueW      g_OrigVerQueryValueW      = NULL;
static volatile LPVOID         g_LastKernel32VerBlock    = NULL;
static PFN_CreateProcessW g_OrigCreateProcessW = NULL;
static PFN_UpdateProcThreadAttribute g_OrigUpdateProcThreadAttribute = NULL;
static PFN_IsProcessorFeaturePresent g_OrigIsProcessorFeaturePresent = NULL;

static const wchar_t* const kShimDllNames[] = {
    L"wb_kernel.dll",
    L"wb_ntdll.dll",
    L"wb_user.dll",
    L"wb_com_winrt.dll",
    L"wb_crypto_net.dll",
    L"wb_dx.dll",
    L"wb_d2d_dwrite.dll"
};
#define WB_SHIM_COUNT 7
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
        WbWcsICmp(base, L"d3d12core.dll") == 0 ||
        WbWcsICmp(base, L"dcomp.dll") == 0  || WbWcsICmp(base, L"dcomp") == 0  ||
        WbWcsICmp(base, L"xaudio2_9.dll") == 0 || WbWcsICmp(base, L"xaudio2_9redist.dll") == 0 ||
        WbWcsICmp(base, L"xaudio2_8.dll") == 0 ||
        WbWcsICmp(base, L"xinput1_4.dll") == 0 || WbWcsICmp(base, L"xinputuap.dll") == 0 ||
        WbWcsICmp(base, L"gameinput.dll") == 0 ||
        WbWcsICmp(base, L"dstorage.dll") == 0 || WbWcsICmp(base, L"dstoragecore.dll") == 0) {
        WbWcsCopy(outShim, outChars, L"wb_dx.dll");
        return 1;
    }
    if (WbWcsICmp(base, L"conpty.dll") == 0 || WbWcsICmp(base, L"conpty") == 0) {
        WbWcsCopy(outShim, outChars, L"wb_kernel.dll");
        return 1;
    }
    if (WbWcsICmp(base, L"bcryptprimitives.dll") == 0 || WbWcsICmp(base, L"webauthn.dll") == 0 ||
        WbWcsICmp(base, L"amsi.dll") == 0 || WbWcsICmp(base, L"wldp.dll") == 0 || WbWcsICmp(base, L"edputil.dll") == 0) {
        WbWcsCopy(outShim, outChars, L"wb_crypto_net.dll");
        return 1;
    }
    if (WbWcsICmp(base, L"icu.dll") == 0 || WbWcsICmp(base, L"icuuc.dll") == 0 ||
        WbWcsICmp(base, L"icuin.dll") == 0 || WbWcsICmp(base, L"kernel.appcore.dll") == 0) {
        WbWcsCopy(outShim, outChars, L"wb_kernel.dll");
        return 1;
    }
    if (WbWcsICmp(base, L"coremessaging.dll") == 0 || WbWcsICmp(base, L"coreuicomponents.dll") == 0 ||
        WbWcsICmp(base, L"wintypes.dll") == 0 || WbWcsICmp(base, L"twinapi.appcore.dll") == 0) {
        WbWcsCopy(outShim, outChars, L"wb_com_winrt.dll");
        return 1;
    }
    if (WbWcsICmp(base, L"win32u.dll") == 0) {
        WbWcsCopy(outShim, outChars, L"wb_user.dll");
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

static void WbHookSingleModule(HMODULE mod);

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
    HMODULE hLoaded = g_OrigLoadLibraryExW ? g_OrigLoadLibraryExW(lpLibFileName, hFile, dwFlags) : NULL;
    if (!hLoaded && g_OrigLoadLibraryExW && (dwFlags & 0x1F00u) != 0 &&
        !(dwFlags & (DONT_RESOLVE_DLL_REFERENCES | LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE))) {
        /* .NET 8/9/10 hostfxr uses LOAD_LIBRARY_SEARCH_* flags which bypass PATH (hiding win10_shims/).
         * Retry cleanly so WinBridge shims & UCRT resolve on Win7/8.1! */
        hLoaded = g_OrigLoadLibraryExW(lpLibFileName, hFile, (dwFlags & ~0x1F00u) | LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!hLoaded) hLoaded = g_OrigLoadLibraryExW(lpLibFileName, hFile, dwFlags & ~0x1F00u);
    }
    if (hLoaded && !(dwFlags & (DONT_RESOLVE_DLL_REFERENCES | LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE))) {
        if (_InterlockedCompareExchange(&g_HookReentrant, 1, 0) == 0) {
            WbHookSingleModule(hLoaded);
            g_HookReentrant = 0;
        }
    }
    return hLoaded;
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
    HMODULE hLoaded = g_OrigLoadLibraryW ? g_OrigLoadLibraryW(lpLibFileName)
                    : (g_OrigLoadLibraryExW ? g_OrigLoadLibraryExW(lpLibFileName, NULL, 0) : NULL);
    if (hLoaded && _InterlockedCompareExchange(&g_HookReentrant, 1, 0) == 0) {
        WbHookSingleModule(hLoaded);
        g_HookReentrant = 0;
    }
    return hLoaded;
}

static HMODULE WINAPI WbHookedLoadLibraryExA(LPCSTR lpLibFileName, HANDLE hFile, DWORD dwFlags) {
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
                        if (h) {
                            g_Stats.dll_redirects++;
                            WbLogEvent(WB_LOG_TRACE, "hook-ldr", "Redirected LoadLibraryExA (delay-load) to WinBridge shim");
                            g_HookReentrant = 0;
                            return h;
                        }
                    }
                }
            }
            g_HookReentrant = 0;
        }
    }
    HMODULE hLoaded = g_OrigLoadLibraryExA ? g_OrigLoadLibraryExA(lpLibFileName, hFile, dwFlags) : NULL;
    if (hLoaded && !(dwFlags & (DONT_RESOLVE_DLL_REFERENCES | LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE))) {
        if (_InterlockedCompareExchange(&g_HookReentrant, 1, 0) == 0) {
            WbHookSingleModule(hLoaded);
            g_HookReentrant = 0;
        }
    }
    return hLoaded;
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
    HMODULE hLoaded = g_OrigLoadLibraryA ? g_OrigLoadLibraryA(lpLibFileName) : NULL;
    if (hLoaded && _InterlockedCompareExchange(&g_HookReentrant, 1, 0) == 0) {
        WbHookSingleModule(hLoaded);
        g_HookReentrant = 0;
    }
    return hLoaded;
}

static LONG WINAPI WbHookedRtlGetVersion(void* lpVersionInformation);
static LONG WINAPI WbHookedRtlVerifyVersionInfo(RTL_OSVERSIONINFOEXW* lpVer, ULONG dwTypeMask, ULONGLONG dwlCondMask);
static BOOL WINAPI WbHookedVerifyVersionInfoW(LPOSVERSIONINFOEXW lpVer, DWORD dwTypeMask, DWORDLONG dwlCondMask);
static BOOL WINAPI WbHookedVerifyVersionInfoA(LPOSVERSIONINFOEXA lpVer, DWORD dwTypeMask, DWORDLONG dwlCondMask);
static BOOL WINAPI WbHookedGetVersionExW(LPOSVERSIONINFOW lpVersionInformation);
static BOOL WINAPI WbHookedGetVersionExA(LPOSVERSIONINFOA lpVersionInformation);
static BOOL WINAPI WbHookedGetFileVersionInfoW(LPCWSTR lptstrFilename, DWORD dwHandle, DWORD dwLen, LPVOID lpData);
static BOOL WINAPI WbHookedVerQueryValueW(LPCVOID pBlock, LPCWSTR lpSubBlock, LPVOID* lplpBuffer, PUINT puLen);

static BOOL WINAPI WbHookedUpdateProcThreadAttribute(PVOID, DWORD, DWORD_PTR, PVOID, SIZE_T, PVOID, PSIZE_T);
static BOOL WINAPI WbHookedIsProcessorFeaturePresent(DWORD ProcessorFeature);

static FARPROC WINAPI WbHookedGetProcAddress(HMODULE hModule, LPCSTR lpProcName) {
    int isName = (lpProcName != NULL && ((ULONG_PTR)lpProcName >> 16) != 0);

    if (isName) {
        /* Always spoof dynamic version queries (e.g. libuv/Node.js, Go, Rust calling GetProcAddress(ntdll, "RtlGetVersion")) */
        if (WbStrICmpA(lpProcName, "RtlGetVersion") == 0)        return (FARPROC)WbHookedRtlGetVersion;
        if (WbStrICmpA(lpProcName, "RtlVerifyVersionInfo") == 0) return (FARPROC)WbHookedRtlVerifyVersionInfo;
        if (WbStrICmpA(lpProcName, "VerifyVersionInfoW") == 0)   return (FARPROC)WbHookedVerifyVersionInfoW;
        if (WbStrICmpA(lpProcName, "VerifyVersionInfoA") == 0)   return (FARPROC)WbHookedVerifyVersionInfoA;
        if (WbStrICmpA(lpProcName, "GetVersionExW") == 0)        return (FARPROC)WbHookedGetVersionExW;
        if (WbStrICmpA(lpProcName, "GetVersionExA") == 0)        return (FARPROC)WbHookedGetVersionExA;
        if (WbStrICmpA(lpProcName, "GetFileVersionInfoW") == 0)  return (FARPROC)WbHookedGetFileVersionInfoW;
        if (WbStrICmpA(lpProcName, "VerQueryValueW") == 0)       return (FARPROC)WbHookedVerQueryValueW;
        if (WbStrICmpA(lpProcName, "UpdateProcThreadAttribute") == 0) return (FARPROC)WbHookedUpdateProcThreadAttribute;
        if (WbStrICmpA(lpProcName, "IsProcessorFeaturePresent") == 0) return (FARPROC)WbHookedIsProcessorFeaturePresent;
    }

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
    /* Direct2D 1.3 (ID2D1Factory3..7), DirectWrite 3..5 & DXGI 1.4..1.6 COM upgrade proxies on Win7/Win8.1 */
    if (isName && g_WbHostOs != WB_HOST_WIN10_PLUS) {
        if (WbStrICmpA(lpProcName, "D2D1CreateFactory") == 0 || WbStrICmpA(lpProcName, "DWriteCreateFactory") == 0) {
            if (_InterlockedCompareExchange(&g_HookReentrant, 1, 0) == 0) {
                HMODULE hD2dShim = WbLoadShimByIndex(6); /* wb_d2d_dwrite.dll */
                void* pProxy = hD2dShim ? WbGetModuleExportA(hD2dShim, lpProcName) : NULL;
                g_HookReentrant = 0;
                if (pProxy) return (FARPROC)pProxy;
            }
        }
        if (WbStrICmpA(lpProcName, "CreateDXGIFactory1") == 0 || WbStrICmpA(lpProcName, "CreateDXGIFactory2") == 0) {
            if (_InterlockedCompareExchange(&g_HookReentrant, 1, 0) == 0) {
                HMODULE hDxShim = WbLoadShimByIndex(5); /* wb_dx.dll */
                void* pProxy = hDxShim ? WbGetModuleExportA(hDxShim, lpProcName) : NULL;
                g_HookReentrant = 0;
                if (pProxy) return (FARPROC)pProxy;
            }
        }
    }
    if (nativeFn) return nativeFn;

    /* UxTheme Windows 10 Dark Mode undocumented ordinals (#132-#138) on Win7/8.1 */
    if (!isName && lpProcName != NULL && g_WbHostOs != WB_HOST_WIN10_PLUS) {
        ULONG_PTR ord = (ULONG_PTR)lpProcName;
        if (ord >= 132 && ord <= 138 && hModule == WbFindLoadedModuleW(L"uxtheme.dll")) {
            const char* darkName = NULL;
            if (ord == 132) darkName = "ShouldAppsUseDarkMode";
            else if (ord == 133) darkName = "AllowDarkModeForWindow";
            else if (ord == 135) darkName = "SetPreferredAppMode";
            else if (ord == 136) darkName = "FlushMenuThemes";
            else if (ord == 138) darkName = "ShouldSystemUseDarkMode";
            if (darkName && _InterlockedCompareExchange(&g_HookReentrant, 1, 0) == 0) {
                HMODULE hUserShim = WbLoadShimByIndex(2); /* wb_user.dll */
                void* fn = hUserShim ? WbGetModuleExportA(hUserShim, darkName) : NULL;
                g_HookReentrant = 0;
                if (fn) return (FARPROC)fn;
            }
        }
    }

    /* 2. Normal Fallback on Real Win7/Win8.1: if native DLL lacks the export, serve from WinBridge shims.
     * Note: Skip dynamic GetProcAddress redirection for VirtualAlloc2/MapViewOfFile3 on real Win7/8.1
     * because V8/Chromium/Electron probe them to opt into Win10 kernel VAD placeholder-splitting
     * (VirtualFree MEM_PRESERVE_PLACEHOLDER) and cleanly use their native VirtualAlloc path when NULL. */
    if (isName &&
        WbStrICmpA(lpProcName, "VirtualAlloc2") != 0 &&
        WbStrICmpA(lpProcName, "MapViewOfFile3") != 0 &&
        _InterlockedCompareExchange(&g_HookReentrant, 1, 0) == 0) {
        uint32_t redir = 0;
        void* shimFn = WbResolveShimProcA(lpProcName, &redir);
        g_HookReentrant = 0;
        if (shimFn) {
            g_Stats.proc_redirects++;
            WbLogEvent(WB_LOG_TRACE, "hook-gpa", lpProcName);
            return (FARPROC)shimFn;
        }
        if (g_WbActiveFlags & WB_FLAG_TRACE_LOGGING) {
            wchar_t te[8];
            if (WbGetEnvVarW(WB_ENV_TRACE_W, te, 8) && te[0] == L'1') {
                HMODULE hK32 = WbFindLoadedModuleW(L"kernel32.dll");
                if (hK32) {
                    typedef HANDLE (WINAPI *PFN_GetStdHandle)(DWORD);
                    typedef BOOL   (WINAPI *PFN_WriteFile)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED);
                    PFN_GetStdHandle pStd = (PFN_GetStdHandle)WbGetModuleExportA(hK32, "GetStdHandle");
                    PFN_WriteFile    pWr  = (PFN_WriteFile)WbGetModuleExportA(hK32, "WriteFile");
                    if (pStd && pWr) {
                        HANDLE hErr = pStd((DWORD)-12);
                        if (hErr && hErr != INVALID_HANDLE_VALUE) {
                            char buf[192];
                            WbStrCopy(buf, sizeof(buf), "[WB-MISS] ");
                            size_t pos = WbStrLen(buf);
                            WbStrCopy(buf + pos, sizeof(buf) - pos, lpProcName);
                            pos = WbStrLen(buf);
                            WbStrCopy(buf + pos, sizeof(buf) - pos, "\r\n");
                            DWORD bw = 0;
                            pWr(hErr, buf, (DWORD)WbStrLen(buf), &bw, NULL);
                        }
                    }
                }
            }
        }
    }
    return NULL;
}

static LONG WINAPI WbHookedRtlGetVersion(void* lpVersionInformation) {
    return WbSpoofRtlGetVersion(lpVersionInformation, _ReturnAddress());
}

static LPVOID WINAPI WbHookedVirtualAlloc(LPVOID lpAddress, SIZE_T dwSize, DWORD flAllocationType, DWORD flProtect) {
    /* Strip Win10/CFG-only PAGE_TARGETS_INVALID (0x40000000) so V8/Chromium/Electron/Node.js
     * OS::SetPermissions never fails with ERROR_INVALID_PARAMETER on Win7 / unpatched Win8.1! */
    DWORD cleanProt = flProtect & ~0x40000000u;
    DWORD cleanType = flAllocationType & ~(0x00040000u | 0x00004000u);
    return g_OrigVirtualAlloc ? g_OrigVirtualAlloc(lpAddress, dwSize, cleanType, cleanProt) : NULL;
}

static BOOL WINAPI WbHookedGetFileVersionInfoW(LPCWSTR lptstrFilename, DWORD dwHandle, DWORD dwLen, LPVOID lpData) {
    BOOL ok = g_OrigGetFileVersionInfoW ? g_OrigGetFileVersionInfoW(lptstrFilename, dwHandle, dwLen, lpData) : FALSE;
    if (ok && lptstrFilename && lpData) {
        const wchar_t* base = lptstrFilename;
        for (const wchar_t* p = lptstrFilename; *p != L'\0'; ++p) {
            if (*p == L'\\' || *p == L'/') base = p + 1;
        }
        if (WbWcsICmp(base, L"kernel32.dll") == 0 || WbWcsICmp(base, L"kernelbase.dll") == 0 || WbWcsICmp(base, L"ntdll.dll") == 0) {
            g_LastKernel32VerBlock = lpData;
            WbLogEvent(WB_LOG_TRACE, "verspoof", "Tracked kernel32/ntdll version block for Chromium/Electron spoof");
        }
    }
    return ok;
}

static BOOL WINAPI WbHookedVerQueryValueW(LPCVOID pBlock, LPCWSTR lpSubBlock, LPVOID* lplpBuffer, PUINT puLen) {
    BOOL ok = g_OrigVerQueryValueW ? g_OrigVerQueryValueW(pBlock, lpSubBlock, lplpBuffer, puLen) : FALSE;
    if (ok && pBlock && lpSubBlock && lplpBuffer && *lplpBuffer && puLen && *puLen >= sizeof(VS_FIXEDFILEINFO)) {
        if (WbWcsICmp(lpSubBlock, L"\\") == 0 && (pBlock == g_LastKernel32VerBlock || g_WbHostOs != WB_HOST_WIN10_PLUS)) {
            VS_FIXEDFILEINFO* ffi = (VS_FIXEDFILEINFO*)(*lplpBuffer);
            if (ffi->dwSignature == 0xFEEF04BDu &&
                ((ffi->dwFileVersionMS >> 16) == 6) &&
                !WbIsSystemCaller(_ReturnAddress())) {
                DWORD bld = (g_WbTargetSpoofOs == WB_TARGET_WIN11_24H2) ? 26100u : 19045u;
                DWORD oldProt = 0;
                PVOID pageAddr = ffi;
                SIZE_T pageSize = sizeof(VS_FIXEDFILEINFO);
                HMODULE hNtdll = WbFindLoadedModuleW(L"ntdll.dll");
                PFN_NtProtectVirtualMemory pProt = hNtdll ? (PFN_NtProtectVirtualMemory)WbGetModuleExportA(hNtdll, "NtProtectVirtualMemory") : NULL;
                if (pProt && NT_SUCCESS(pProt((HANDLE)(LONG_PTR)-1, &pageAddr, &pageSize, PAGE_READWRITE, &oldProt))) {
                    ffi->dwFileVersionMS    = (10u << 16) | 0u;
                    ffi->dwFileVersionLS    = (bld << 16) | 1u;
                    ffi->dwProductVersionMS = (10u << 16) | 0u;
                    ffi->dwProductVersionLS = (bld << 16) | 1u;
                    pProt((HANDLE)(LONG_PTR)-1, &pageAddr, &pageSize, oldProt, &oldProt);
                }
            }
        }
    }
    return ok;
}

static BOOL WINAPI WbHookedVirtualProtect(LPVOID lpAddress, SIZE_T dwSize, DWORD flNewProtect, PDWORD lpflOldProtect) {
    DWORD cleanProt = flNewProtect & ~0x40000000u;
    return g_OrigVirtualProtect ? g_OrigVirtualProtect(lpAddress, dwSize, cleanProt, lpflOldProtect) : FALSE;
}

static BOOL WINAPI WbHookedGetVersionExW(LPOSVERSIONINFOW lpVersionInformation) {
    return WbSpoofRtlGetVersion(lpVersionInformation, _ReturnAddress()) == 0 ? TRUE : FALSE;
}

static BOOL WINAPI WbHookedGetVersionExA(LPOSVERSIONINFOA lpVersionInformation) {
    if (!lpVersionInformation) return FALSE;
    WB_OS_VERSION_INFO v;
    WbGetEffectiveVersion(_ReturnAddress(), &v);
    lpVersionInformation->dwMajorVersion = v.major;
    lpVersionInformation->dwMinorVersion = v.minor;
    lpVersionInformation->dwBuildNumber  = v.build;
    lpVersionInformation->dwPlatformId   = v.platform_id;
    lpVersionInformation->szCSDVersion[0] = '\0';
    if (lpVersionInformation->dwOSVersionInfoSize >= sizeof(OSVERSIONINFOEXA)) {
        LPOSVERSIONINFOEXA ex = (LPOSVERSIONINFOEXA)lpVersionInformation;
        ex->wServicePackMajor = v.sp_major;
        ex->wServicePackMinor = v.sp_minor;
        ex->wProductType      = 1; /* VER_NT_WORKSTATION */
    }
    return TRUE;
}

static DWORD WINAPI WbHookedGetVersion(void) {
    WB_OS_VERSION_INFO v;
    WbGetEffectiveVersion(_ReturnAddress(), &v);
    return (DWORD)((v.major & 0xFFu) | ((v.minor & 0xFFu) << 8) | ((v.build & 0xFFFFu) << 16));
}

static int WbCompareVerField(DWORD actual, DWORD expected, DWORD op) {
    switch (op) {
        case VER_EQUAL:         return actual == expected;
        case VER_GREATER:       return actual >  expected;
        case VER_GREATER_EQUAL: return actual >= expected;
        case VER_LESS:          return actual <  expected;
        case VER_LESS_EQUAL:    return actual <= expected;
        default:                return 1;
    }
}

static BOOL WbEvalVerifyVersion(const WB_OS_VERSION_INFO* actual, DWORD reqMaj, DWORD reqMin,
                                DWORD reqBuild, DWORD typeMask, ULONGLONG condMask) {
    if (typeMask & VER_MAJORVERSION) {
        DWORD op = (DWORD)(condMask & 0x7u);
        if (!WbCompareVerField(actual->major, reqMaj, op)) return FALSE;
    }
    if (typeMask & VER_MINORVERSION) {
        DWORD op = (DWORD)((condMask >> 3) & 0x7u);
        if ((typeMask & VER_MAJORVERSION) && actual->major > reqMaj &&
            (op == VER_GREATER_EQUAL || op == VER_GREATER)) {
            /* e.g. 10.0 >= 6.3 is satisfied by major > reqMaj */
        } else if (!WbCompareVerField(actual->minor, reqMin, op)) {
            return FALSE;
        }
    }
    if (typeMask & VER_BUILDNUMBER) {
        DWORD op = (DWORD)((condMask >> 6) & 0x7u);
        if ((typeMask & VER_MAJORVERSION) && actual->major > reqMaj &&
            (op == VER_GREATER_EQUAL || op == VER_GREATER)) {
            /* satisfied by major > reqMaj */
        } else if (!WbCompareVerField(actual->build, reqBuild, op)) {
            return FALSE;
        }
    }
    return TRUE;
}

static BOOL WINAPI WbHookedVerifyVersionInfoW(LPOSVERSIONINFOEXW lpVer, DWORD dwTypeMask, DWORDLONG dwlCondMask) {
    if (!lpVer) return FALSE;
    WB_OS_VERSION_INFO actual;
    WbGetEffectiveVersion(_ReturnAddress(), &actual);
    return WbEvalVerifyVersion(&actual, lpVer->dwMajorVersion, lpVer->dwMinorVersion,
                               lpVer->dwBuildNumber, dwTypeMask, dwlCondMask);
}

static BOOL WINAPI WbHookedVerifyVersionInfoA(LPOSVERSIONINFOEXA lpVer, DWORD dwTypeMask, DWORDLONG dwlCondMask) {
    if (!lpVer) return FALSE;
    WB_OS_VERSION_INFO actual;
    WbGetEffectiveVersion(_ReturnAddress(), &actual);
    return WbEvalVerifyVersion(&actual, lpVer->dwMajorVersion, lpVer->dwMinorVersion,
                               lpVer->dwBuildNumber, dwTypeMask, dwlCondMask);
}

static LONG WINAPI WbHookedRtlVerifyVersionInfo(RTL_OSVERSIONINFOEXW* lpVer, ULONG dwTypeMask, ULONGLONG dwlCondMask) {
    if (!lpVer) return (LONG)0xC000000D; /* STATUS_INVALID_PARAMETER */
    WB_OS_VERSION_INFO actual;
    WbGetEffectiveVersion(_ReturnAddress(), &actual);
    return WbEvalVerifyVersion(&actual, lpVer->dwMajorVersion, lpVer->dwMinorVersion,
                               lpVer->dwBuildNumber, dwTypeMask, dwlCondMask)
        ? 0L : (LONG)0xC0000059; /* STATUS_REVISION_MISMATCH */
}

static BOOL WINAPI WbHookedIsProcessorFeaturePresent(DWORD ProcessorFeature) {
    /* Win7/8.1 kernel32!IsProcessorFeaturePresent always returns FALSE for Win10+ feature IDs
     * (36=SSSE3, 37=SSE4.1, 38=SSE4.2, 39=AVX, 40=AVX2) even on modern CPUs! Query real CPUID. */
    if (ProcessorFeature >= 36 && ProcessorFeature <= 40) {
        int info[4] = { 0, 0, 0, 0 };
        __cpuid(info, 1);
        if (ProcessorFeature == 36) return (info[2] & (1 << 9))  != 0; /* SSSE3 */
        if (ProcessorFeature == 37) return (info[2] & (1 << 19)) != 0; /* SSE4.1 */
        if (ProcessorFeature == 38) return (info[2] & (1 << 20)) != 0; /* SSE4.2 */
        if (ProcessorFeature == 39) return (info[2] & (1 << 28)) != 0; /* AVX */
        if (ProcessorFeature == 40) {
            int maxLeaf[4] = { 0, 0, 0, 0 };
            __cpuid(maxLeaf, 0);
            if (maxLeaf[0] >= 7) {
                int ext[4] = { 0, 0, 0, 0 };
                __cpuidex(ext, 7, 0);
                return (ext[1] & (1 << 5)) != 0; /* AVX2 */
            }
            return FALSE;
        }
    }
    return g_OrigIsProcessorFeaturePresent ? g_OrigIsProcessorFeaturePresent(ProcessorFeature) : FALSE;
}

static UINT WINAPI WbHookedGetDpiForWindowSentinel(HWND hwnd) {
    (void)hwnd;
    typedef UINT (WINAPI *PFN_GetDpiForWindow)(HWND);
    uint32_t redir = 0;
    PFN_GetDpiForWindow pFn = (PFN_GetDpiForWindow)WbResolveShimProcA("GetDpiForWindow", &redir);
    return pFn ? pFn(hwnd) : 96u;
}

static UINT WINAPI WbHookedGetDpiForSystemSentinel(void) {
    typedef UINT (WINAPI *PFN_GetDpiForSystem)(void);
    uint32_t redir = 0;
    PFN_GetDpiForSystem pFn = (PFN_GetDpiForSystem)WbResolveShimProcA("GetDpiForSystem", &redir);
    return pFn ? pFn() : 96u;
}

static BOOL WINAPI WbHookedGetSystemCpuSetInfoSentinel(
    PVOID Information, ULONG BufferLength, PULONG ReturnedLength, HANDLE Process, ULONG Flags
) {
    typedef BOOL (WINAPI *PFN_GetCpuSet)(PVOID, ULONG, PULONG, HANDLE, ULONG);
    uint32_t redir = 0;
    PFN_GetCpuSet pFn = (PFN_GetCpuSet)WbResolveShimProcA("GetSystemCpuSetInformation", &redir);
    if (pFn) return pFn(Information, BufferLength, ReturnedLength, Process, Flags);
    if (ReturnedLength) *ReturnedLength = 0;
    return TRUE;
}

static BOOL WINAPI WbHookedUpdateProcThreadAttribute(
    PVOID lpAttributeList, DWORD dwFlags, DWORD_PTR Attribute,
    PVOID lpValue, SIZE_T cbSize, PVOID lpPreviousValue, PSIZE_T lpReturnSize
) {
    BOOL ok = g_OrigUpdateProcThreadAttribute
        ? g_OrigUpdateProcThreadAttribute(lpAttributeList, dwFlags, Attribute, lpValue, cbSize, lpPreviousValue, lpReturnSize)
        : FALSE;
    if (!ok) {
        /* Win7/8.1 reject Win10-only mitigation/child-process/protection attributes
         * (e.g. PROC_THREAD_ATTRIBUTE_MITIGATION_POLICY bits). Accept as safe no-op
         * so Chromium/Edge/VS Code don't abort with SBOX error_code=63. */
        DWORD attrId = (DWORD)(Attribute & 0xFFFFu);
        if (attrId == 7 /* MITIGATION_POLICY */ || attrId == 11 /* PROTECTION_LEVEL */ ||
            attrId == 14 /* CHILD_PROCESS_POLICY */ || attrId == 16 /* ALL_APPLICATION_PACKAGES */ ||
            attrId == 18 /* JOB_LIST */ || attrId == 22 /* PSEUDOCONSOLE */ || attrId == 24 /* COMPONENT_FILTER */) {
            return TRUE;
        }
    }
    return ok;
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

    HMODULE hK32Early = WbFindLoadedModuleW(L"kernel32.dll");
    typedef DWORD (WINAPI *PFN_GLE)(void);
    PFN_GLE pGle = hK32Early ? (PFN_GLE)WbGetModuleExportA(hK32Early, "GetLastError") : NULL;
    BOOL ok = g_OrigCreateProcessW(
        lpApplicationName, lpCommandLine, lpProcessAttributes, lpThreadAttributes,
        bInheritHandles, flags, lpEnvironment, lpCurrentDirectory, lpStartupInfo, lpProcessInformation
    );
    DWORD firstErr = (ok || !pGle) ? 0 : pGle();
    /* Chromium/Electron/VS Code pass Win10-only PROC_THREAD_ATTRIBUTE_MITIGATION_POLICY bits
     * via EXTENDED_STARTUPINFO_PRESENT, and Firefox 2026 passes CREATE_BREAKAWAY_FROM_JOB
     * (0x01000000) which fails with ERROR_ACCESS_DENIED (5) inside non-breakaway Job Objects.
     * Strip those flags and retry cleanly with plain STARTUPINFOW! */
    int retried = 0;
    DWORD secondErr = 0;
    if (!ok && ((flags & EXTENDED_STARTUPINFO_PRESENT) || (flags & CREATE_BREAKAWAY_FROM_JOB)) && lpStartupInfo) {
        STARTUPINFOW plainSi;
        WbMemCopy(&plainSi, lpStartupInfo, sizeof(STARTUPINFOW));
        plainSi.cb = sizeof(STARTUPINFOW);
        DWORD plainFlags = flags & ~(EXTENDED_STARTUPINFO_PRESENT | CREATE_BREAKAWAY_FROM_JOB);
        retried = 1;
        ok = g_OrigCreateProcessW(
            lpApplicationName, lpCommandLine, lpProcessAttributes, lpThreadAttributes,
            bInheritHandles, plainFlags, lpEnvironment, lpCurrentDirectory, &plainSi, lpProcessInformation
        );
        secondErr = (ok || !pGle) ? 0 : pGle();
    }
    wchar_t te[8];
    if (WbGetEnvVarW(WB_ENV_TRACE_W, te, 8) && te[0] == L'1') {
        HANDLE hStdErr = NULL;
        HMODULE hK32Tmp = WbFindLoadedModuleW(L"kernel32.dll");
        if (hK32Tmp) {
            typedef HANDLE (WINAPI *PFN_GSH)(DWORD);
            typedef BOOL   (WINAPI *PFN_WF)(HANDLE, LPCVOID, DWORD, LPDWORD, LPVOID);
            PFN_GSH pGsh = (PFN_GSH)WbGetModuleExportA(hK32Tmp, "GetStdHandle");
            PFN_WF  pWf  = (PFN_WF)WbGetModuleExportA(hK32Tmp, "WriteFile");
            if (pGsh && pWf) {
                hStdErr = pGsh((DWORD)-12);
                if (hStdErr && hStdErr != (HANDLE)(LONG_PTR)-1) {
                    char msg[192];
                    int pos = 0;
                    const char* pfx = "[WB-CPW] ok=";
                    while (*pfx) msg[pos++] = *pfx++;
                    msg[pos++] = ok ? '1' : '0';
                    const char* s1 = " flags=0x";
                    while (*s1) msg[pos++] = *s1++;
                    const char hex[] = "0123456789ABCDEF";
                    for (int sh = 28; sh >= 0; sh -= 4) msg[pos++] = hex[(flags >> sh) & 0xF];
                    const char* s2 = " e1=";
                    while (*s2) msg[pos++] = *s2++;
                    for (int sh = 28; sh >= 0; sh -= 4) msg[pos++] = hex[(firstErr >> sh) & 0xF];
                    if (retried) {
                        const char* s3 = " retry=1 e2=";
                        while (*s3) msg[pos++] = *s3++;
                        for (int sh = 28; sh >= 0; sh -= 4) msg[pos++] = hex[(secondErr >> sh) & 0xF];
                    }
                    msg[pos++] = '\r'; msg[pos++] = '\n';
                    DWORD bw = 0;
                    pWf(hStdErr, msg, (DWORD)pos, &bw, NULL);
                }
            }
        }
    }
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
        }
        if (!callerWantedSuspended && pResume) {
            pResume(lpProcessInformation->hThread);
        }
    }
    return TRUE;
}

/* Match exact DLL name OR wildcard kernel/api-ms-win-core-* group so modern Rust,
 * Chromium, Electron, Qt6, and .NET binaries importing GetProcAddress/LoadLibrary/VerifyVersionInfo
 * from api-ms-win-core-libraryloader-* or kernelbase.dll are hooked automatically! */
static int WbImportDllMatches(const char* curDll, const char* pattern) {
    if (WbStrICmpA(curDll, pattern) == 0) return 1;
    if (WbStrICmpA(pattern, "kernel32.dll") == 0) {
        if (WbStrICmpA(curDll, "kernelbase.dll") == 0) return 1;
        const char* prefix = "api-ms-win-core-";
        for (size_t i = 0; prefix[i] != '\0'; ++i) {
            char a = curDll[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a + ('a' - 'A'));
            if (a != prefix[i]) return 0;
        }
        return 1;
    }
    return 0;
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
    int totalPatched = 0;
    for (; desc->Name != 0; ++desc) {
        const char* curDll = (const char*)(base + desc->Name);
        if (!WbImportDllMatches(curDll, importDll)) continue;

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
                    totalPatched++;
                }
            }
        }
    }
    return totalPatched;
}

static int WbContainsPathSubstrI(const wchar_t* haystack, const wchar_t* needle) {
    size_t hLen = WbWcsLen(haystack);
    size_t nLen = WbWcsLen(needle);
    if (nLen == 0 || nLen > hLen) return 0;
    for (size_t i = 0; i <= hLen - nLen; ++i) {
        if (WbWcsNICmp(haystack + i, needle, nLen) == 0) return 1;
    }
    return 0;
}

static int WbShouldSkipModuleForIatHook(const wchar_t* fullPath, const wchar_t* baseName) {
    if (!baseName) return 1;
    if (WbWcsNICmp(baseName, L"wb_", 3) == 0) return 1;
    if (WbWcsNICmp(baseName, L"api-ms-", 7) == 0 ||
        WbWcsNICmp(baseName, L"ext-ms-", 7) == 0 ||
        WbWcsNICmp(baseName, L"ucrtbase", 8) == 0 ||
        WbWcsNICmp(baseName, L"vcruntime", 9) == 0 ||
        WbWcsNICmp(baseName, L"msvcp", 5) == 0 ||
        WbWcsNICmp(baseName, L"concrt", 6) == 0) return 1;
    if (WbWcsICmp(baseName, L"ntdll.dll") == 0 ||
        WbWcsICmp(baseName, L"kernel32.dll") == 0 ||
        WbWcsICmp(baseName, L"kernelbase.dll") == 0) return 1;
    /* NEVER IAT-hook Windows OS system DLLs (bcrypt, combase, rpcrt4, advapi32, etc.) */
    if (fullPath && (
        WbContainsPathSubstrI(fullPath, L"\\windows\\system32\\") ||
        WbContainsPathSubstrI(fullPath, L"\\windows\\syswow64\\") ||
        WbContainsPathSubstrI(fullPath, L"\\windows\\winsxs\\"))) {
        return 1;
    }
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

/* Lazy zero-LoaderLock trampolines for D2D1 1.3, DWrite 5, DXGI 1.4-1.6 & AF_UNIX (never load DLLs inside DllMain!) */
static LONG WINAPI WbLazyCreateDXGIFactory1(const void* riid, void** out) {
    typedef LONG (WINAPI *PFN_DXGI1)(const void*, void**);
    HMODULE h = WbLoadShimByIndex(5);
    PFN_DXGI1 fn = h ? (PFN_DXGI1)WbGetModuleExportA(h, "CreateDXGIFactory1") : NULL;
    return fn ? fn(riid, out) : (LONG)0x80004001L;
}
static LONG WINAPI WbLazyCreateDXGIFactory2(UINT flags, const void* riid, void** out) {
    typedef LONG (WINAPI *PFN_DXGI2)(UINT, const void*, void**);
    HMODULE h = WbLoadShimByIndex(5);
    PFN_DXGI2 fn = h ? (PFN_DXGI2)WbGetModuleExportA(h, "CreateDXGIFactory2") : NULL;
    return fn ? fn(flags, riid, out) : (LONG)0x80004001L;
}
static LONG WINAPI WbLazyD2D1CreateFactory(DWORD type, const void* riid, const void* opts, void** out) {
    typedef LONG (WINAPI *PFN_D2D)(DWORD, const void*, const void*, void**);
    HMODULE h = WbLoadShimByIndex(6);
    PFN_D2D fn = h ? (PFN_D2D)WbGetModuleExportA(h, "D2D1CreateFactory") : NULL;
    return fn ? fn(type, riid, opts, out) : (LONG)0x80004001L;
}
static LONG WINAPI WbLazyDWriteCreateFactory(DWORD type, const void* riid, void** out) {
    typedef LONG (WINAPI *PFN_DW)(DWORD, const void*, void**);
    HMODULE h = WbLoadShimByIndex(6);
    PFN_DW fn = h ? (PFN_DW)WbGetModuleExportA(h, "DWriteCreateFactory") : NULL;
    return fn ? fn(type, riid, out) : (LONG)0x80004001L;
}
static ULONG_PTR WINAPI WbLazySocket(int af, int type, int proto) {
    typedef ULONG_PTR (WINAPI *PFN_S)(int, int, int);
    HMODULE h = WbLoadShimByIndex(4);
    PFN_S fn = h ? (PFN_S)WbGetModuleExportA(h, "WbAfUnixSocket") : NULL;
    return fn ? fn(af, type, proto) : (ULONG_PTR)-1;
}
static ULONG_PTR WINAPI WbLazyWSASocketW(int af, int type, int proto, void* info, DWORD g, DWORD flags) {
    typedef ULONG_PTR (WINAPI *PFN_WS)(int, int, int, void*, DWORD, DWORD);
    HMODULE h = WbLoadShimByIndex(4);
    PFN_WS fn = h ? (PFN_WS)WbGetModuleExportA(h, "WbAfUnixWSASocketW") : NULL;
    return fn ? fn(af, type, proto, info, g, flags) : (ULONG_PTR)-1;
}
static int WINAPI WbLazyBind(ULONG_PTR s, const void* n, int l) {
    typedef int (WINAPI *PFN_B)(ULONG_PTR, const void*, int);
    HMODULE h = WbLoadShimByIndex(4); PFN_B fn = h ? (PFN_B)WbGetModuleExportA(h, "WbAfUnixBind") : NULL;
    return fn ? fn(s, n, l) : -1;
}
static int WINAPI WbLazyListen(ULONG_PTR s, int b) {
    typedef int (WINAPI *PFN_L)(ULONG_PTR, int);
    HMODULE h = WbLoadShimByIndex(4); PFN_L fn = h ? (PFN_L)WbGetModuleExportA(h, "WbAfUnixListen") : NULL;
    return fn ? fn(s, b) : -1;
}
static ULONG_PTR WINAPI WbLazyAccept(ULONG_PTR s, void* a, int* l) {
    typedef ULONG_PTR (WINAPI *PFN_A)(ULONG_PTR, void*, int*);
    HMODULE h = WbLoadShimByIndex(4); PFN_A fn = h ? (PFN_A)WbGetModuleExportA(h, "WbAfUnixAccept") : NULL;
    return fn ? fn(s, a, l) : (ULONG_PTR)-1;
}
static int WINAPI WbLazyConnect(ULONG_PTR s, const void* n, int l) {
    typedef int (WINAPI *PFN_C)(ULONG_PTR, const void*, int);
    HMODULE h = WbLoadShimByIndex(4); PFN_C fn = h ? (PFN_C)WbGetModuleExportA(h, "WbAfUnixConnect") : NULL;
    return fn ? fn(s, n, l) : -1;
}
static int WINAPI WbLazySend(ULONG_PTR s, const char* b, int l, int f) {
    typedef int (WINAPI *PFN_SD)(ULONG_PTR, const char*, int, int);
    HMODULE h = WbLoadShimByIndex(4); PFN_SD fn = h ? (PFN_SD)WbGetModuleExportA(h, "WbAfUnixSend") : NULL;
    return fn ? fn(s, b, l, f) : -1;
}
static int WINAPI WbLazyRecv(ULONG_PTR s, char* b, int l, int f) {
    typedef int (WINAPI *PFN_RV)(ULONG_PTR, char*, int, int);
    HMODULE h = WbLoadShimByIndex(4); PFN_RV fn = h ? (PFN_RV)WbGetModuleExportA(h, "WbAfUnixRecv") : NULL;
    return fn ? fn(s, b, l, f) : -1;
}
static int WINAPI WbLazyWSASend(ULONG_PTR s, void* b, DWORD c, LPDWORD n, DWORD f, void* ov, void* cb) {
    typedef int (WINAPI *PFN_WSD)(ULONG_PTR, void*, DWORD, LPDWORD, DWORD, void*, void*);
    HMODULE h = WbLoadShimByIndex(4); PFN_WSD fn = h ? (PFN_WSD)WbGetModuleExportA(h, "WbAfUnixWSASend") : NULL;
    return fn ? fn(s, b, c, n, f, ov, cb) : -1;
}
static int WINAPI WbLazyWSARecv(ULONG_PTR s, void* b, DWORD c, LPDWORD n, LPDWORD f, void* ov, void* cb) {
    typedef int (WINAPI *PFN_WRV)(ULONG_PTR, void*, DWORD, LPDWORD, LPDWORD, void*, void*);
    HMODULE h = WbLoadShimByIndex(4); PFN_WRV fn = h ? (PFN_WRV)WbGetModuleExportA(h, "WbAfUnixWSARecv") : NULL;
    return fn ? fn(s, b, c, n, f, ov, cb) : -1;
}
static int WINAPI WbLazyShutdown(ULONG_PTR s, int how) {
    typedef int (WINAPI *PFN_SH)(ULONG_PTR, int);
    HMODULE h = WbLoadShimByIndex(4); PFN_SH fn = h ? (PFN_SH)WbGetModuleExportA(h, "WbAfUnixShutdown") : NULL;
    return fn ? fn(s, how) : -1;
}
static int WINAPI WbLazyCloseSocket(ULONG_PTR s) {
    typedef int (WINAPI *PFN_CL)(ULONG_PTR);
    HMODULE h = WbLoadShimByIndex(4); PFN_CL fn = h ? (PFN_CL)WbGetModuleExportA(h, "WbAfUnixCloseSocket") : NULL;
    return fn ? fn(s) : -1;
}

static void WbHookSingleModule(HMODULE mod) {
    if (!mod) return;
    if (!g_OrigGetFileVersionInfoW || !g_OrigVerQueryValueW) {
        HMODULE hVer = WbFindLoadedModuleW(L"version.dll");
        if (hVer) {
            if (!g_OrigGetFileVersionInfoW) g_OrigGetFileVersionInfoW = (PFN_GetFileVersionInfoW)WbGetModuleExportA(hVer, "GetFileVersionInfoW");
            if (!g_OrigVerQueryValueW)      g_OrigVerQueryValueW      = (PFN_VerQueryValueW)WbGetModuleExportA(hVer, "VerQueryValueW");
        }
    }
    /* Always honor WbShouldSkipModuleForIatHook (skips System32, SysWOW64, WinSxS, wb_*, CRT, ntdll/k32) */
    WB_PEB* peb = WbGetPeb();
    if (!peb || !peb->Ldr) return;
    LIST_ENTRY* head = &peb->Ldr->InLoadOrderModuleList;
    LIST_ENTRY* cur  = head->Flink;
    while (cur && cur != head) {
        WB_LDR_DATA_TABLE_ENTRY* e = CONTAINING_RECORD(cur, WB_LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        if ((HMODULE)e->DllBase == mod) {
            if (WbShouldSkipModuleForIatHook(e->FullDllName.Buffer, e->BaseDllName.Buffer)) return;
            break;
        }
        cur = cur->Flink;
    }
    int hits = 0;
    hits += WbHookPatchIat(mod, "kernel32.dll", "LoadLibraryW",       (void*)WbHookedLoadLibraryW,       (void**)&g_OrigLoadLibraryW);
    hits += WbHookPatchIat(mod, "kernel32.dll", "LoadLibraryExW",     (void*)WbHookedLoadLibraryExW,     (void**)&g_OrigLoadLibraryExW);
    hits += WbHookPatchIat(mod, "kernel32.dll", "LoadLibraryA",       (void*)WbHookedLoadLibraryA,       (void**)&g_OrigLoadLibraryA);
    hits += WbHookPatchIat(mod, "kernel32.dll", "LoadLibraryExA",     (void*)WbHookedLoadLibraryExA,     (void**)&g_OrigLoadLibraryExA);
    hits += WbHookPatchIat(mod, "kernel32.dll", "GetProcAddress",     (void*)WbHookedGetProcAddress,     (void**)&g_OrigGetProcAddress);
    hits += WbHookPatchIat(mod, "kernel32.dll", "VirtualAlloc",       (void*)WbHookedVirtualAlloc,       (void**)&g_OrigVirtualAlloc);
    hits += WbHookPatchIat(mod, "kernel32.dll", "VirtualProtect",     (void*)WbHookedVirtualProtect,     (void**)&g_OrigVirtualProtect);
    hits += WbHookPatchIat(mod, "kernel32.dll", "CreateProcessW",     (void*)WbHookedCreateProcessW,     (void**)&g_OrigCreateProcessW);
    hits += WbHookPatchIat(mod, "kernel32.dll", "UpdateProcThreadAttribute", (void*)WbHookedUpdateProcThreadAttribute, (void**)&g_OrigUpdateProcThreadAttribute);
    hits += WbHookPatchIat(mod, "kernel32.dll", "IsProcessorFeaturePresent", (void*)WbHookedIsProcessorFeaturePresent, (void**)&g_OrigIsProcessorFeaturePresent);
    hits += WbHookPatchIat(mod, "kernel32.dll", "GetVersionExW",      (void*)WbHookedGetVersionExW,      NULL);
    hits += WbHookPatchIat(mod, "kernel32.dll", "GetVersionExA",      (void*)WbHookedGetVersionExA,      NULL);
    hits += WbHookPatchIat(mod, "kernel32.dll", "GetVersion",         (void*)WbHookedGetVersion,         NULL);
    hits += WbHookPatchIat(mod, "kernel32.dll", "VerifyVersionInfoW", (void*)WbHookedVerifyVersionInfoW, NULL);
    hits += WbHookPatchIat(mod, "kernel32.dll", "VerifyVersionInfoA", (void*)WbHookedVerifyVersionInfoA, NULL);
    hits += WbHookPatchIat(mod, "ntdll.dll",    "RtlGetVersion",       (void*)WbHookedRtlGetVersion,       NULL);
    hits += WbHookPatchIat(mod, "ntdll.dll",    "RtlVerifyVersionInfo",(void*)WbHookedRtlVerifyVersionInfo, NULL);
    hits += WbHookPatchIat(mod, "version.dll",  "GetFileVersionInfoW", (void*)WbHookedGetFileVersionInfoW,  (void**)&g_OrigGetFileVersionInfoW);
    hits += WbHookPatchIat(mod, "version.dll",  "VerQueryValueW",      (void*)WbHookedVerQueryValueW,       (void**)&g_OrigVerQueryValueW);
    hits += WbHookPatchIat(mod, "user32.dll",   "GetKBCodePage",       (void*)WbHookedGetDpiForWindowSentinel, NULL);
    hits += WbHookPatchIat(mod, "user32.dll",   "OemKeyScan",          (void*)WbHookedGetDpiForSystemSentinel, NULL);
    hits += WbHookPatchIat(mod, "kernel32.dll", "GlobalFix",           (void*)WbHookedGetSystemCpuSetInfoSentinel, NULL);

    /* On real Win7/Win8.1, install zero-LoaderLock lazy trampolines for DXGI 1.4-1.6, D2D1 1.3, DWrite 5 & AF_UNIX! */
    if (g_WbHostOs != WB_HOST_WIN10_PLUS) {
        hits += WbHookPatchIat(mod, "dxgi.dll",   "CreateDXGIFactory1",  (void*)WbLazyCreateDXGIFactory1,  NULL);
        hits += WbHookPatchIat(mod, "dxgi.dll",   "CreateDXGIFactory2",  (void*)WbLazyCreateDXGIFactory2,  NULL);
        hits += WbHookPatchIat(mod, "d2d1.dll",   "D2D1CreateFactory",   (void*)WbLazyD2D1CreateFactory,   NULL);
        hits += WbHookPatchIat(mod, "dwrite.dll", "DWriteCreateFactory", (void*)WbLazyDWriteCreateFactory, NULL);
        hits += WbHookPatchIat(mod, "ws2_32.dll", "socket",              (void*)WbLazySocket,              NULL);
        hits += WbHookPatchIat(mod, "ws2_32.dll", "WSASocketW",          (void*)WbLazyWSASocketW,          NULL);
        hits += WbHookPatchIat(mod, "ws2_32.dll", "bind",                (void*)WbLazyBind,                NULL);
        hits += WbHookPatchIat(mod, "ws2_32.dll", "listen",              (void*)WbLazyListen,              NULL);
        hits += WbHookPatchIat(mod, "ws2_32.dll", "accept",              (void*)WbLazyAccept,              NULL);
        hits += WbHookPatchIat(mod, "ws2_32.dll", "connect",             (void*)WbLazyConnect,             NULL);
        hits += WbHookPatchIat(mod, "ws2_32.dll", "send",                (void*)WbLazySend,                NULL);
        hits += WbHookPatchIat(mod, "ws2_32.dll", "recv",                (void*)WbLazyRecv,                NULL);
        hits += WbHookPatchIat(mod, "ws2_32.dll", "WSASend",             (void*)WbLazyWSASend,             NULL);
        hits += WbHookPatchIat(mod, "ws2_32.dll", "WSARecv",             (void*)WbLazyWSARecv,             NULL);
        hits += WbHookPatchIat(mod, "ws2_32.dll", "shutdown",            (void*)WbLazyShutdown,            NULL);
        hits += WbHookPatchIat(mod, "ws2_32.dll", "closesocket",         (void*)WbLazyCloseSocket,         NULL);
    }
    if (hits > 0) {
        g_Stats.iat_modules_hooked++;
    }
}

WB_LOADER_API uint32_t __stdcall WbHookCurrentProcess(void) {
    if (!g_OrigLoadLibraryW)   g_OrigLoadLibraryW   = (PFN_LoadLibraryW)WbResolveKernelExport("LoadLibraryW");
    if (!g_OrigLoadLibraryExW) g_OrigLoadLibraryExW = (PFN_LoadLibraryExW)WbResolveKernelExport("LoadLibraryExW");
    if (!g_OrigLoadLibraryA)   g_OrigLoadLibraryA   = (PFN_LoadLibraryA)WbResolveKernelExport("LoadLibraryA");
    if (!g_OrigLoadLibraryExA) g_OrigLoadLibraryExA = (PFN_LoadLibraryExA)WbResolveKernelExport("LoadLibraryExA");
    if (!g_OrigGetProcAddress) g_OrigGetProcAddress = (PFN_GetProcAddress)WbResolveKernelExport("GetProcAddress");
    if (!g_OrigVirtualAlloc)   g_OrigVirtualAlloc   = (PFN_VirtualAlloc)WbResolveKernelExport("VirtualAlloc");
    if (!g_OrigVirtualProtect) g_OrigVirtualProtect = (PFN_VirtualProtect)WbResolveKernelExport("VirtualProtect");
    if (!g_OrigCreateProcessW) g_OrigCreateProcessW = (PFN_CreateProcessW)WbResolveKernelExport("CreateProcessW");
    if (!g_OrigUpdateProcThreadAttribute) g_OrigUpdateProcThreadAttribute = (PFN_UpdateProcThreadAttribute)WbResolveKernelExport("UpdateProcThreadAttribute");
    if (!g_OrigIsProcessorFeaturePresent) g_OrigIsProcessorFeaturePresent = (PFN_IsProcessorFeaturePresent)WbResolveKernelExport("IsProcessorFeaturePresent");

    WB_PEB* peb = WbGetPeb();
    if (!peb || !peb->Ldr) return 0;

    uint32_t before = g_Stats.iat_thunks_patched;
    LIST_ENTRY* head = &peb->Ldr->InLoadOrderModuleList;
    LIST_ENTRY* cur  = head->Flink;
    while (cur && cur != head) {
        WB_LDR_DATA_TABLE_ENTRY* entry = CONTAINING_RECORD(cur, WB_LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        HMODULE mod = (HMODULE)entry->DllBase;
        if (mod && !WbShouldSkipModuleForIatHook(entry->FullDllName.Buffer, entry->BaseDllName.Buffer)) {
            WbHookSingleModule(mod);
        }
        cur = cur->Flink;
    }
    return g_Stats.iat_thunks_patched - before;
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

/* ============================================================================
 * Global LdrRegisterDllNotification Auto-Hooker (WinBridge v2.2.0)
 * Automatically hooks EVERY non-system DLL loaded anywhere in the process —
 * static imports, delay-loads, COM, .NET P/Invoke, Rust libloading, Qt plugins,
 * Python .pyd, and Vulkan ICDs — 100% global with zero app-specific hacks!
 * ============================================================================ */
typedef struct _WB_LDR_DLL_LOADED_NOTIFICATION_DATA {
    ULONG              Flags;
    WB_UNICODE_STRING* FullDllName;
    WB_UNICODE_STRING* BaseDllName;
    PVOID              DllBase;
    ULONG              SizeOfImage;
} WB_LDR_DLL_LOADED_NOTIFICATION_DATA;

typedef union _WB_LDR_DLL_NOTIFICATION_DATA {
    WB_LDR_DLL_LOADED_NOTIFICATION_DATA Loaded;
    WB_LDR_DLL_LOADED_NOTIFICATION_DATA Unloaded;
} WB_LDR_DLL_NOTIFICATION_DATA;

typedef VOID (CALLBACK *PFN_WbLdrDllNotification)(
    ULONG NotificationReason,
    const WB_LDR_DLL_NOTIFICATION_DATA* NotificationData,
    PVOID Context
);
typedef LONG (NTAPI *PFN_LdrRegisterDllNotification)(
    ULONG Flags,
    PFN_WbLdrDllNotification NotificationFunction,
    PVOID Context,
    PVOID* Cookie
);

static PVOID g_DllNotifCookie = NULL;

static VOID CALLBACK WbOnDllNotification(
    ULONG NotificationReason,
    const WB_LDR_DLL_NOTIFICATION_DATA* NotificationData,
    PVOID Context
) {
    (void)Context;
    /* LDR_DLL_NOTIFICATION_REASON_LOADED == 1 */
    if (NotificationReason == 1 && NotificationData && NotificationData->Loaded.DllBase) {
        const wchar_t* full = NotificationData->Loaded.FullDllName ? NotificationData->Loaded.FullDllName->Buffer : NULL;
        const wchar_t* base = NotificationData->Loaded.BaseDllName ? NotificationData->Loaded.BaseDllName->Buffer : NULL;
        if (!WbShouldSkipModuleForIatHook(full, base)) {
            if (_InterlockedCompareExchange(&g_HookReentrant, 1, 0) == 0) {
                WbHookSingleModule((HMODULE)NotificationData->Loaded.DllBase);
                g_HookReentrant = 0;
            }
        }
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
        if (!g_DllNotifCookie) {
            PFN_LdrRegisterDllNotification pReg =
                (PFN_LdrRegisterDllNotification)WbGetNtdllProc("LdrRegisterDllNotification");
            if (pReg && NT_SUCCESS(pReg(0, WbOnDllNotification, NULL, &g_DllNotifCookie))) {
                WbLogEvent(WB_LOG_INFO, "hooks", "Global LdrRegisterDllNotification auto-hooker armed");
            }
        }
    }
}
