/*
 * WinBridge — NT 10.0 Native Translation Shim (wb_ntdll.dll)
 * Author: Ervin (2026) | License: MIT
 *
 * Implements:
 *   - RtlAddGrowableFunctionTable / RtlGrowFunctionTable / RtlDeleteGrowableFunctionTable (.NET 8-11 CoreCLR)
 *   - RtlGetSystemTimePrecise (QPC-interpolated sub-ms UTC on Win7 SP1)
 *   - NtAlertThreadByThreadId / NtWaitForAlertByThreadId
 *   - WNF state store (NtQueryWnfStateData / NtUpdateWnfStateData / NtQueryWnfStateNameInformation)
 *   - ApiSetQueryApiSetPresence / ApiSetQueryApiSetPresenceEx
 *   - Caller-aware RtlGetVersion
 */

#include <windows.h>
#include <intrin.h>
#include <stdint.h>
#include <string.h>
#include "winbridge/wb_common.h"

#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((LONG)(Status)) >= 0)
#endif

#ifndef STATUS_SUCCESS
#define STATUS_SUCCESS              ((LONG)0x00000000L)
#endif
#ifndef STATUS_INVALID_PARAMETER
#define STATUS_INVALID_PARAMETER    ((LONG)0xC000000DL)
#endif
#ifndef STATUS_NO_MEMORY
#define STATUS_NO_MEMORY            ((LONG)0xC0000017L)
#endif
#ifndef STATUS_BUFFER_TOO_SMALL
#define STATUS_BUFFER_TOO_SMALL     ((LONG)0xC0000023L)
#endif
#ifndef STATUS_TIMEOUT
#define STATUS_TIMEOUT              ((LONG)0x00000102L)
#endif
#ifndef STATUS_ALERTED
#define STATUS_ALERTED              ((LONG)0x00000101L)
#endif

typedef struct _WB_UNICODE_STR {
    USHORT Length;
    USHORT MaximumLength;
    PWSTR  Buffer;
} WB_UNICODE_STR;

/* ============================================================================
 * 1. Growable Function Tables (.NET 8-11 CoreCLR x64 dynamic unwind support)
 * ============================================================================ */
typedef struct _WB_GROWABLE_TABLE {
    PVOID     FunctionTable;
    DWORD     EntryCount;
    DWORD     MaximumEntryCount;
    ULONG_PTR RangeBase;
    ULONG_PTR RangeEnd;
    int       Registered;
} WB_GROWABLE_TABLE;

static SRWLOCK g_GrowTableLock = SRWLOCK_INIT;

LONG WINAPI WbRtlAddGrowableFunctionTable(
    PVOID*    DynamicTable,
    PVOID     FunctionTable,
    DWORD     EntryCount,
    DWORD     MaximumEntryCount,
    ULONG_PTR RangeBase,
    ULONG_PTR RangeEnd
) {
    if (!DynamicTable || !FunctionTable || EntryCount > MaximumEntryCount || RangeBase >= RangeEnd) {
        return STATUS_INVALID_PARAMETER;
    }

    WB_GROWABLE_TABLE* tbl = (WB_GROWABLE_TABLE*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(WB_GROWABLE_TABLE));
    if (!tbl) return STATUS_NO_MEMORY;

    tbl->FunctionTable     = FunctionTable;
    tbl->EntryCount        = EntryCount;
    tbl->MaximumEntryCount = MaximumEntryCount;
    tbl->RangeBase         = RangeBase;
    tbl->RangeEnd          = RangeEnd;

    AcquireSRWLockExclusive(&g_GrowTableLock);
#if defined(_M_X64) || defined(_M_AMD64)
    if (EntryCount > 0) {
        tbl->Registered = RtlAddFunctionTable((PRUNTIME_FUNCTION)FunctionTable, EntryCount, RangeBase) ? 1 : 0;
    }
#endif
    ReleaseSRWLockExclusive(&g_GrowTableLock);

    *DynamicTable = tbl;
    WbLogEvent(WB_LOG_TRACE, "wb_ntdll", "RtlAddGrowableFunctionTable registered dynamic unwind table");
    return STATUS_SUCCESS;
}

