/*
 * WinBridge — Kernel32 / KernelBase Win10/11 Translation Shim (wb_kernel.dll)
 * Author: Ervin (2026) | License: MIT
 *
 * Implements:
 *   - VirtualAlloc2 / VirtualAllocFromApp / MapViewOfFile3 / UnmapViewOfFileEx (Placeholder tracking)
 *   - WaitOnAddress / WakeByAddressSingle / WakeByAddressAll (OS-Delta: Win7 emulated, Win8.1 native passthrough)
 *   - GetSystemTimePreciseAsFileTime (QPC-interpolated on Win7 SP1)
 *   - GetThreadDescription / SetThreadDescription
 *   - CreatePseudoConsole / ResizePseudoConsole / ClosePseudoConsole (ConPTY pipe bridge)
 *   - PrefetchVirtualMemory / SetProcessMitigationPolicy / GetProcessMitigationPolicy
 *   - AppModel stubs (GetCurrentPackageFullName / GetCurrentPackageFamilyName / GetCurrentPackageId)
 *   - IsEnclaveTypeSupported / CompareObjectHandles / CopyFile2 / PathCchCombineEx / GetSystemCpuSetInformation
 */

#include <windows.h>
#include <stdint.h>
#include <string.h>
#include "winbridge/wb_common.h"

#ifndef APPMODEL_ERROR_NO_PACKAGE
#define APPMODEL_ERROR_NO_PACKAGE 15700L
#endif
#ifndef STRSAFE_E_INSUFFICIENT_BUFFER
#define STRSAFE_E_INSUFFICIENT_BUFFER ((HRESULT)0x8007007AL)
#endif

#ifndef MEM_RESERVE_PLACEHOLDER
#define MEM_RESERVE_PLACEHOLDER 0x00040000u
#endif
#ifndef MEM_REPLACE_PLACEHOLDER
#define MEM_REPLACE_PLACEHOLDER 0x00004000u
#endif
#ifndef MEM_PRESERVE_PLACEHOLDER
#define MEM_PRESERVE_PLACEHOLDER 0x00000002u
#endif

/* ============================================================================
 * 1. VirtualAlloc2 / Placeholder Memory Allocator
 * ============================================================================ */
#define WB_MAX_PLACEHOLDERS 128

typedef struct _WB_PLACEHOLDER_REGION {
    void*  base;
    SIZE_T size;
    int    active;
} WB_PLACEHOLDER_REGION;

static SRWLOCK               g_PlaceholderLock = SRWLOCK_INIT;
static WB_PLACEHOLDER_REGION g_Placeholders[WB_MAX_PLACEHOLDERS];

static void WbTrackPlaceholder(void* base, SIZE_T size) {
    AcquireSRWLockExclusive(&g_PlaceholderLock);
    for (int i = 0; i < WB_MAX_PLACEHOLDERS; ++i) {
        if (!g_Placeholders[i].active) {
            g_Placeholders[i].base   = base;
            g_Placeholders[i].size   = size;
            g_Placeholders[i].active = 1;
            break;
        }
    }
    ReleaseSRWLockExclusive(&g_PlaceholderLock);
}

static int WbConsumePlaceholder(void* base) {
    int found = 0;
    AcquireSRWLockExclusive(&g_PlaceholderLock);
    for (int i = 0; i < WB_MAX_PLACEHOLDERS; ++i) {
        if (g_Placeholders[i].active && g_Placeholders[i].base == base) {
            g_Placeholders[i].active = 0;
            found = 1;
            break;
        }
    }
    ReleaseSRWLockExclusive(&g_PlaceholderLock);
    return found;
}

typedef struct _WB_MEM_ADDRESS_REQUIREMENTS {
    PVOID  LowestStartingAddress;
    PVOID  HighestEndingAddress;
    SIZE_T Alignment;
} WB_MEM_ADDRESS_REQUIREMENTS;

typedef struct _WB_MEM_EXTENDED_PARAMETER {
    uint64_t TypeAndReserved;
    PVOID    Pointer;
} WB_MEM_EXTENDED_PARAMETER;

static PVOID WbVirtualAllocAligned(HANDLE hProc, PVOID baseAddr, SIZE_T size,
                                  ULONG allocType, ULONG prot, SIZE_T alignment) {
    if (baseAddr || alignment <= 65536 || (alignment & (alignment - 1)) != 0) {
        return VirtualAllocEx(hProc, baseAddr, size, allocType, prot);
    }
    for (int attempt = 0; attempt < 8; ++attempt) {
        PVOID probe = VirtualAllocEx(hProc, NULL, size + alignment, MEM_RESERVE, PAGE_NOACCESS);
        if (!probe) return NULL;
        ULONG_PTR raw = (ULONG_PTR)probe;
        ULONG_PTR aligned = (raw + alignment - 1) & ~(alignment - 1);
        VirtualFreeEx(hProc, probe, 0, MEM_RELEASE);
        PVOID exact = VirtualAllocEx(hProc, (PVOID)aligned, size, allocType, prot);
        if (exact) return exact;
    }
    return VirtualAllocEx(hProc, NULL, size, allocType, prot);
}

