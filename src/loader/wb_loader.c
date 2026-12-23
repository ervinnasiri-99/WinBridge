/*
 * WinBridge — Early Native Core Loader & OS-Delta Engine (wb_loader.dll)
 * Author: Ervin (2026) | License: MIT
 *
 * Pure ntdll-only DLL (Zero CRT, Zero kernel32.dll dependency) safe for
 * IFEO VerifierDlls early process boot and winbridge-run.exe injection.
 */

#include "wb_loader_internal.h"

/* Satisfy MSVC linker if float codegen ever references _fltused */
int _fltused = 0;

WB_OS_VERSION_INFO g_WbRealHostVer    = { 6, 1, 7601, 2, 1, 0 };
volatile uint32_t  g_WbHostOs         = WB_HOST_UNKNOWN;
volatile uint32_t  g_WbActiveDeltaMask = WB_DELTA_NONE;
volatile uint32_t  g_WbTargetSpoofOs  = WB_TARGET_WIN10_22H2;
volatile uint32_t  g_WbActiveFlags    = WB_FLAGS_DEFAULT;
volatile int       g_WbDriverAvailable = 0;
static volatile long g_WbInitialized  = 0;

/* Zero-CRT memory/string helpers */
void* WbMemCopy(void* dst, const void* src, size_t len) {
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    while (len--) *d++ = *s++;
    return dst;
}

void* WbMemSet(void* dst, int val, size_t len) {
    unsigned char* d = (unsigned char*)dst;
    while (len--) *d++ = (unsigned char)val;
    return dst;
}

/* Provide CRT intrinsic symbols for /NODEFAULTLIB safety */
#pragma function(memcpy, memset)
void* __cdecl memcpy(void* dst, const void* src, size_t len) { return WbMemCopy(dst, src, len); }
void* __cdecl memset(void* dst, int val, size_t len) { return WbMemSet(dst, val, len); }

size_t WbWcsLen(const wchar_t* s) {
    size_t n = 0;
    if (!s) return 0;
    while (s[n] != L'\0') ++n;
    return n;
}

size_t WbStrLen(const char* s) {
    size_t n = 0;
    if (!s) return 0;
    while (s[n] != '\0') ++n;
    return n;
}

wchar_t WbToLowerW(wchar_t c) {
    if (c >= L'A' && c <= L'Z') return (wchar_t)(c + (L'a' - L'A'));
    return c;
}

int WbWcsICmp(const wchar_t* a, const wchar_t* b) {
    if (!a && !b) return 0;
    if (!a) return -1;
    if (!b) return 1;
    while (*a && *b) {
        wchar_t ca = WbToLowerW(*a++);
        wchar_t cb = WbToLowerW(*b++);
        if (ca != cb) return (int)ca - (int)cb;
    }
    return (int)WbToLowerW(*a) - (int)WbToLowerW(*b);
}

int WbWcsNICmp(const wchar_t* a, const wchar_t* b, size_t count) {
    size_t i = 0;
    if (!a || !b) return (a == b) ? 0 : (a ? 1 : -1);
    for (i = 0; i < count; ++i) {
        wchar_t ca = WbToLowerW(a[i]);
        wchar_t cb = WbToLowerW(b[i]);
        if (ca != cb) return (int)ca - (int)cb;
        if (ca == L'\0') return 0;
    }
    return 0;
}

