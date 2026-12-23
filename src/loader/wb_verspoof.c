/*
 * WinBridge — Caller-Aware Version Spoofing Engine
 * Author: Ervin (2026) | License: MIT
 *
 * Solves VxKex's notorious File Open/Save (Ctrl+S) dialog crash by inspecting
 * the caller's module path: application modules see spoofed Win10/Win11 while
 * Windows system UI/Shell DLLs (comdlg32, shell32, uxtheme, etc.) receive the
 * authentic host OS version (6.1.7601 or 6.3.9600).
 */

#include "wb_loader_internal.h"

static const wchar_t* const kSystemUiModules[] = {
    L"comdlg32.dll",
    L"shell32.dll",
    L"uxtheme.dll",
    L"comctl32.dll",
    L"gdi32.dll",
    L"user32.dll",
    L"ole32.dll",
    L"dwmapi.dll",
    L"explorerframe.dll",
    L"propsys.dll",
    L"dui70.dll",
    L"duser.dll",
    L"shlwapi.dll"
};

static int WbContainsSubstrI(const wchar_t* haystack, const wchar_t* needle) {
    size_t hLen = WbWcsLen(haystack);
    size_t nLen = WbWcsLen(needle);
    if (nLen == 0 || nLen > hLen) return 0;
    for (size_t i = 0; i <= hLen - nLen; ++i) {
        if (WbWcsNICmp(haystack + i, needle, nLen) == 0) return 1;
    }
    return 0;
}

static const wchar_t* WbBaseNameW(const wchar_t* fullPath) {
    const wchar_t* last = fullPath;
    if (!fullPath) return L"";
    for (const wchar_t* p = fullPath; *p != L'\0'; ++p) {
        if (*p == L'\\' || *p == L'/') last = p + 1;
    }
    return last;
}

WB_LOADER_API int __stdcall WbIsSystemModulePathW(const wchar_t* fullPath) {
    if (!fullPath || fullPath[0] == L'\0') return 0;

    int inWindowsSysDir =
        WbContainsSubstrI(fullPath, L"\\windows\\system32\\") ||
        WbContainsSubstrI(fullPath, L"\\windows\\syswow64\\") ||
        WbContainsSubstrI(fullPath, L"\\windows\\winsxs\\");

    const wchar_t* base = WbBaseNameW(fullPath);
    for (size_t i = 0; i < sizeof(kSystemUiModules) / sizeof(kSystemUiModules[0]); ++i) {
        if (WbWcsICmp(base, kSystemUiModules[i]) == 0) {
            return inWindowsSysDir ? 1 : 0;
        }
    }
    return 0;
}