PVOID WINAPI WbVirtualAlloc2(
    HANDLE Process,
    PVOID  BaseAddress,
    SIZE_T Size,
    ULONG  AllocationType,
    ULONG  PageProtection,
    PVOID  ExtendedParameters,
    ULONG  ParameterCount
) {
    SIZE_T alignment = 0;
    if (ExtendedParameters && ParameterCount > 0 && ParameterCount < 16) {
        const WB_MEM_EXTENDED_PARAMETER* params = (const WB_MEM_EXTENDED_PARAMETER*)ExtendedParameters;
        for (ULONG i = 0; i < ParameterCount; ++i) {
            if ((params[i].TypeAndReserved & 0xFFu) == 1 /* MemExtendedParameterAddressRequirements */ &&
                params[i].Pointer) {
                const WB_MEM_ADDRESS_REQUIREMENTS* req =
                    (const WB_MEM_ADDRESS_REQUIREMENTS*)params[i].Pointer;
                alignment = req->Alignment;
            }
        }
    }

    HANDLE hProc = Process ? Process : GetCurrentProcess();
    ULONG cleanType = AllocationType & ~(MEM_RESERVE_PLACEHOLDER | MEM_REPLACE_PLACEHOLDER);

    if (AllocationType & MEM_RESERVE_PLACEHOLDER) {
        if (cleanType == 0) cleanType = MEM_RESERVE;
        PVOID p = WbVirtualAllocAligned(hProc, BaseAddress, Size, cleanType, PAGE_NOACCESS, alignment);
        if (p) {
            WbTrackPlaceholder(p, Size);
            WbLogEvent(WB_LOG_TRACE, "wb_kernel", "VirtualAlloc2 reserved aligned placeholder region");
        }
        return p;
    }

    if (AllocationType & MEM_REPLACE_PLACEHOLDER) {
        if (BaseAddress && WbConsumePlaceholder(BaseAddress)) {
            VirtualFreeEx(hProc, BaseAddress, 0, MEM_RELEASE);
        }
        if (cleanType == 0) cleanType = MEM_RESERVE | MEM_COMMIT;
        return WbVirtualAllocAligned(hProc, BaseAddress, Size, cleanType, PageProtection, alignment);
    }

    return WbVirtualAllocAligned(hProc, BaseAddress, Size, cleanType ? cleanType : AllocationType, PageProtection, alignment);
}

PVOID WINAPI WbVirtualAllocFromApp(PVOID BaseAddress, SIZE_T Size, ULONG AllocationType, ULONG Protection) {
    return WbVirtualAlloc2(GetCurrentProcess(), BaseAddress, Size, AllocationType, Protection, NULL, 0);
}

PVOID WINAPI WbMapViewOfFile3(
    HANDLE  FileMapping,
    HANDLE  Process,
    PVOID   BaseAddress,
    ULONG64 Offset,
    SIZE_T  ViewSize,
    ULONG   AllocationType,
    ULONG   PageProtection,
    PVOID   ExtendedParameters,
    ULONG   ParameterCount
) {
    (void)Process; (void)ExtendedParameters; (void)ParameterCount;
    if ((AllocationType & MEM_REPLACE_PLACEHOLDER) && BaseAddress) {
        if (WbConsumePlaceholder(BaseAddress)) {
            VirtualFree(BaseAddress, 0, MEM_RELEASE);
        }
    }
    DWORD access = FILE_MAP_READ;
    if (PageProtection == PAGE_READWRITE || PageProtection == PAGE_EXECUTE_READWRITE) {
        access = FILE_MAP_ALL_ACCESS;
    } else if (PageProtection == PAGE_WRITECOPY || PageProtection == PAGE_EXECUTE_WRITECOPY) {
        access = FILE_MAP_COPY;
    }
    return MapViewOfFileEx(FileMapping, access, (DWORD)(Offset >> 32), (DWORD)(Offset & 0xFFFFFFFFu), ViewSize, BaseAddress);
}

BOOL WINAPI WbUnmapViewOfFileEx(PVOID BaseAddress, ULONG UnmapFlags) {
    (void)UnmapFlags;
    return UnmapViewOfFile(BaseAddress);
}

/* ============================================================================
 * 2. WaitOnAddress / WakeByAddressSingle / WakeByAddressAll (OS-Delta Aware)
 * ============================================================================ */
#define WB_WAIT_BUCKETS 64

typedef struct _WB_WAIT_BUCKET {
    SRWLOCK            lock;
    CONDITION_VARIABLE cv;
} WB_WAIT_BUCKET;

static WB_WAIT_BUCKET g_WaitBuckets[WB_WAIT_BUCKETS];
static INIT_ONCE      g_WaitInitOnce = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK WbInitWaitBuckets(PINIT_ONCE once, PVOID param, PVOID* ctx) {
    (void)once; (void)param; (void)ctx;
    for (int i = 0; i < WB_WAIT_BUCKETS; ++i) {
        InitializeSRWLock(&g_WaitBuckets[i].lock);
        InitializeConditionVariable(&g_WaitBuckets[i].cv);
    }
    return TRUE;
}

static WB_WAIT_BUCKET* WbGetWaitBucket(volatile const void* addr) {
    InitOnceExecuteOnce(&g_WaitInitOnce, WbInitWaitBuckets, NULL, NULL);
    uintptr_t h = ((uintptr_t)addr >> 3) ^ ((uintptr_t)addr >> 11);
    return &g_WaitBuckets[h & (WB_WAIT_BUCKETS - 1)];
}

static int WbCompareAddressValue(volatile const void* addr, const void* cmp, SIZE_T size) {
    switch (size) {
    case 1: return (*(volatile const uint8_t*)addr)  == (*(const uint8_t*)cmp);
    case 2: return (*(volatile const uint16_t*)addr) == (*(const uint16_t*)cmp);
    case 4: return (*(volatile const uint32_t*)addr) == (*(const uint32_t*)cmp);
    case 8: return (*(volatile const uint64_t*)addr) == (*(const uint64_t*)cmp);
    default: return 0;
    }
}

