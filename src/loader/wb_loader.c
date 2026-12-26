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
volatile uint32_t  g_WbStrictLegacyOs = 0;
wchar_t            g_WbBinDir[260]    = { 0 };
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

/* Generic PEB module lookup & EAT export resolver (zero kernel32 imports!) */
HMODULE WbFindLoadedModuleW(const wchar_t* baseName) {
    WB_PEB* peb = WbGetPeb();
    if (!peb || !peb->Ldr || !baseName) return NULL;

    LIST_ENTRY* head = &peb->Ldr->InLoadOrderModuleList;
    LIST_ENTRY* cur  = head->Flink;
    while (cur && cur != head) {
        WB_LDR_DATA_TABLE_ENTRY* entry = CONTAINING_RECORD(cur, WB_LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        if (entry->BaseDllName.Buffer && WbWcsICmp(entry->BaseDllName.Buffer, baseName) == 0) {
            return (HMODULE)entry->DllBase;
        }
        cur = cur->Flink;
    }
    return NULL;
}

typedef struct _WB_MEMORY_BASIC_INFORMATION {
    PVOID  BaseAddress;
    PVOID  AllocationBase;
    DWORD  AllocationProtect;
#if defined(_WIN64)
    DWORD  PartitionId;
#endif
    SIZE_T RegionSize;
    DWORD  State;
    DWORD  Protect;
    DWORD  Type;
} WB_MEMORY_BASIC_INFORMATION;

typedef LONG (__stdcall *PFN_NtQueryVirtualMemory)(
    HANDLE ProcessHandle, PVOID BaseAddress, ULONG MemoryInformationClass,
    PVOID MemoryInformation, SIZE_T MemoryInformationLength, PSIZE_T ReturnLength
);

static int WbIsReadablePeBase(HMODULE hMod) {
    ULONG_PTR addr = (ULONG_PTR)hMod;
    if (addr < 0x10000u || (addr & 0xFFFFu) != 0) return 0;
    /* Fast path: kernel32/ntdll? No, always safe via direct ntdll syscall helper */
    HMODULE hNtdll = WbFindLoadedModuleW(L"ntdll.dll");
    if (!hNtdll || hMod == hNtdll) return 1;
    /* Avoid recursion when resolving NtQueryVirtualMemory itself */
    static PFN_NtQueryVirtualMemory s_pNtQVM = NULL;
    if (!s_pNtQVM) {
        BYTE* nb = (BYTE*)hNtdll;
        IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)nb;
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
        IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(nb + dos->e_lfanew);
        DWORD expRva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
        DWORD expSz  = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].Size;
        if (!expRva) return 0;
        IMAGE_EXPORT_DIRECTORY* exp = (IMAGE_EXPORT_DIRECTORY*)(nb + expRva);
        DWORD* names = (DWORD*)(nb + exp->AddressOfNames);
        WORD*  ords  = (WORD*)(nb + exp->AddressOfNameOrdinals);
        DWORD* funcs = (DWORD*)(nb + exp->AddressOfFunctions);
        for (DWORD i = 0; i < exp->NumberOfNames; ++i) {
            if (WbStrCmpA((const char*)(nb + names[i]), "NtQueryVirtualMemory") == 0) {
                DWORD rva = funcs[ords[i]];
                if (!(rva >= expRva && rva < expRva + expSz)) s_pNtQVM = (PFN_NtQueryVirtualMemory)(nb + rva);
                break;
            }
        }
    }
    if (!s_pNtQVM) return 1;
    WB_MEMORY_BASIC_INFORMATION mbi;
    SIZE_T retLen = 0;
    if (!NT_SUCCESS(s_pNtQVM((HANDLE)(LONG_PTR)-1, (PVOID)addr, 0 /* MemoryBasicInformation */, &mbi, sizeof(mbi), &retLen))) {
        return 0;
    }
    if (mbi.State != MEM_COMMIT) return 0;
    if (mbi.Protect == 0 || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) return 0;
    return 1;
}