void WbWcsCopy(wchar_t* dst, size_t dstChars, const wchar_t* src) {
    size_t i = 0;
    if (!dst || dstChars == 0) return;
    if (!src) { dst[0] = L'\0'; return; }
    while (i + 1 < dstChars && src[i] != L'\0') {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = L'\0';
}

void WbStrCopy(char* dst, size_t dstChars, const char* src) {
    size_t i = 0;
    if (!dst || dstChars == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    while (i + 1 < dstChars && src[i] != '\0') {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

static int WbStrCmpA(const char* a, const char* b) {
    while (*a && *b && *a == *b) { ++a; ++b; }
    return (unsigned char)*a - (unsigned char)*b;
}

/* Dynamically resolve any ntdll.dll export via PEB->Ldr without SDK lib dependencies */
PVOID WbGetNtdllProc(const char* procName) {
    WB_PEB* peb = WbGetPeb();
    if (!peb || !peb->Ldr || !procName) return NULL;

    LIST_ENTRY* head = &peb->Ldr->InLoadOrderModuleList;
    LIST_ENTRY* cur = head->Flink;
    HMODULE ntdllBase = NULL;

    while (cur && cur != head) {
        WB_LDR_DATA_TABLE_ENTRY* entry = CONTAINING_RECORD(cur, WB_LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        if (entry->BaseDllName.Buffer && WbWcsICmp(entry->BaseDllName.Buffer, L"ntdll.dll") == 0) {
            ntdllBase = (HMODULE)entry->DllBase;
            break;
        }
        cur = cur->Flink;
    }
    if (!ntdllBase) return NULL;

    BYTE* base = (BYTE*)ntdllBase;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return NULL;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return NULL;

    DWORD expRva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
    if (!expRva) return NULL;

    IMAGE_EXPORT_DIRECTORY* exp = (IMAGE_EXPORT_DIRECTORY*)(base + expRva);
    DWORD* names = (DWORD*)(base + exp->AddressOfNames);
    WORD* ords   = (WORD*)(base + exp->AddressOfNameOrdinals);
    DWORD* funcs = (DWORD*)(base + exp->AddressOfFunctions);

    for (DWORD i = 0; i < exp->NumberOfNames; ++i) {
        const char* curName = (const char*)(base + names[i]);
        if (WbStrCmpA(curName, procName) == 0) {
            return (PVOID)(base + funcs[ords[i]]);
        }
    }
    return NULL;
}

/* Read environment variable directly from PEB->ProcessParameters->Environment */
int WbGetEnvVarW(const wchar_t* name, wchar_t* outBuf, size_t outChars) {
    WB_PEB* peb = WbGetPeb();
    if (!peb || !peb->ProcessParameters || !peb->ProcessParameters->Environment) return 0;
    if (!name || !outBuf || outChars == 0) return 0;

    size_t nameLen = WbWcsLen(name);
    const wchar_t* env = (const wchar_t*)peb->ProcessParameters->Environment;
    while (*env != L'\0') {
        size_t entryLen = WbWcsLen(env);
        if (entryLen > nameLen && env[nameLen] == L'=' && WbWcsNICmp(env, name, nameLen) == 0) {
            WbWcsCopy(outBuf, outChars, env + nameLen + 1);
            return 1;
        }
        env += entryLen + 1;
    }
    return 0;
}

static uint32_t WbComputeDeltaMask(uint32_t hostOs, int simulated) {
    uint32_t mask = WB_DELTA_NONE;
    if (hostOs == WB_HOST_WIN7_SP1) {
        mask = WB_DELTA_NT61_TO_63 | WB_DELTA_NT63_TO_100;
    } else if (hostOs == WB_HOST_WIN81) {
        mask = WB_DELTA_NT63_TO_100;
    }
    if (simulated) {
        mask |= WB_DELTA_SIMULATED;
    }
    return mask;
}

static void WbProbeHostOs(void) {
    typedef LONG (__stdcall *PFN_RtlGetVersion)(RTL_OSVERSIONINFOEXW*);
    PFN_RtlGetVersion pRtlGetVersion = (PFN_RtlGetVersion)WbGetNtdllProc("RtlGetVersion");

    RTL_OSVERSIONINFOEXW osvi;
    WbMemSet(&osvi, 0, sizeof(osvi));
    osvi.dwOSVersionInfoSize = sizeof(osvi);

    if (pRtlGetVersion && NT_SUCCESS(pRtlGetVersion(&osvi))) {
        g_WbRealHostVer.major       = osvi.dwMajorVersion;
        g_WbRealHostVer.minor       = osvi.dwMinorVersion;
        g_WbRealHostVer.build       = osvi.dwBuildNumber;
        g_WbRealHostVer.platform_id = osvi.dwPlatformId;
        g_WbRealHostVer.sp_major    = osvi.wServicePackMajor;
        g_WbRealHostVer.sp_minor    = osvi.wServicePackMinor;
    }

    uint32_t detected = WB_HOST_WIN10_PLUS;
    if (g_WbRealHostVer.major == 6 && g_WbRealHostVer.minor <= 1) {
        detected = WB_HOST_WIN7_SP1;
    } else if (g_WbRealHostVer.major == 6 && g_WbRealHostVer.minor <= 3) {
        detected = WB_HOST_WIN81;
    }

    int simulated = 0;
    wchar_t simBuf[32];
    if (WbGetEnvVarW(WB_ENV_SIMULATE_HOST_W, simBuf, 32)) {
        if (WbWcsICmp(simBuf, L"6.1") == 0 || WbWcsICmp(simBuf, L"win7") == 0) {
            detected = WB_HOST_WIN7_SP1;
            simulated = 1;
        } else if (WbWcsICmp(simBuf, L"6.3") == 0 || WbWcsICmp(simBuf, L"win81") == 0 || WbWcsICmp(simBuf, L"8.1") == 0) {
            detected = WB_HOST_WIN81;
            simulated = 1;
        }
    }

    wchar_t targetBuf[32];
    if (WbGetEnvVarW(WB_ENV_TARGET_OS_W, targetBuf, 32)) {
        if (WbWcsICmp(targetBuf, L"win11") == 0) {
            g_WbTargetSpoofOs = WB_TARGET_WIN11_24H2;
        } else if (WbWcsICmp(targetBuf, L"native") == 0) {
            g_WbTargetSpoofOs = WB_TARGET_NATIVE;
        } else {
            g_WbTargetSpoofOs = WB_TARGET_WIN10_22H2;
        }
    }

    wchar_t traceBuf[16];
    if (WbGetEnvVarW(WB_ENV_TRACE_W, traceBuf, 16) && traceBuf[0] == L'1') {
        g_WbActiveFlags |= WB_FLAG_TRACE_LOGGING;
    }

    g_WbHostOs = detected;
    g_WbActiveDeltaMask = WbComputeDeltaMask(detected, simulated);
}

static void WbProbeKernelDriver(void) {
    typedef LONG (__stdcall *PFN_NtOpenFile)(PHANDLE, ACCESS_MASK, WB_OBJECT_ATTRIBUTES*, WB_IO_STATUS_BLOCK*, ULONG, ULONG);
    typedef LONG (__stdcall *PFN_NtClose)(HANDLE);

    PFN_NtOpenFile pNtOpenFile = (PFN_NtOpenFile)WbGetNtdllProc("NtOpenFile");
    PFN_NtClose    pNtClose    = (PFN_NtClose)WbGetNtdllProc("NtClose");
    if (!pNtOpenFile || !pNtClose) {
        g_WbDriverAvailable = 0;
        return;
    }

    static const wchar_t kDevPath[] = L"\\??\\WinBridgeDrv";
    WB_UNICODE_STRING ustr;
    ustr.Buffer = (PWSTR)kDevPath;
    ustr.Length = (USHORT)((sizeof(kDevPath) / sizeof(wchar_t) - 1) * sizeof(wchar_t));
    ustr.MaximumLength = (USHORT)sizeof(kDevPath);

    WB_OBJECT_ATTRIBUTES oa;
    WbMemSet(&oa, 0, sizeof(oa));
    oa.Length = sizeof(oa);
    oa.ObjectName = &ustr;
    oa.Attributes = 0x00000040; /* OBJ_CASE_INSENSITIVE */

    WB_IO_STATUS_BLOCK iosb;
    WbMemSet(&iosb, 0, sizeof(iosb));
    HANDLE hDev = NULL;
    LONG status = pNtOpenFile(&hDev, FILE_READ_DATA | SYNCHRONIZE, &oa, &iosb, FILE_SHARE_READ | FILE_SHARE_WRITE, 0x00000020);
    if (NT_SUCCESS(status) && hDev) {
        g_WbDriverAvailable = 1;
        pNtClose(hDev);
        WbLogEvent(WB_LOG_INFO, "driver", "Connected to optional PatchGuard-safe winbridge.sys driver");
    } else {
        g_WbDriverAvailable = 0;
        WbLogEvent(WB_LOG_INFO, "driver", "Running in pure user-mode (winbridge.sys not loaded)");
    }
}

WB_LOADER_API int __stdcall WbInitialize(void) {
    if (_InterlockedCompareExchange(&g_WbInitialized, 1, 0) != 0) {
        return 1;
    }

    WbLogInit();
    WbProbeHostOs();
    WbProbeKernelDriver();
    WbInstallRuntimeHooks();

    if (g_WbHostOs == WB_HOST_WIN7_SP1) {
        WbLogEvent(WB_LOG_INFO, "loader", "WinBridge v0.1.0 by Ervin initialized — OS-Delta: NT 6.1 -> 6.3 -> 10.0");
    } else if (g_WbHostOs == WB_HOST_WIN81) {
        WbLogEvent(WB_LOG_INFO, "loader", "WinBridge v0.1.0 by Ervin initialized — OS-Delta: NT 6.3 Native + 6.3 -> 10.0");
    } else {
        WbLogEvent(WB_LOG_INFO, "loader", "WinBridge v0.1.0 by Ervin initialized — Host NT 10.0+ (passthrough/test mode)");
    }
    return 1;
}

WB_LOADER_API uint32_t __stdcall WbGetHostOs(void) {
    if (!g_WbInitialized) WbInitialize();
    return g_WbHostOs;
}

WB_LOADER_API uint32_t __stdcall WbGetActiveDeltaMask(void) {
    if (!g_WbInitialized) WbInitialize();
    return g_WbActiveDeltaMask;
}

WB_LOADER_API void __stdcall WbSetSimulatedHostOs(uint32_t hostOs) {
    if (!g_WbInitialized) WbInitialize();
    if (hostOs == WB_HOST_WIN7_SP1 || hostOs == WB_HOST_WIN81) {
        g_WbHostOs = hostOs;
        g_WbActiveDeltaMask = WbComputeDeltaMask(hostOs, 1);
        WbLogEvent(WB_LOG_INFO, "os-delta",
            hostOs == WB_HOST_WIN7_SP1
                ? "Simulated host OS switched to Windows 7 SP1 (NT 6.1)"
                : "Simulated host OS switched to Windows 8.1 (NT 6.3)");
    } else {
        WbProbeHostOs();
    }
}

WB_LOADER_API uint32_t __stdcall WbGetTargetSpoofOs(void) {
    if (!g_WbInitialized) WbInitialize();
    return g_WbTargetSpoofOs;
}

WB_LOADER_API void __stdcall WbSetTargetSpoofOs(uint32_t targetOs) {
    if (!g_WbInitialized) WbInitialize();
    g_WbTargetSpoofOs = targetOs;
}

WB_LOADER_API uint32_t __stdcall WbGetActiveFlags(void) {
    if (!g_WbInitialized) WbInitialize();
    return g_WbActiveFlags;
}

WB_LOADER_API void __stdcall WbSetActiveFlags(uint32_t flags) {
    if (!g_WbInitialized) WbInitialize();
    g_WbActiveFlags = flags;
}

WB_LOADER_API int __stdcall WbIsKernelDriverAvailable(void) {
    if (!g_WbInitialized) WbInitialize();
    return g_WbDriverAvailable;
}

/* Native DLL Entry Point (supports both standard attach and IFEO DLL_PROCESS_VERIFIER = 4) */
BOOL __stdcall WbDllMainEntry(HINSTANCE hInstance, DWORD dwReason, LPVOID lpReserved) {
    (void)hInstance;
    (void)lpReserved;
    if (dwReason == DLL_PROCESS_ATTACH || dwReason == 4 /* DLL_PROCESS_VERIFIER */) {
        WbInitialize();
    }
    return TRUE;
}