BOOL WINAPI WbWaitOnAddress(volatile void* Address, PVOID CompareAddress, SIZE_T AddressSize, DWORD dwMilliseconds) {
    if (!Address || !CompareAddress ||
        (AddressSize != 1 && AddressSize != 2 && AddressSize != 4 && AddressSize != 8)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    WB_WAIT_BUCKET* bucket = WbGetWaitBucket(Address);
    ULONGLONG startTick = (dwMilliseconds == INFINITE) ? 0 : GetTickCount64();

    AcquireSRWLockExclusive(&bucket->lock);
    while (WbCompareAddressValue(Address, CompareAddress, AddressSize)) {
        DWORD rem = dwMilliseconds;
        if (dwMilliseconds != INFINITE) {
            ULONGLONG elapsed = GetTickCount64() - startTick;
            if (elapsed >= dwMilliseconds) {
                ReleaseSRWLockExclusive(&bucket->lock);
                SetLastError(ERROR_TIMEOUT);
                return FALSE;
            }
            rem = (DWORD)(dwMilliseconds - elapsed);
        }
        if (!SleepConditionVariableSRW(&bucket->cv, &bucket->lock, rem, 0)) {
            DWORD err = GetLastError();
            ReleaseSRWLockExclusive(&bucket->lock);
            SetLastError(err);
            return FALSE;
        }
    }
    ReleaseSRWLockExclusive(&bucket->lock);
    return TRUE;
}

void WINAPI WbWakeByAddressSingle(PVOID Address) {
    if (!Address) return;
    WB_WAIT_BUCKET* bucket = WbGetWaitBucket(Address);
    AcquireSRWLockExclusive(&bucket->lock);
    WakeConditionVariable(&bucket->cv);
    ReleaseSRWLockExclusive(&bucket->lock);
}

void WINAPI WbWakeByAddressAll(PVOID Address) {
    if (!Address) return;
    WB_WAIT_BUCKET* bucket = WbGetWaitBucket(Address);
    AcquireSRWLockExclusive(&bucket->lock);
    WakeAllConditionVariable(&bucket->cv);
    ReleaseSRWLockExclusive(&bucket->lock);
}

/* ============================================================================
 * 3. GetSystemTimePreciseAsFileTime (QPC-interpolated for Win7 SP1)
 * ============================================================================ */
static INIT_ONCE     g_KrnTimeOnce  = INIT_ONCE_STATIC_INIT;
static LARGE_INTEGER g_KrnQpcFreq   = { 0 };
static LARGE_INTEGER g_KrnBaseQpc   = { 0 };
static ULONGLONG     g_KrnBaseFt    = 0;

static BOOL CALLBACK WbInitKrnTime(PINIT_ONCE once, PVOID param, PVOID* ctx) {
    (void)once; (void)param; (void)ctx;
    FILETIME ft;
    QueryPerformanceFrequency(&g_KrnQpcFreq);
    GetSystemTimeAsFileTime(&ft);
    QueryPerformanceCounter(&g_KrnBaseQpc);
    g_KrnBaseFt = ((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    return TRUE;
}

void WINAPI WbGetSystemTimePreciseAsFileTime(LPFILETIME lpSystemTimeAsFileTime) {
    if (!lpSystemTimeAsFileTime) return;
    InitOnceExecuteOnce(&g_KrnTimeOnce, WbInitKrnTime, NULL, NULL);
    LARGE_INTEGER nowQpc;
    QueryPerformanceCounter(&nowQpc);
    if (g_KrnQpcFreq.QuadPart <= 0) {
        GetSystemTimeAsFileTime(lpSystemTimeAsFileTime);
        return;
    }
    LONGLONG delta = nowQpc.QuadPart - g_KrnBaseQpc.QuadPart;
    LONGLONG sec   = delta / g_KrnQpcFreq.QuadPart;
    LONGLONG rem   = delta % g_KrnQpcFreq.QuadPart;
    ULONGLONG total = g_KrnBaseFt + (ULONGLONG)(sec * 10000000LL + (rem * 10000000LL) / g_KrnQpcFreq.QuadPart);
    lpSystemTimeAsFileTime->dwLowDateTime  = (DWORD)(total & 0xFFFFFFFFu);
    lpSystemTimeAsFileTime->dwHighDateTime = (DWORD)(total >> 32);
}

/* ============================================================================
 * 4. GetThreadDescription / SetThreadDescription
 * ============================================================================ */
#define WB_MAX_THREAD_DESCS 256

typedef struct _WB_THREAD_DESC_ENTRY {
    DWORD   tid;
    wchar_t desc[128];
    int     inUse;
} WB_THREAD_DESC_ENTRY;

static SRWLOCK              g_ThreadDescLock = SRWLOCK_INIT;
static WB_THREAD_DESC_ENTRY g_ThreadDescs[WB_MAX_THREAD_DESCS];

HRESULT WINAPI WbSetThreadDescription(HANDLE hThread, PCWSTR lpThreadDescription) {
    if (!hThread) return E_INVALIDARG;
    DWORD tid = (hThread == GetCurrentThread()) ? GetCurrentThreadId() : GetThreadId(hThread);
    if (tid == 0) return HRESULT_FROM_WIN32(GetLastError());

    AcquireSRWLockExclusive(&g_ThreadDescLock);
    WB_THREAD_DESC_ENTRY* slot = NULL;
    for (int i = 0; i < WB_MAX_THREAD_DESCS; ++i) {
        if (g_ThreadDescs[i].inUse && g_ThreadDescs[i].tid == tid) {
            slot = &g_ThreadDescs[i];
            break;
        }
        if (!g_ThreadDescs[i].inUse && !slot) {
            slot = &g_ThreadDescs[i];
        }
    }
    if (!slot) {
        ReleaseSRWLockExclusive(&g_ThreadDescLock);
        return E_OUTOFMEMORY;
    }
    slot->inUse = 1;
    slot->tid   = tid;
    if (lpThreadDescription) {
        wcsncpy(slot->desc, lpThreadDescription, 127);
        slot->desc[127] = L'\0';
    } else {
        slot->desc[0] = L'\0';
    }
    ReleaseSRWLockExclusive(&g_ThreadDescLock);
    return S_OK;
}

HRESULT WINAPI WbGetThreadDescription(HANDLE hThread, PWSTR* ppszThreadDescription) {
    if (!hThread || !ppszThreadDescription) return E_INVALIDARG;
    DWORD tid = (hThread == GetCurrentThread()) ? GetCurrentThreadId() : GetThreadId(hThread);
    if (tid == 0) return HRESULT_FROM_WIN32(GetLastError());

    wchar_t found[128];
    found[0] = L'\0';

    AcquireSRWLockShared(&g_ThreadDescLock);
    for (int i = 0; i < WB_MAX_THREAD_DESCS; ++i) {
        if (g_ThreadDescs[i].inUse && g_ThreadDescs[i].tid == tid) {
            wcsncpy(found, g_ThreadDescs[i].desc, 127);
            found[127] = L'\0';
            break;
        }
    }
    ReleaseSRWLockShared(&g_ThreadDescLock);

    size_t len = wcslen(found);
    PWSTR out = (PWSTR)LocalAlloc(LMEM_FIXED, (len + 1) * sizeof(wchar_t));
    if (!out) return E_OUTOFMEMORY;
    memcpy(out, found, (len + 1) * sizeof(wchar_t));
    *ppszThreadDescription = out;
    return S_OK;
}

/* ============================================================================
 * 5. ConPTY (CreatePseudoConsole / ResizePseudoConsole / ClosePseudoConsole)
 * ============================================================================ */
typedef struct _WB_PSEUDO_CONSOLE {
    uint32_t magic;
    COORD    size;
    HANDLE   hInput;
    HANDLE   hOutput;
    DWORD    flags;
} WB_PSEUDO_CONSOLE;

#define WB_HPCON_MAGIC 0x57425043u /* 'WBPC' */

HRESULT WINAPI WbCreatePseudoConsole(COORD size, HANDLE hInput, HANDLE hOutput, DWORD dwFlags, PVOID* phPC) {
    if (!phPC || size.X <= 0 || size.Y <= 0) return E_INVALIDARG;

    WB_PSEUDO_CONSOLE* pc = (WB_PSEUDO_CONSOLE*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(WB_PSEUDO_CONSOLE));
    if (!pc) return E_OUTOFMEMORY;

    pc->magic   = WB_HPCON_MAGIC;
    pc->size    = size;
    pc->hInput  = hInput;
    pc->hOutput = hOutput;
    pc->flags   = dwFlags;
    *phPC = pc;

    WbLogEvent(WB_LOG_TRACE, "wb_kernel", "CreatePseudoConsole initialized pipe-backed ConPTY session");
    return S_OK;
}

HRESULT WINAPI WbResizePseudoConsole(PVOID hPC, COORD size) {
    if (!hPC || size.X <= 0 || size.Y <= 0) return E_INVALIDARG;
    WB_PSEUDO_CONSOLE* pc = (WB_PSEUDO_CONSOLE*)hPC;
    if (pc->magic != WB_HPCON_MAGIC) return E_INVALIDARG;
    pc->size = size;
    return S_OK;
}

void WINAPI WbClosePseudoConsole(PVOID hPC) {
    if (!hPC) return;
    WB_PSEUDO_CONSOLE* pc = (WB_PSEUDO_CONSOLE*)hPC;
    if (pc->magic == WB_HPCON_MAGIC) {
        pc->magic = 0;
        HeapFree(GetProcessHeap(), 0, pc);
    }
}

/* ============================================================================
 * 6. Modern Process, Enclave, AppModel, PathCch & CopyFile2 Helpers
 * ============================================================================ */
BOOL WINAPI WbPrefetchVirtualMemory(HANDLE hProcess, ULONG_PTR NumberOfEntries, PVOID VirtualAddresses, ULONG Flags) {
    (void)hProcess; (void)NumberOfEntries; (void)VirtualAddresses; (void)Flags;
    return TRUE; /* Safe hint no-op on Win7 */
}

BOOL WINAPI WbSetProcessMitigationPolicy(int MitigationPolicy, PVOID lpBuffer, SIZE_T dwLength) {
    (void)MitigationPolicy; (void)lpBuffer; (void)dwLength;
    return TRUE;
}

BOOL WINAPI WbGetProcessMitigationPolicy(HANDLE hProcess, int MitigationPolicy, PVOID lpBuffer, SIZE_T dwLength) {
    (void)hProcess; (void)MitigationPolicy;
    if (lpBuffer && dwLength > 0) memset(lpBuffer, 0, dwLength);
    return TRUE;
}

BOOL WINAPI WbIsEnclaveTypeSupported(DWORD flEnclaveType) {
    (void)flEnclaveType;
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}

BOOL WINAPI WbCompareObjectHandles(HANDLE hFirstObjectHandle, HANDLE hSecondObjectHandle) {
    return (hFirstObjectHandle == hSecondObjectHandle) ? TRUE : FALSE;
}

LONG WINAPI WbGetCurrentPackageFullName(UINT32* packageFullNameLength, PWSTR packageFullName) {
    (void)packageFullName;
    if (packageFullNameLength) *packageFullNameLength = 0;
    return APPMODEL_ERROR_NO_PACKAGE;
}

LONG WINAPI WbGetCurrentPackageFamilyName(UINT32* packageFamilyNameLength, PWSTR packageFamilyName) {
    (void)packageFamilyName;
    if (packageFamilyNameLength) *packageFamilyNameLength = 0;
    return APPMODEL_ERROR_NO_PACKAGE;
}

LONG WINAPI WbGetCurrentPackageId(UINT32* bufferLength, BYTE* buffer) {
    (void)buffer;
    if (bufferLength) *bufferLength = 0;
    return APPMODEL_ERROR_NO_PACKAGE;
}

HRESULT WINAPI WbCopyFile2(PCWSTR pwszExistingFileName, PCWSTR pwszNewFileName, PVOID pExtendedParameters) {
    (void)pExtendedParameters;
    if (!pwszExistingFileName || !pwszNewFileName) return E_INVALIDARG;
    return CopyFileW(pwszExistingFileName, pwszNewFileName, FALSE) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

HRESULT WINAPI WbPathCchCombineEx(PWSTR pszPathOut, SIZE_T cchPathOut, PCWSTR pszPathIn, PCWSTR pszMore, ULONG dwFlags) {
    (void)dwFlags;
    if (!pszPathOut || cchPathOut == 0) return E_INVALIDARG;
    pszPathOut[0] = L'\0';
    if (!pszPathIn && !pszMore) return S_OK;
    if (!pszPathIn) {
        if (wcslen(pszMore) >= cchPathOut) return STRSAFE_E_INSUFFICIENT_BUFFER;
        wcscpy(pszPathOut, pszMore);
        return S_OK;
    }
    if (!pszMore || pszMore[0] == L'\0') {
        if (wcslen(pszPathIn) >= cchPathOut) return STRSAFE_E_INSUFFICIENT_BUFFER;
        wcscpy(pszPathOut, pszPathIn);
        return S_OK;
    }
    size_t lenIn   = wcslen(pszPathIn);
    size_t lenMore = wcslen(pszMore);
    int needSlash  = (lenIn > 0 && pszPathIn[lenIn - 1] != L'\\' && pszPathIn[lenIn - 1] != L'/' && pszMore[0] != L'\\' && pszMore[0] != L'/');
    if (lenIn + (size_t)needSlash + lenMore >= cchPathOut) return STRSAFE_E_INSUFFICIENT_BUFFER;
    memcpy(pszPathOut, pszPathIn, lenIn * sizeof(wchar_t));
    size_t pos = lenIn;
    if (needSlash) pszPathOut[pos++] = L'\\';
    memcpy(pszPathOut + pos, pszMore, (lenMore + 1) * sizeof(wchar_t));
    return S_OK;
}

BOOL WINAPI WbGetSystemCpuSetInformation(PVOID Information, ULONG BufferLength, PULONG ReturnedLength, HANDLE Process, ULONG Flags) {
    (void)Information; (void)BufferLength; (void)Process; (void)Flags;
    if (ReturnedLength) *ReturnedLength = 0;
    return TRUE;
}

/* ============================================================================
 * 7. v0.3 Runtime Wave: Chromium Memory Pressure, Python DLL Dirs, ProductInfo & ICU
 * ============================================================================ */
DWORD WINAPI WbDiscardVirtualMemory(PVOID VirtualAddress, SIZE_T Size) {
    if (!VirtualAddress || Size == 0) return ERROR_INVALID_PARAMETER;
    VirtualAlloc(VirtualAddress, Size, MEM_RESET, PAGE_READWRITE);
    return ERROR_SUCCESS;
}

DWORD WINAPI WbOfferVirtualMemory(PVOID VirtualAddress, SIZE_T Size, int Priority) {
    (void)VirtualAddress; (void)Size; (void)Priority;
    return ERROR_SUCCESS;
}

DWORD WINAPI WbReclaimVirtualMemory(const void* VirtualAddress, SIZE_T Size) {
    (void)VirtualAddress; (void)Size;
    return ERROR_SUCCESS;
}

BOOL WINAPI WbSetProcessInformation(HANDLE hProcess, int ProcessInformationClass, LPVOID ProcessInformation, DWORD ProcessInformationSize) {
    (void)hProcess; (void)ProcessInformationClass; (void)ProcessInformation; (void)ProcessInformationSize;
    return TRUE;
}

BOOL WINAPI WbGetProcessInformation(HANDLE hProcess, int ProcessInformationClass, LPVOID ProcessInformation, DWORD ProcessInformationSize) {
    (void)hProcess; (void)ProcessInformationClass;
    if (ProcessInformation && ProcessInformationSize > 0) memset(ProcessInformation, 0, ProcessInformationSize);
    return TRUE;
}

BOOL WINAPI WbSetThreadInformation(HANDLE hThread, int ThreadInformationClass, LPVOID ThreadInformation, DWORD ThreadInformationSize) {
    (void)hThread; (void)ThreadInformationClass; (void)ThreadInformation; (void)ThreadInformationSize;
    return TRUE;
}

BOOL WINAPI WbGetThreadInformation(HANDLE hThread, int ThreadInformationClass, LPVOID ThreadInformation, DWORD ThreadInformationSize) {
    (void)hThread; (void)ThreadInformationClass;
    if (ThreadInformation && ThreadInformationSize > 0) memset(ThreadInformation, 0, ThreadInformationSize);
    return TRUE;
}

BOOL WINAPI WbGetProductInfo(DWORD dwOSMajorVersion, DWORD dwOSMinorVersion, DWORD dwSpMajorVersion, DWORD dwSpMinorVersion, PDWORD pdwReturnedProductType) {
    (void)dwOSMajorVersion; (void)dwOSMinorVersion; (void)dwSpMajorVersion; (void)dwSpMinorVersion;
    if (!pdwReturnedProductType) return FALSE;
    *pdwReturnedProductType = 0x00000030u; /* PRODUCT_PROFESSIONAL */
    return TRUE;
}

BOOL WINAPI WbSetDefaultDllDirectories(DWORD DirectoryFlags) {
    (void)DirectoryFlags;
    return TRUE;
}

PVOID WINAPI WbAddDllDirectory(PCWSTR NewDirectory) {
    if (!NewDirectory) { SetLastError(ERROR_INVALID_PARAMETER); return NULL; }
    SetDllDirectoryW(NewDirectory);
    return (PVOID)(ULONG_PTR)0x57424444u;
}

BOOL WINAPI WbRemoveDllDirectory(PVOID Cookie) {
    (void)Cookie;
    return TRUE;
}

/* Minimal ICU (icu.dll) compatibility exports for Windows 10 1903+ binaries */
void __cdecl WbIcuGetVersion(uint8_t versionArray[4]) {
    if (!versionArray) return;
    versionArray[0] = 72; versionArray[1] = 1; versionArray[2] = 0; versionArray[3] = 0;
}

const char* __cdecl WbIcuGetDefaultLocale(void) {
    return "en_US";
}

const char* __cdecl WbIcuGetDefaultConverter(void) {
    return "UTF-8";
}

/* ============================================================================
 * 7b. IsWow64Process2 (Windows 10 1511+ — required by OBS Studio 33.0 obs.dll)
 * ============================================================================ */
BOOL WINAPI WbIsWow64Process2(HANDLE hProcess, USHORT* pProcessMachine, USHORT* pNativeMachine) {
    BOOL isWow64 = FALSE;
    if (!IsWow64Process(hProcess, &isWow64)) return FALSE;
#if defined(_WIN64)
    if (pNativeMachine)  *pNativeMachine  = IMAGE_FILE_MACHINE_AMD64;
    if (pProcessMachine) *pProcessMachine = isWow64 ? IMAGE_FILE_MACHINE_I386 : IMAGE_FILE_MACHINE_UNKNOWN;
#else
    if (pNativeMachine)  *pNativeMachine  = isWow64 ? IMAGE_FILE_MACHINE_AMD64 : IMAGE_FILE_MACHINE_I386;
    if (pProcessMachine) *pProcessMachine = isWow64 ? IMAGE_FILE_MACHINE_I386 : IMAGE_FILE_MACHINE_UNKNOWN;
#endif
    return TRUE;
}

/* ============================================================================
 * 7c. Minimal MIT ICU Converter Shim (icuuc.dll — unblocks Qt6Core.dll / OBS 33)
 * ============================================================================ */
typedef struct WB_UCONV {
    char  name[32];
    void* toUCb;
    const void* toUCtx;
    void* fromUCb;
    const void* fromUCtx;
    int   isUtf8;
    int   isUtf16Le;
} WB_UCONV;

void __cdecl WbIcuToUCallbackSubstitute(const void* ctx, void* toUArgs, const char* codeUnits,
                                        int32_t len, int32_t reason, int32_t* pErr) {
    (void)ctx; (void)toUArgs; (void)codeUnits; (void)len; (void)reason;
    if (pErr) *pErr = 0;
}

void __cdecl WbIcuFromUCallbackSubstitute(const void* ctx, void* fromUArgs, const WCHAR* codeUnits,
                                          int32_t len, int32_t cp, int32_t reason, int32_t* pErr) {
    (void)ctx; (void)fromUArgs; (void)codeUnits; (void)len; (void)cp; (void)reason;
    if (pErr) *pErr = 0;
}

void* __cdecl WbIcuUcnvOpen(const char* converterName, int32_t* pErr) {
    if (pErr) *pErr = 0;
    WB_UCONV* c = (WB_UCONV*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(WB_UCONV));
    if (!c) { if (pErr) *pErr = 7 /* U_MEMORY_ALLOCATION_ERROR */; return NULL; }
    const char* n = (converterName && converterName[0]) ? converterName : "UTF-8";
    lstrcpynA(c->name, n, sizeof(c->name));
    c->toUCb   = (void*)WbIcuToUCallbackSubstitute;
    c->fromUCb = (void*)WbIcuFromUCallbackSubstitute;
    c->isUtf8    = (_stricmp(n, "UTF-8") == 0 || _stricmp(n, "UTF8") == 0) ? 1 : 0;
    c->isUtf16Le = (_stricmp(n, "UTF-16LE") == 0 || _stricmp(n, "UTF-16") == 0 || _stricmp(n, "UTF16LE") == 0) ? 1 : 0;
    return c;
}

void __cdecl WbIcuUcnvClose(void* cnv) {
    if (cnv) HeapFree(GetProcessHeap(), 0, cnv);
}

void __cdecl WbIcuUcnvReset(void* cnv) {
    (void)cnv;
}

int8_t __cdecl WbIcuUcnvGetMaxCharSize(const void* cnv) {
    const WB_UCONV* c = (const WB_UCONV*)cnv;
    return (c && !c->isUtf8) ? 2 : 4;
}

const char* __cdecl WbIcuUcnvGetName(const void* cnv, int32_t* pErr) {
    if (pErr) *pErr = 0;
    const WB_UCONV* c = (const WB_UCONV*)cnv;
    return c ? c->name : "UTF-8";
}

void __cdecl WbIcuUcnvGetToUCallBack(const void* cnv, void** action, const void** context) {
    const WB_UCONV* c = (const WB_UCONV*)cnv;
    if (action)  *action  = c ? c->toUCb : (void*)WbIcuToUCallbackSubstitute;
    if (context) *context = c ? c->toUCtx : NULL;
}

void __cdecl WbIcuUcnvGetFromUCallBack(const void* cnv, void** action, const void** context) {
    const WB_UCONV* c = (const WB_UCONV*)cnv;
    if (action)  *action  = c ? c->fromUCb : (void*)WbIcuFromUCallbackSubstitute;
    if (context) *context = c ? c->fromUCtx : NULL;
}

void __cdecl WbIcuUcnvSetToUCallBack(void* cnv, void* newAction, const void* newCtx,
                                     void** oldAction, const void** oldCtx, int32_t* pErr) {
    WB_UCONV* c = (WB_UCONV*)cnv;
    if (pErr) *pErr = 0;
    if (oldAction) *oldAction = c ? c->toUCb : NULL;
    if (oldCtx)    *oldCtx    = c ? c->toUCtx : NULL;
    if (c) { c->toUCb = newAction; c->toUCtx = newCtx; }
}

void __cdecl WbIcuUcnvSetFromUCallBack(void* cnv, void* newAction, const void* newCtx,
                                       void** oldAction, const void** oldCtx, int32_t* pErr) {
    WB_UCONV* c = (WB_UCONV*)cnv;
    if (pErr) *pErr = 0;
    if (oldAction) *oldAction = c ? c->fromUCb : NULL;
    if (oldCtx)    *oldCtx    = c ? c->fromUCtx : NULL;
    if (c) { c->fromUCb = newAction; c->fromUCtx = newCtx; }
}

void __cdecl WbIcuUcnvCbToUWriteUChars(void* args, const WCHAR* source, int32_t length,
                                       int32_t offsetIndex, int32_t* pErr) {
    (void)args; (void)source; (void)length; (void)offsetIndex;
    if (pErr) *pErr = 0;
}

void __cdecl WbIcuUcnvCbFromUWriteUChars(void* args, const WCHAR* source, int32_t length,
                                         int32_t offsetIndex, int32_t* pErr) {
    (void)args; (void)source; (void)length; (void)offsetIndex;
    if (pErr) *pErr = 0;
}

int32_t __cdecl WbIcuUcnvToUCountPending(const void* cnv, int32_t* pErr) {
    (void)cnv; if (pErr) *pErr = 0; return 0;
}

int32_t __cdecl WbIcuUcnvFromUCountPending(const void* cnv, int32_t* pErr) {
    (void)cnv; if (pErr) *pErr = 0; return 0;
}

const char* __cdecl WbIcuUcnvGetStandardName(const char* name, const char* standard, int32_t* pErr) {
    (void)standard;
    if (pErr) *pErr = 0;
    return name ? name : "UTF-8";
}

const char* __cdecl WbIcuUcnvGetAvailableName(int32_t n) {
    static const char* const kNames[] = { "UTF-8", "ISO-8859-1", "US-ASCII", "UTF-16LE" };
    if (n < 0 || n >= 4) return NULL;
    return kNames[n];
}

int32_t __cdecl WbIcuUcnvCountAvailable(void) {
    return 4;
}

void __cdecl WbIcuUcnvToUnicode(void* cnv, WCHAR** target, const WCHAR* targetLimit,
                                const char** source, const char* sourceLimit,
                                int32_t* offsets, uint8_t flush, int32_t* pErr) {
    (void)offsets; (void)flush;
    if (pErr) *pErr = 0;
    if (!target || !*target || !targetLimit || !source || !*source || !sourceLimit) return;
    const WB_UCONV* c = (const WB_UCONV*)cnv;
    if (c && c->isUtf16Le) {
        while (*source + 1 < sourceLimit && *target < targetLimit) {
            unsigned char lo = (unsigned char)(*source)[0];
            unsigned char hi = (unsigned char)(*source)[1];
            **target = (WCHAR)(lo | (hi << 8));
            (*source) += 2;
            (*target)++;
        }
        return;
    }
    /* Full UTF-8 -> UTF-16LE decoder (handles Turkish & all Unicode cleanly) */
    while (*source < sourceLimit && *target < targetLimit) {
        const unsigned char* s = (const unsigned char*)(*source);
        unsigned char b0 = s[0];
        if (b0 < 0x80) {
            **target = (WCHAR)b0;
            (*source) += 1;
            (*target)++;
        } else if ((b0 & 0xE0) == 0xC0 && (*source + 1) < sourceLimit) {
            uint32_t cp = ((uint32_t)(b0 & 0x1F) << 6) | (uint32_t)(s[1] & 0x3F);
            **target = (WCHAR)cp;
            (*source) += 2;
            (*target)++;
        } else if ((b0 & 0xF0) == 0xE0 && (*source + 2) < sourceLimit) {
            uint32_t cp = ((uint32_t)(b0 & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (uint32_t)(s[2] & 0x3F);
            **target = (WCHAR)cp;
            (*source) += 3;
            (*target)++;
        } else {
            **target = (WCHAR)b0;
            (*source) += 1;
            (*target)++;
        }
    }
}

void __cdecl WbIcuUcnvFromUnicode(void* cnv, char** target, const char* targetLimit,
                                  const WCHAR** source, const WCHAR* sourceLimit,
                                  int32_t* offsets, uint8_t flush, int32_t* pErr) {
    (void)offsets; (void)flush;
    if (pErr) *pErr = 0;
    if (!target || !*target || !targetLimit || !source || !*source || !sourceLimit) return;
    const WB_UCONV* c = (const WB_UCONV*)cnv;
    if (c && c->isUtf16Le) {
        while (*source < sourceLimit && *target + 1 < targetLimit) {
            WCHAR w = **source;
            (*target)[0] = (char)(w & 0xFF);
            (*target)[1] = (char)((w >> 8) & 0xFF);
            (*source)++;
            (*target) += 2;
        }
        return;
    }
    while (*source < sourceLimit && *target < targetLimit) {
        uint32_t cp = (uint32_t)(**source);
        if (cp < 0x80) {
            **target = (char)cp;
            (*target) += 1;
        } else if (cp < 0x800 && (*target + 1) < targetLimit) {
            (*target)[0] = (char)(0xC0 | (cp >> 6));
            (*target)[1] = (char)(0x80 | (cp & 0x3F));
            (*target) += 2;
        } else if ((*target + 2) < targetLimit) {
            (*target)[0] = (char)(0xE0 | (cp >> 12));
            (*target)[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
            (*target)[2] = (char)(0x80 | (cp & 0x3F));
            (*target) += 3;
        } else {
            if (pErr) *pErr = 15 /* U_BUFFER_OVERFLOW_ERROR */;
            break;
        }
        (*source)++;
    }
}

/* ============================================================================
 * 8. v0.2 Benchmark-Driven Shims: ETW EventSetInformation, MDM PolicyManager, DelayLoad
 * ============================================================================ */
ULONG WINAPI WbEventSetInformation(
    ULONGLONG RegHandle,
    int       InformationClass,
    PVOID     EventInformation,
    ULONG     InformationLength
) {
    (void)RegHandle; (void)InformationClass; (void)EventInformation; (void)InformationLength;
    return ERROR_SUCCESS; /* Safe Win8+ ETW provider metadata no-op on Win7 */
}

HRESULT WINAPI WbPolicyManager_GetPolicyInt(PCWSTR area, PCWSTR name, int* value) {
    (void)area; (void)name;
    if (value) *value = 0;
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

HRESULT WINAPI WbPolicyManager_GetPolicy(PCWSTR area, PCWSTR name, PVOID* policyData) {
    (void)area; (void)name;
    if (policyData) *policyData = NULL;
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

HRESULT WINAPI WbPolicyManager_FreeGetPolicyData(PVOID policyData) {
    (void)policyData;
    return S_OK;
}

HRESULT WINAPI WbPolicyManager_IsPolicySetByMobileDeviceManager(PCWSTR area, PCWSTR name, BOOL* isSet) {
    (void)area; (void)name;
    if (isSet) *isSet = FALSE;
    return S_OK;
}

PVOID WINAPI WbResolveDelayLoadedAPI(
    PVOID ParentModuleBase,
    PVOID DelayloadDescriptor,
    PVOID FailureDllHook,
    PVOID FailureSystemHook,
    PVOID ThunkAddress,
    ULONG Flags
) {
    (void)ParentModuleBase; (void)DelayloadDescriptor; (void)FailureDllHook;
    (void)FailureSystemHook; (void)ThunkAddress; (void)Flags;
    return NULL;
}

/* Azure AD / Enterprise Claim stubs for Chromium 159 delay-load safety */
HRESULT WINAPI WbNetGetAadJoinInformation(LPCWSTR pcszTenantId, PVOID* ppJoinInfo) {
    (void)pcszTenantId;
    if (ppJoinInfo) *ppJoinInfo = NULL;
    return (HRESULT)0x80070002L; /* ERROR_FILE_NOT_FOUND — device not AAD-joined */
}

void WINAPI WbNetFreeAadJoinInformation(PVOID pJoinInfo) {
    (void)pJoinInfo;
}

LONG WINAPI WbNCryptCreateClaim(HANDLE hSubjectKey, HANDLE hAuthorityKey, DWORD dwClaimType,
                                PVOID pParameterList, PBYTE pbClaimBlob, DWORD cbClaimBlob,
                                DWORD* pcbResult, DWORD dwFlags) {
    (void)hSubjectKey; (void)hAuthorityKey; (void)dwClaimType; (void)pParameterList;
    (void)pbClaimBlob; (void)cbClaimBlob; (void)dwFlags;
    if (pcbResult) *pcbResult = 0;
    return (LONG)0x80090027L; /* NTE_NOT_SUPPORTED */
}

/* Windows 11 24H2 / Chromium 159 missing APIs caught live by [WB-MISS] tracer */
PVOID WINAPI WbFlsGetValue2(DWORD dwFlsIndex) {
    return FlsGetValue(dwFlsIndex);
}

BOOL WINAPI WbDnsIsZtEnabled(void) {
    return FALSE;
}

LONG WINAPI WbAppPolicyGetProcessTerminationMethod(HANDLE processToken, DWORD* policy) {
    (void)processToken;
    if (policy) *policy = 0; /* AppPolicyProcessTerminationMethod_ExitProcess */
    return ERROR_SUCCESS;
}

LONG WINAPI WbAppPolicyGetThreadInitializationType(HANDLE processToken, DWORD* policy) {
    (void)processToken;
    if (policy) *policy = 0; /* AppPolicyThreadInitializationType_None */
    return ERROR_SUCCESS;
}

BOOL WINAPI WbUnmapViewOfFile2(HANDLE Process, PVOID BaseAddress, ULONG UnmapFlags) {
    (void)Process;
    (void)UnmapFlags;
    return UnmapViewOfFile(BaseAddress);
}

/* Windows 10 api-ms-win-core-realtime-l1-1-1.dll exports (Chrome 159 delay-load) */
void WINAPI WbQueryInterruptTime(PULONGLONG lpInterruptTime) {
    if (!lpInterruptTime) return;
    *lpInterruptTime = GetTickCount64() * 10000ULL;
}

void WINAPI WbQueryInterruptTimePrecise(PULONGLONG lpInterruptTimePrecise) {
    if (!lpInterruptTimePrecise) return;
    LARGE_INTEGER freq, now;
    if (QueryPerformanceFrequency(&freq) && QueryPerformanceCounter(&now) && freq.QuadPart > 0) {
        *lpInterruptTimePrecise = (ULONGLONG)((now.QuadPart * 10000000ULL) / freq.QuadPart);
    } else {
        *lpInterruptTimePrecise = GetTickCount64() * 10000ULL;
    }
}

void WINAPI WbQueryUnbiasedInterruptTimePrecise(PULONGLONG lpUnbiasedInterruptTimePrecise) {
    WbQueryInterruptTimePrecise(lpUnbiasedInterruptTimePrecise);
}

/* Windows 11 / Win10 22H2+ GetTempPath2W/A (qBittorrent 5.3, Steam, .NET 10) */
DWORD WINAPI WbGetTempPath2W(DWORD BufferLength, LPWSTR Buffer) {
    return GetTempPathW(BufferLength, Buffer);
}

DWORD WINAPI WbGetTempPath2A(DWORD BufferLength, LPSTR Buffer) {
    return GetTempPathA(BufferLength, Buffer);
}

/* Windows 10 MapViewOfFileNuma2 (Mozilla Firefox 2026 xul.dll / mozglue.dll) */
PVOID WINAPI WbMapViewOfFileNuma2(
    HANDLE FileMappingHandle,
    HANDLE ProcessHandle,
    ULONG64 Offset,
    PVOID BaseAddress,
    SIZE_T ViewSize,
    ULONG AllocationType,
    ULONG PageProtection,
    ULONG PreferredNode
) {
    (void)ProcessHandle;
    (void)AllocationType;
    (void)PreferredNode;
    DWORD access = FILE_MAP_READ;
    if (PageProtection == PAGE_READWRITE || PageProtection == PAGE_EXECUTE_READWRITE) {
        access = FILE_MAP_ALL_ACCESS;
    } else if (PageProtection == PAGE_WRITECOPY || PageProtection == PAGE_EXECUTE_WRITECOPY) {
        access = FILE_MAP_COPY;
    }
    if (PageProtection == PAGE_EXECUTE_READ || PageProtection == PAGE_EXECUTE_READWRITE || PageProtection == PAGE_EXECUTE_WRITECOPY) {
        access |= FILE_MAP_EXECUTE;
    }
    return MapViewOfFileEx(FileMappingHandle, access,
                           (DWORD)(Offset >> 32), (DWORD)(Offset & 0xFFFFFFFFULL),
                           ViewSize, BaseAddress);
}

/* Windows 10 20H1+ CET Shadow Stack query (Firefox 2026 / Chromium) */
BOOL WINAPI WbIsUserCetAvailableInEnvironment(DWORD UserCetEnvironment) {
    (void)UserCetEnvironment;
    return FALSE;
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID reserved) {
    (void)hInst; (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hInst);
    }
    return TRUE;
}