PVOID WbGetModuleExportA(HMODULE hMod, const char* procName) {
    if (!hMod || !procName) return NULL;
    if (!WbIsReadablePeBase(hMod)) return NULL;
    BYTE* base = (BYTE*)hMod;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return NULL;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return NULL;

    DWORD expRva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
    DWORD expSz  = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].Size;
    if (!expRva) return NULL;

    IMAGE_EXPORT_DIRECTORY* exp = (IMAGE_EXPORT_DIRECTORY*)(base + expRva);
    DWORD* names = (DWORD*)(base + exp->AddressOfNames);
    WORD*  ords  = (WORD*)(base + exp->AddressOfNameOrdinals);
    DWORD* funcs = (DWORD*)(base + exp->AddressOfFunctions);

    for (DWORD i = 0; i < exp->NumberOfNames; ++i) {
        const char* curName = (const char*)(base + names[i]);
        if (WbStrCmpA(curName, procName) == 0) {
            DWORD fnRva = funcs[ords[i]];
            /* Ignore forwarded export strings inside export directory */
            if (fnRva >= expRva && fnRva < expRva + expSz) return NULL;
            return (PVOID)(base + fnRva);
        }
    }
    return NULL;
}

/* Dynamically resolve any ntdll.dll export via PEB->Ldr without SDK lib dependencies */
PVOID WbGetNtdllProc(const char* procName) {
    return WbGetModuleExportA(WbFindLoadedModuleW(L"ntdll.dll"), procName);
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

    /* VM-less Strict Legacy Sandbox Mode (--strict-os=win7|win81) */
    wchar_t strictBuf[32];
    if (WbGetEnvVarW(WB_ENV_STRICT_LEGACY_W, strictBuf, 32)) {
        if (WbWcsICmp(strictBuf, L"6.1") == 0 || WbWcsICmp(strictBuf, L"win7") == 0) {
            g_WbStrictLegacyOs = WB_HOST_WIN7_SP1;
            detected = WB_HOST_WIN7_SP1;
            simulated = 1;
        } else if (WbWcsICmp(strictBuf, L"6.3") == 0 || WbWcsICmp(strictBuf, L"win81") == 0 || WbWcsICmp(strictBuf, L"8.1") == 0) {
            g_WbStrictLegacyOs = WB_HOST_WIN81;
            detected = WB_HOST_WIN81;
            simulated = 1;
        }
    }

    /* Capture WinBridge binary directory for shim loading */
    if (!WbGetEnvVarW(WB_ENV_BIN_DIR_W, g_WbBinDir, 260)) {
        WB_PEB* peb = WbGetPeb();
        if (peb && peb->Ldr) {
            LIST_ENTRY* head = &peb->Ldr->InLoadOrderModuleList;
            LIST_ENTRY* cur  = head->Flink;
            while (cur && cur != head) {
                WB_LDR_DATA_TABLE_ENTRY* e = CONTAINING_RECORD(cur, WB_LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
                if (e->BaseDllName.Buffer && WbWcsICmp(e->BaseDllName.Buffer, L"wb_loader.dll") == 0 && e->FullDllName.Buffer) {
                    WbWcsCopy(g_WbBinDir, 260, e->FullDllName.Buffer);
                    size_t len = WbWcsLen(g_WbBinDir);
                    while (len > 0 && g_WbBinDir[len - 1] != L'\\' && g_WbBinDir[len - 1] != L'/') --len;
                    if (len > 0) g_WbBinDir[len - 1] = L'\0';
                    break;
                }
                cur = cur->Flink;
            }
        }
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

static void WbWriteHexU64(char* dst, ULONG_PTR val) {
    static const char kHex[] = "0123456789ABCDEF";
    dst[0] = '0'; dst[1] = 'x';
    for (int i = 0; i < 16; ++i) {
        dst[2 + i] = kHex[(val >> ((15 - i) * 4)) & 0xF];
    }
    dst[18] = '\0';
}

/* Zero-CRT Vectored Exception Handler (active only when WB_TRACE=1)
 * Logs exact crashing module + RVA + exception code to stderr for Win7/8.1 debugging! */
static LONG WINAPI WbVehCrashTracer(PEXCEPTION_POINTERS ep) {
    if (!ep || !ep->ExceptionRecord) return EXCEPTION_CONTINUE_SEARCH;
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code != 0x80000003u /* BREAKPOINT */ && code != 0xC0000005u /* ACCESS_VIOLATION */) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    PVOID addr = ep->ExceptionRecord->ExceptionAddress;
    ULONG_PTR faultAddr = (ULONG_PTR)addr;
    ULONG_PTR rva = faultAddr;
    char modA[64] = "unknown";

    WB_PEB* peb = WbGetPeb();
    if (peb && peb->Ldr) {
        LIST_ENTRY* head = &peb->Ldr->InLoadOrderModuleList;
        LIST_ENTRY* cur  = head->Flink;
        while (cur && cur != head) {
            WB_LDR_DATA_TABLE_ENTRY* e = CONTAINING_RECORD(cur, WB_LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
            ULONG_PTR base = (ULONG_PTR)e->DllBase;
            ULONG_PTR end  = base + (ULONG_PTR)e->SizeOfImage;
            if (base && faultAddr >= base && faultAddr < end) {
                rva = faultAddr - base;
                if (e->BaseDllName.Buffer) {
                    size_t i = 0;
                    while (i + 1 < sizeof(modA) && e->BaseDllName.Buffer[i] != L'\0') {
                        modA[i] = (char)(e->BaseDllName.Buffer[i] & 0x7F);
                        ++i;
                    }
                    modA[i] = '\0';
                }
                break;
            }
            cur = cur->Flink;
        }
    }

    char line[256];
    char hCode[20], hRva[20];
    WbWriteHexU64(hCode, (ULONG_PTR)code);
    WbWriteHexU64(hRva, rva);
    WbStrCopy(line, sizeof(line), "[WinBridge-VEH] exc=");
    size_t pos = WbStrLen(line);
    WbStrCopy(line + pos, sizeof(line) - pos, hCode + 10);
    pos = WbStrLen(line);
    WbStrCopy(line + pos, sizeof(line) - pos, " mod=");
    pos = WbStrLen(line);
    WbStrCopy(line + pos, sizeof(line) - pos, modA);
    pos = WbStrLen(line);
    WbStrCopy(line + pos, sizeof(line) - pos, " rva=");
    pos = WbStrLen(line);
    WbStrCopy(line + pos, sizeof(line) - pos, hRva);
    pos = WbStrLen(line);
    WbStrCopy(line + pos, sizeof(line) - pos, "\r\n");

    HMODULE hK32 = WbFindLoadedModuleW(L"kernel32.dll");
    if (hK32) {
        typedef HANDLE (WINAPI *PFN_GetStdHandle)(DWORD);
        typedef BOOL   (WINAPI *PFN_WriteFile)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED);
        PFN_GetStdHandle pStd = (PFN_GetStdHandle)WbGetModuleExportA(hK32, "GetStdHandle");
        PFN_WriteFile    pWr  = (PFN_WriteFile)WbGetModuleExportA(hK32, "WriteFile");
        if (pStd && pWr) {
            HANDLE hErr = pStd((DWORD)-12 /* STD_ERROR_HANDLE */);
            if (hErr && hErr != INVALID_HANDLE_VALUE) {
                DWORD bw = 0;
                pWr(hErr, line, (DWORD)WbStrLen(line), &bw, NULL);
            }
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static void WbApplyPebVersionSpoof(void) {
    if (g_WbTargetSpoofOs == WB_TARGET_NATIVE) return;
    if (g_WbHostOs != WB_HOST_WIN7_SP1 && g_WbHostOs != WB_HOST_WIN81) return;
    BYTE* peb = (BYTE*)WbGetPeb();
    if (!peb) return;
    DWORD maj = 10, min = 0;
    USHORT bld = (g_WbTargetSpoofOs == WB_TARGET_WIN11_24H2) ? 26100 : 19045;
#if defined(_M_X64) || defined(_M_AMD64)
    *(DWORD*)(peb + 0x118)  = maj;
    *(DWORD*)(peb + 0x11C)  = min;
    *(USHORT*)(peb + 0x120) = bld;
#else
    *(DWORD*)(peb + 0xA4)   = maj;
    *(DWORD*)(peb + 0xA8)   = min;
    *(USHORT*)(peb + 0xAC)  = bld;
#endif
}

WB_LOADER_API int __stdcall WbInitialize(void) {
    if (_InterlockedCompareExchange(&g_WbInitialized, 1, 0) != 0) {
        return 1;
    }

    WbLogInit();
    WbProbeHostOs();
    WbProbeKernelDriver();
    WbApplyPebVersionSpoof();
    WbInstallRuntimeHooks();

    {
        wchar_t traceEnv[8];
        if (WbGetEnvVarW(WB_ENV_TRACE_W, traceEnv, 8) && traceEnv[0] == L'1') {
            HMODULE hNtdll = WbFindLoadedModuleW(L"ntdll.dll");
            typedef PVOID (WINAPI *PFN_RtlAddVeh)(ULONG, PVECTORED_EXCEPTION_HANDLER);
            PFN_RtlAddVeh pAddVeh = hNtdll ? (PFN_RtlAddVeh)WbGetModuleExportA(hNtdll, "RtlAddVectoredExceptionHandler") : NULL;
            if (pAddVeh) pAddVeh(1, WbVehCrashTracer);
        }
    }

    if (g_WbHostOs == WB_HOST_WIN7_SP1) {
        WbLogEvent(WB_LOG_INFO, "loader", "WinBridge v" WINBRIDGE_VERSION_STR_A " by Ervin initialized — OS-Delta: NT 6.1 -> 6.3 -> 10.0");
    } else if (g_WbHostOs == WB_HOST_WIN81) {
        WbLogEvent(WB_LOG_INFO, "loader", "WinBridge v" WINBRIDGE_VERSION_STR_A " by Ervin initialized — OS-Delta: NT 6.3 Native + 6.3 -> 10.0");
    } else {
        WbLogEvent(WB_LOG_INFO, "loader", "WinBridge v" WINBRIDGE_VERSION_STR_A " by Ervin initialized — Host NT 10.0+ (passthrough/test mode)");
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

/* Minimal RTL_VERIFIER_PROVIDER_DESCRIPTOR so IFEO VerifierDlls never aborts with 0xC0000142 */
typedef struct _WB_VERIFIER_DLL_DESCRIPTOR {
    PWSTR  DllName;
    DWORD  DllFlags;
    PVOID  DllAddress;
    PVOID  DllThunks;
} WB_VERIFIER_DLL_DESCRIPTOR;

typedef struct _WB_VERIFIER_PROVIDER_DESCRIPTOR {
    DWORD  Length;
    WB_VERIFIER_DLL_DESCRIPTOR* ProviderDlls;
    PVOID  ProviderDllLoadCallback;
    PVOID  ProviderDllUnloadCallback;
    PWSTR  VerifierImage;
    DWORD  VerifierFlags;
    DWORD  VerifierDebug;
    PVOID  RtlpGetStackTraceAddress;
    PVOID  RtlpDebugPageHeapCreate;
    PVOID  RtlpDebugPageHeapDestroy;
    PVOID  ProviderNtdllHeapFreeCallback;
} WB_VERIFIER_PROVIDER_DESCRIPTOR;

static WB_VERIFIER_DLL_DESCRIPTOR g_WbEmptyVerifierDlls[1] = { { NULL, 0, NULL, NULL } };
static WB_VERIFIER_PROVIDER_DESCRIPTOR g_WbVerifierDesc = {
    sizeof(WB_VERIFIER_PROVIDER_DESCRIPTOR),
    g_WbEmptyVerifierDlls,
    NULL, NULL, NULL, 0, 0, NULL, NULL, NULL, NULL
};

/* Native DLL Entry Point (supports both standard attach and IFEO DLL_PROCESS_VERIFIER = 4) */
BOOL __stdcall WbDllMainEntry(HINSTANCE hInstance, DWORD dwReason, LPVOID lpReserved) {
    (void)hInstance;
    if (dwReason == 4 /* DLL_PROCESS_VERIFIER */) {
        if (lpReserved) {
            *((WB_VERIFIER_PROVIDER_DESCRIPTOR**)lpReserved) = &g_WbVerifierDesc;
        }
        WbInitialize();
        return TRUE;
    }
    if (dwReason == DLL_PROCESS_ATTACH) {
        WbInitialize();
    }
    return TRUE;
}