/* Walk PEB->Ldr->InLoadOrderModuleList to resolve caller module with zero extra imports */
WB_LOADER_API int __stdcall WbIsSystemCaller(const void* callerAddress) {
    if (!callerAddress) return 0;
    WB_PEB* peb = WbGetPeb();
    if (!peb || !peb->Ldr) return 0;

    ULONG_PTR addr = (ULONG_PTR)callerAddress;
    LIST_ENTRY* head = &peb->Ldr->InLoadOrderModuleList;
    LIST_ENTRY* cur  = head->Flink;

    while (cur && cur != head) {
        WB_LDR_DATA_TABLE_ENTRY* entry = CONTAINING_RECORD(cur, WB_LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        ULONG_PTR base = (ULONG_PTR)entry->DllBase;
        ULONG_PTR end  = base + (ULONG_PTR)entry->SizeOfImage;
        if (base != 0 && addr >= base && addr < end) {
            if (entry->FullDllName.Buffer) {
                return WbIsSystemModulePathW(entry->FullDllName.Buffer);
            }
            return 0;
        }
        cur = cur->Flink;
    }
    return 0;
}

static void WbFillHostVersion(WB_OS_VERSION_INFO* outInfo) {
    uint32_t host = WbGetHostOs();
    uint32_t delta = WbGetActiveDeltaMask();
    if (delta & WB_DELTA_SIMULATED) {
        if (host == WB_HOST_WIN7_SP1) {
            outInfo->major = 6; outInfo->minor = 1; outInfo->build = 7601;
            outInfo->platform_id = 2; outInfo->sp_major = 1; outInfo->sp_minor = 0;
            return;
        }
        if (host == WB_HOST_WIN81) {
            outInfo->major = 6; outInfo->minor = 3; outInfo->build = 9600;
            outInfo->platform_id = 2; outInfo->sp_major = 0; outInfo->sp_minor = 0;
            return;
        }
    }
    *outInfo = g_WbRealHostVer;
}

static void WbFillSpoofedVersion(WB_OS_VERSION_INFO* outInfo) {
    uint32_t target = WbGetTargetSpoofOs();
    if (target == WB_TARGET_WIN11_24H2) {
        outInfo->major = 10; outInfo->minor = 0; outInfo->build = 26100;
        outInfo->platform_id = 2; outInfo->sp_major = 0; outInfo->sp_minor = 0;
    } else if (target == WB_TARGET_WIN10_22H2) {
        outInfo->major = 10; outInfo->minor = 0; outInfo->build = 19045;
        outInfo->platform_id = 2; outInfo->sp_major = 0; outInfo->sp_minor = 0;
    } else {
        WbFillHostVersion(outInfo);
    }
}

WB_LOADER_API void __stdcall WbGetEffectiveVersion(const void* callerAddress, WB_OS_VERSION_INFO* outInfo) {
    if (!outInfo) return;
    if ((WbGetActiveFlags() & WB_FLAG_CALLER_AWARE_SPOOF) && WbIsSystemCaller(callerAddress)) {
        WbFillHostVersion(outInfo);
        WbLogEvent(WB_LOG_TRACE, "verspoof", "System UI/Shell caller detected — returning authentic host OS version");
        return;
    }
    WbFillSpoofedVersion(outInfo);
}

WB_LOADER_API void __stdcall WbGetEffectiveVersionForModuleW(const wchar_t* callerModulePath, WB_OS_VERSION_INFO* outInfo) {
    if (!outInfo) return;
    if ((WbGetActiveFlags() & WB_FLAG_CALLER_AWARE_SPOOF) && WbIsSystemModulePathW(callerModulePath)) {
        WbFillHostVersion(outInfo);
        return;
    }
    WbFillSpoofedVersion(outInfo);
}

WB_LOADER_API int32_t __stdcall WbSpoofRtlGetVersion(void* rtlOsVersionInfo, const void* callerAddress) {
    if (!rtlOsVersionInfo) return (int32_t)0xC000000DL; /* STATUS_INVALID_PARAMETER */

    RTL_OSVERSIONINFOW* info = (RTL_OSVERSIONINFOW*)rtlOsVersionInfo;
    WB_OS_VERSION_INFO eff;
    WbGetEffectiveVersion(callerAddress, &eff);

    info->dwMajorVersion = eff.major;
    info->dwMinorVersion = eff.minor;
    info->dwBuildNumber  = eff.build;
    info->dwPlatformId   = eff.platform_id;
    info->szCSDVersion[0] = L'\0';

    if (info->dwOSVersionInfoSize >= sizeof(RTL_OSVERSIONINFOEXW)) {
        RTL_OSVERSIONINFOEXW* ex = (RTL_OSVERSIONINFOEXW*)rtlOsVersionInfo;
        ex->wServicePackMajor = eff.sp_major;
        ex->wServicePackMinor = eff.sp_minor;
        ex->wSuiteMask        = 0x0100; /* VER_SUITE_SINGLEUSERTS */
        ex->wProductType      = 1;      /* VER_NT_WORKSTATION */
    }
    return 0; /* STATUS_SUCCESS */
}