void WINAPI WbRtlGrowFunctionTable(PVOID DynamicTable, DWORD NewEntryCount) {
    if (!DynamicTable) return;
    WB_GROWABLE_TABLE* tbl = (WB_GROWABLE_TABLE*)DynamicTable;

    AcquireSRWLockExclusive(&g_GrowTableLock);
    if (NewEntryCount <= tbl->MaximumEntryCount) {
#if defined(_M_X64) || defined(_M_AMD64)
        if (tbl->Registered) {
            RtlDeleteFunctionTable((PRUNTIME_FUNCTION)tbl->FunctionTable);
            tbl->Registered = 0;
        }
        tbl->EntryCount = NewEntryCount;
        if (NewEntryCount > 0) {
            tbl->Registered = RtlAddFunctionTable((PRUNTIME_FUNCTION)tbl->FunctionTable, NewEntryCount, tbl->RangeBase) ? 1 : 0;
        }
#else
        tbl->EntryCount = NewEntryCount;
#endif
    }
    ReleaseSRWLockExclusive(&g_GrowTableLock);
}

void WINAPI WbRtlDeleteGrowableFunctionTable(PVOID DynamicTable) {
    if (!DynamicTable) return;
    WB_GROWABLE_TABLE* tbl = (WB_GROWABLE_TABLE*)DynamicTable;

    AcquireSRWLockExclusive(&g_GrowTableLock);
#if defined(_M_X64) || defined(_M_AMD64)
    if (tbl->Registered) {
        RtlDeleteFunctionTable((PRUNTIME_FUNCTION)tbl->FunctionTable);
        tbl->Registered = 0;
    }
#endif
    ReleaseSRWLockExclusive(&g_GrowTableLock);
    HeapFree(GetProcessHeap(), 0, tbl);
}

/* ============================================================================
 * 2. RtlGetSystemTimePrecise (QPC-interpolated 100ns UTC on Win7 SP1)
 * ============================================================================ */
static INIT_ONCE     g_TimeInitOnce = INIT_ONCE_STATIC_INIT;
static LARGE_INTEGER g_QpcFreq      = { 0 };
static LARGE_INTEGER g_BaseQpc      = { 0 };
static ULONGLONG     g_BaseFileTime = 0;

static BOOL CALLBACK WbInitPreciseClock(PINIT_ONCE once, PVOID param, PVOID* ctx) {
    (void)once; (void)param; (void)ctx;
    FILETIME ft;
    QueryPerformanceFrequency(&g_QpcFreq);
    GetSystemTimeAsFileTime(&ft);
    QueryPerformanceCounter(&g_BaseQpc);
    g_BaseFileTime = ((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    return TRUE;
}

LONGLONG WINAPI WbRtlGetSystemTimePrecise(void) {
    InitOnceExecuteOnce(&g_TimeInitOnce, WbInitPreciseClock, NULL, NULL);
    LARGE_INTEGER nowQpc;
    QueryPerformanceCounter(&nowQpc);
    if (g_QpcFreq.QuadPart <= 0) {
        FILETIME ft;
        GetSystemTimeAsFileTime(&ft);
        return (LONGLONG)(((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime);
    }
    LONGLONG deltaTicks = nowQpc.QuadPart - g_BaseQpc.QuadPart;
    LONGLONG sec = deltaTicks / g_QpcFreq.QuadPart;
    LONGLONG rem = deltaTicks % g_QpcFreq.QuadPart;
    LONGLONG delta100ns = sec * 10000000LL + (rem * 10000000LL) / g_QpcFreq.QuadPart;
    return (LONGLONG)(g_BaseFileTime + (ULONGLONG)delta100ns);
}

/* ============================================================================
 * 3. NtAlertThreadByThreadId / NtWaitForAlertByThreadId
 * ============================================================================ */
#define WB_ALERT_BUCKETS 128

typedef struct _WB_ALERT_SLOT {
    DWORD  tid;
    int    alerted;
    HANDLE hEvent;
    int    inUse;
} WB_ALERT_SLOT;

static SRWLOCK       g_AlertLock = SRWLOCK_INIT;
static WB_ALERT_SLOT g_AlertSlots[WB_ALERT_BUCKETS];

static WB_ALERT_SLOT* WbFindOrCreateAlertSlotLocked(DWORD tid) {
    WB_ALERT_SLOT* freeSlot = NULL;
    for (int i = 0; i < WB_ALERT_BUCKETS; ++i) {
        if (g_AlertSlots[i].inUse && g_AlertSlots[i].tid == tid) {
            return &g_AlertSlots[i];
        }
        if (!g_AlertSlots[i].inUse && !freeSlot) {
            freeSlot = &g_AlertSlots[i];
        }
    }
    if (freeSlot) {
        freeSlot->tid     = tid;
        freeSlot->alerted = 0;
        freeSlot->hEvent  = CreateEventW(NULL, FALSE, FALSE, NULL);
        freeSlot->inUse   = 1;
    }
    return freeSlot;
}

LONG WINAPI WbNtAlertThreadByThreadId(HANDLE ThreadId) {
    DWORD tid = (DWORD)(ULONG_PTR)ThreadId;
    if (tid == 0) return STATUS_INVALID_PARAMETER;

    AcquireSRWLockExclusive(&g_AlertLock);
    WB_ALERT_SLOT* slot = WbFindOrCreateAlertSlotLocked(tid);
    if (slot) {
        slot->alerted = 1;
        if (slot->hEvent) SetEvent(slot->hEvent);
    }
    ReleaseSRWLockExclusive(&g_AlertLock);
    return slot ? STATUS_SUCCESS : STATUS_NO_MEMORY;
}

LONG WINAPI WbNtWaitForAlertByThreadId(PVOID Address, PLARGE_INTEGER Timeout) {
    (void)Address;
    DWORD tid = GetCurrentThreadId();
    HANDLE hWait = NULL;

    AcquireSRWLockExclusive(&g_AlertLock);
    WB_ALERT_SLOT* slot = WbFindOrCreateAlertSlotLocked(tid);
    if (!slot) {
        ReleaseSRWLockExclusive(&g_AlertLock);
        return STATUS_NO_MEMORY;
    }
    if (slot->alerted) {
        slot->alerted = 0;
        ReleaseSRWLockExclusive(&g_AlertLock);
        return STATUS_ALERTED;
    }
    hWait = slot->hEvent;
    ReleaseSRWLockExclusive(&g_AlertLock);

    DWORD waitMs = INFINITE;
    if (Timeout) {
        if (Timeout->QuadPart < 0) {
            LONGLONG rel100ns = -Timeout->QuadPart;
            waitMs = (DWORD)(rel100ns / 10000LL);
        } else if (Timeout->QuadPart == 0) {
            waitMs = 0;
        } else {
            LONGLONG now100ns = WbRtlGetSystemTimePrecise();
            waitMs = (Timeout->QuadPart > now100ns)
                ? (DWORD)((Timeout->QuadPart - now100ns) / 10000LL)
                : 0;
        }
    }

    DWORD res = WaitForSingleObject(hWait, waitMs);
    if (res == WAIT_OBJECT_0) {
        AcquireSRWLockExclusive(&g_AlertLock);
        slot->alerted = 0;
        ReleaseSRWLockExclusive(&g_AlertLock);
        return STATUS_ALERTED;
    }
    return STATUS_TIMEOUT;
}

/* ============================================================================
 * 4. Windows Notification Facility (WNF) In-Process State Store
 * ============================================================================ */
#define WB_WNF_MAX_SLOTS 64
#define WB_WNF_MAX_DATA  256

typedef struct _WB_WNF_ENTRY {
    uint64_t name;
    ULONG    changeStamp;
    ULONG    size;
    BYTE     data[WB_WNF_MAX_DATA];
    int      inUse;
} WB_WNF_ENTRY;

static SRWLOCK      g_WnfLock = SRWLOCK_INIT;
static WB_WNF_ENTRY g_WnfStore[WB_WNF_MAX_SLOTS];

LONG WINAPI WbNtUpdateWnfStateData(
    const uint64_t* StateName,
    const void*     Buffer,
    ULONG           Length,
    const void*     TypeId,
    const void*     ExplicitScope,
    ULONG           MatchingChangeStamp,
    ULONG           CheckStamp
) {
    (void)TypeId; (void)ExplicitScope; (void)MatchingChangeStamp; (void)CheckStamp;
    if (!StateName || Length > WB_WNF_MAX_DATA) return STATUS_INVALID_PARAMETER;

    AcquireSRWLockExclusive(&g_WnfLock);
    WB_WNF_ENTRY* target = NULL;
    for (int i = 0; i < WB_WNF_MAX_SLOTS; ++i) {
        if (g_WnfStore[i].inUse && g_WnfStore[i].name == *StateName) {
            target = &g_WnfStore[i];
            break;
        }
        if (!g_WnfStore[i].inUse && !target) {
            target = &g_WnfStore[i];
        }
    }
    if (!target) {
        ReleaseSRWLockExclusive(&g_WnfLock);
        return STATUS_NO_MEMORY;
    }

    target->inUse = 1;
    target->name  = *StateName;
    target->size  = Length;
    if (Buffer && Length > 0) memcpy(target->data, Buffer, Length);
    target->changeStamp++;
    ReleaseSRWLockExclusive(&g_WnfLock);
    return STATUS_SUCCESS;
}

LONG WINAPI WbNtQueryWnfStateData(
    const uint64_t* StateName,
    const void*     TypeId,
    const void*     ExplicitScope,
    ULONG*          ChangeStamp,
    void*           Buffer,
    ULONG*          BufferSize
) {
    (void)TypeId; (void)ExplicitScope;
    if (!StateName || !ChangeStamp || !BufferSize) return STATUS_INVALID_PARAMETER;

    AcquireSRWLockShared(&g_WnfLock);
    for (int i = 0; i < WB_WNF_MAX_SLOTS; ++i) {
        if (g_WnfStore[i].inUse && g_WnfStore[i].name == *StateName) {
            *ChangeStamp = g_WnfStore[i].changeStamp;
            if (*BufferSize < g_WnfStore[i].size) {
                *BufferSize = g_WnfStore[i].size;
                ReleaseSRWLockShared(&g_WnfLock);
                return STATUS_BUFFER_TOO_SMALL;
            }
            if (Buffer && g_WnfStore[i].size > 0) {
                memcpy(Buffer, g_WnfStore[i].data, g_WnfStore[i].size);
            }
            *BufferSize = g_WnfStore[i].size;
            ReleaseSRWLockShared(&g_WnfLock);
            return STATUS_SUCCESS;
        }
    }
    ReleaseSRWLockShared(&g_WnfLock);

    /* Uninitialized WNF states return STATUS_SUCCESS with 0 bytes & stamp 0 on Windows 10 */
    *ChangeStamp = 0;
    *BufferSize  = 0;
    return STATUS_SUCCESS;
}

LONG WINAPI WbNtQueryWnfStateNameInformation(
    const uint64_t* StateName,
    ULONG           NameInfoClass,
    const void*     ExplicitScope,
    void*           InfoBuffer,
    ULONG           InfoBufferSize
) {
    (void)StateName; (void)NameInfoClass; (void)ExplicitScope;
    if (!InfoBuffer || InfoBufferSize < sizeof(ULONG)) return STATUS_BUFFER_TOO_SMALL;
    *(ULONG*)InfoBuffer = 1; /* State name exists */
    return STATUS_SUCCESS;
}

/* ============================================================================
 * 5. ApiSetQueryApiSetPresence & Caller-Aware RtlGetVersion
 * ============================================================================ */
LONG WINAPI WbApiSetQueryApiSetPresence(const WB_UNICODE_STR* Namespace, BOOLEAN* Present) {
    if (!Namespace || !Namespace->Buffer || !Present) return STATUS_INVALID_PARAMETER;
    wchar_t tmp[160];
    size_t chars = Namespace->Length / sizeof(wchar_t);
    if (chars >= 160) chars = 159;
    memcpy(tmp, Namespace->Buffer, chars * sizeof(wchar_t));
    tmp[chars] = L'\0';
    *Present = WbQueryApiSetPresenceW(tmp) ? TRUE : FALSE;
    return STATUS_SUCCESS;
}

LONG WINAPI WbApiSetQueryApiSetPresenceEx(const WB_UNICODE_STR* Namespace, BOOLEAN* IsInSchema, BOOLEAN* Present) {
    BOOLEAN p = FALSE;
    LONG st = WbApiSetQueryApiSetPresence(Namespace, &p);
    if (IsInSchema) *IsInSchema = p;
    if (Present)    *Present    = p;
    return st;
}

LONG WINAPI WbRtlGetVersion(void* lpVersionInformation) {
    return WbSpoofRtlGetVersion(lpVersionInformation, _ReturnAddress());
}

/* v0.3: Cygwin/MSYS2 pending-APC flush & modern section/processor helpers */
LONG WINAPI WbNtTestAlert(void) {
    SleepEx(0, TRUE);
    return STATUS_SUCCESS;
}

BOOLEAN WINAPI WbRtlIsProcessorFeaturePresent(ULONG ProcessorFeature) {
    if (ProcessorFeature >= 36 && ProcessorFeature <= 40) {
        int info[4] = { 0, 0, 0, 0 };
        __cpuid(info, 1);
        if (ProcessorFeature == 36) return (info[2] & (1 << 9))  ? TRUE : FALSE;
        if (ProcessorFeature == 37) return (info[2] & (1 << 19)) ? TRUE : FALSE;
        if (ProcessorFeature == 38) return (info[2] & (1 << 20)) ? TRUE : FALSE;
        if (ProcessorFeature == 39) return (info[2] & (1 << 28)) ? TRUE : FALSE;
        if (ProcessorFeature == 40) {
            int maxLeaf[4] = { 0, 0, 0, 0 };
            __cpuid(maxLeaf, 0);
            if (maxLeaf[0] >= 7) {
                int ext[4] = { 0, 0, 0, 0 };
                __cpuidex(ext, 7, 0);
                return (ext[1] & (1 << 5)) ? TRUE : FALSE;
            }
            return FALSE;
        }
    }
    return IsProcessorFeaturePresent(ProcessorFeature) ? TRUE : FALSE;
}

LONG WINAPI WbNtCreateSectionEx(
    PHANDLE SectionHandle,
    ACCESS_MASK DesiredAccess,
    PVOID ObjectAttributes,
    PLARGE_INTEGER MaximumSize,
    ULONG SectionPageProtection,
    ULONG AllocationAttributes,
    HANDLE FileHandle,
    PVOID ExtendedParameters,
    ULONG ExtendedParameterCount
) {
    (void)ObjectAttributes; (void)ExtendedParameters; (void)ExtendedParameterCount;
    if (!SectionHandle) return STATUS_INVALID_PARAMETER;
    DWORD hi = MaximumSize ? (DWORD)MaximumSize->HighPart : 0;
    DWORD lo = MaximumSize ? (DWORD)MaximumSize->LowPart  : 0;
    HANDLE h = CreateFileMappingW(
        FileHandle ? FileHandle : INVALID_HANDLE_VALUE,
        NULL, SectionPageProtection | (AllocationAttributes & 0xFF000000u), hi, lo, NULL
    );
    (void)DesiredAccess;
    if (!h) return STATUS_NO_MEMORY;
    *SectionHandle = h;
    return STATUS_SUCCESS;
}

void WINAPI WbRtlGetDeviceFamilyInfoEnum(ULONGLONG* pullUAPInfo, ULONG* pulDeviceFamily, ULONG* pulDeviceForm) {
    if (pullUAPInfo)     *pullUAPInfo     = 0x000A00004A650001ULL; /* Win10 Desktop UAP */
    if (pulDeviceFamily) *pulDeviceFamily = 3u; /* DEVICEFAMILYINFOENUM_DESKTOP */
    if (pulDeviceForm)   *pulDeviceForm   = 1u; /* DEVICEFAMILYDEVICEFORM_DESKTOP */
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID reserved) {
    (void)hInst; (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hInst);
    }
    return TRUE;
}
