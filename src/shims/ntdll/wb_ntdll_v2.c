/*
 * WinBridge v2.0 — Extended Windows 10/11 ntdll.dll Exports (Nt*, Rtl*, Ldr*)
 * Author: Ervin (2026) | License: MIT
 */

#include <windows.h>
#include <stdint.h>
#include <string.h>

typedef LONG NTSTATUS;
#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif
#ifndef STATUS_SUCCESS
#define STATUS_SUCCESS            ((NTSTATUS)0x00000000L)
#endif
#ifndef STATUS_NOT_IMPLEMENTED
#define STATUS_NOT_IMPLEMENTED    ((NTSTATUS)0xC0000002L)
#endif
#ifndef STATUS_INVALID_PARAMETER
#define STATUS_INVALID_PARAMETER  ((NTSTATUS)0xC000000DL)
#endif
#ifndef STATUS_NOT_SUPPORTED
#define STATUS_NOT_SUPPORTED      ((NTSTATUS)0xC00000BBL)
#endif
#ifndef STATUS_NOT_SAME_OBJECT
#define STATUS_NOT_SAME_OBJECT    ((NTSTATUS)0xC000010AL)
#endif

typedef struct WB_UNICODE_STR {
    USHORT Length;
    USHORT MaximumLength;
    PWSTR  Buffer;
} WB_UNICODE_STR;

/* ============================================================================
 * 1. Virtual Memory & Section Extensions (Windows 10 1803+)
 * ============================================================================ */
NTSTATUS NTAPI WbNtAllocateVirtualMemoryEx(
    HANDLE ProcessHandle, PVOID* BaseAddress, PSIZE_T RegionSize,
    ULONG AllocationType, ULONG PageProtection, PVOID ExtendedParameters, ULONG ExtendedParameterCount
) {
    (void)ExtendedParameters; (void)ExtendedParameterCount;
    typedef NTSTATUS (NTAPI *PFN_NtAllocVM)(HANDLE, PVOID*, ULONG_PTR, PSIZE_T, ULONG, ULONG);
    PFN_NtAllocVM pFn = (PFN_NtAllocVM)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtAllocateVirtualMemory");
    if (!pFn) return STATUS_NOT_IMPLEMENTED;
    ULONG cleanType = AllocationType & ~(0x00040000u | 0x00004000u); /* strip MEM_RESERVE_PLACEHOLDER/COALESCE */
    ULONG cleanProt = PageProtection & ~0x40000000u;                  /* strip PAGE_TARGETS_INVALID */
    return pFn(ProcessHandle, BaseAddress, 0, RegionSize, cleanType, cleanProt);
}

NTSTATUS NTAPI WbNtMapViewOfSectionEx(
    HANDLE SectionHandle, HANDLE ProcessHandle, PVOID* BaseAddress, PLARGE_INTEGER SectionOffset,
    PSIZE_T ViewSize, ULONG AllocationType, ULONG PageProtection, PVOID ExtendedParameters, ULONG ExtendedParameterCount
) {
    (void)ExtendedParameters; (void)ExtendedParameterCount;
    typedef NTSTATUS (NTAPI *PFN_NtMapView)(HANDLE, HANDLE, PVOID*, ULONG_PTR, SIZE_T, PLARGE_INTEGER, PSIZE_T, ULONG, ULONG, ULONG);
    PFN_NtMapView pFn = (PFN_NtMapView)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtMapViewOfSection");
    if (!pFn) return STATUS_NOT_IMPLEMENTED;
    ULONG cleanType = AllocationType & ~0x00004000u;
    ULONG cleanProt = PageProtection & ~0x40000000u;
    return pFn(SectionHandle, ProcessHandle, BaseAddress, 0, 0, SectionOffset, ViewSize, 2 /* ViewUnmap */, cleanType, cleanProt);
}

/* ============================================================================
 * 2. Object Comparison, Directory/File & APC Extensions
 * ============================================================================ */
NTSTATUS NTAPI WbNtCompareObjects(HANDLE FirstObjectHandle, HANDLE SecondObjectHandle) {
    if (FirstObjectHandle == SecondObjectHandle) return STATUS_SUCCESS;
    /* Compare by duplicating/querying basic object info or handle identity fallback */
    BY_HANDLE_FILE_INFORMATION fi1, fi2;
    if (GetFileInformationByHandle(FirstObjectHandle, &fi1) && GetFileInformationByHandle(SecondObjectHandle, &fi2)) {
        if (fi1.dwVolumeSerialNumber == fi2.dwVolumeSerialNumber &&
            fi1.nFileIndexHigh == fi2.nFileIndexHigh &&
            fi1.nFileIndexLow == fi2.nFileIndexLow) {
            return STATUS_SUCCESS;
        }
    }
    return STATUS_NOT_SAME_OBJECT;
}

NTSTATUS NTAPI WbNtQueueApcThreadEx2(
    HANDLE ThreadHandle, HANDLE ReserveHandle, ULONG ApcFlags,
    PVOID ApcRoutine, PVOID ApcArgument1, PVOID ApcArgument2, PVOID ApcArgument3
) {
    (void)ApcFlags;
    typedef NTSTATUS (NTAPI *PFN_NtQueueApcEx)(HANDLE, HANDLE, PVOID, PVOID, PVOID, PVOID);
    PFN_NtQueueApcEx pFn = (PFN_NtQueueApcEx)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueueApcThreadEx");
    if (pFn) return pFn(ThreadHandle, ReserveHandle, ApcRoutine, ApcArgument1, ApcArgument2, ApcArgument3);
    typedef NTSTATUS (NTAPI *PFN_NtQueueApc)(HANDLE, PVOID, PVOID, PVOID, PVOID);
    PFN_NtQueueApc pOld = (PFN_NtQueueApc)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueueApcThread");
    return pOld ? pOld(ThreadHandle, ApcRoutine, ApcArgument1, ApcArgument2, ApcArgument3) : STATUS_NOT_IMPLEMENTED;
}

NTSTATUS NTAPI WbNtQueryDirectoryFileEx(
    HANDLE FileHandle, HANDLE Event, PVOID ApcRoutine, PVOID ApcContext, PVOID IoStatusBlock,
    PVOID FileInformation, ULONG Length, ULONG FileInformationClass, ULONG QueryFlags, WB_UNICODE_STR* FileName
) {
    typedef NTSTATUS (NTAPI *PFN_NtQDF)(HANDLE, HANDLE, PVOID, PVOID, PVOID, PVOID, ULONG, ULONG, BOOLEAN, WB_UNICODE_STR*, BOOLEAN);
    PFN_NtQDF pFn = (PFN_NtQDF)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryDirectoryFile");
    if (!pFn) return STATUS_NOT_IMPLEMENTED;
    BOOLEAN returnSingle = (QueryFlags & 0x2u) != 0; /* SL_RETURN_SINGLE_ENTRY */
    BOOLEAN restartScan  = (QueryFlags & 0x1u) != 0; /* SL_RESTART_SCAN */
    return pFn(FileHandle, Event, ApcRoutine, ApcContext, IoStatusBlock, FileInformation, Length,
               FileInformationClass, returnSingle, FileName, restartScan);
}

NTSTATUS NTAPI WbNtNotifyChangeDirectoryFileEx(
    HANDLE FileHandle, HANDLE Event, PVOID ApcRoutine, PVOID ApcContext, PVOID IoStatusBlock,
    PVOID Buffer, ULONG Length, ULONG CompletionFilter, BOOLEAN WatchTree, ULONG DirectoryNotifyInformationClass
) {
    (void)DirectoryNotifyInformationClass;
    typedef NTSTATUS (NTAPI *PFN_NtNCDF)(HANDLE, HANDLE, PVOID, PVOID, PVOID, PVOID, ULONG, ULONG, BOOLEAN);
    PFN_NtNCDF pFn = (PFN_NtNCDF)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtNotifyChangeDirectoryFile");
    return pFn ? pFn(FileHandle, Event, ApcRoutine, ApcContext, IoStatusBlock, Buffer, Length, CompletionFilter, WatchTree) : STATUS_NOT_IMPLEMENTED;
}

NTSTATUS NTAPI WbNtQueryInformationByName(
    PVOID ObjectAttributes, PVOID IoStatusBlock, PVOID FileInformation, ULONG Length, ULONG FileInformationClass
) {
    (void)ObjectAttributes; (void)IoStatusBlock; (void)FileInformation; (void)Length; (void)FileInformationClass;
    return STATUS_NOT_IMPLEMENTED;
}

NTSTATUS NTAPI WbNtCopyFileChunk(
    HANDLE SourceHandle, HANDLE DestHandle, HANDLE Event, PVOID IoStatusBlock, ULONG Length,
    PLARGE_INTEGER SourceOffset, PLARGE_INTEGER DestOffset, PULONG SourceKey, PULONG DestKey, ULONG Flags
) {
    (void)Event; (void)IoStatusBlock; (void)SourceKey; (void)DestKey; (void)Flags;
    if (!SourceHandle || !DestHandle || Length == 0) return STATUS_INVALID_PARAMETER;
    BYTE* tmp = (BYTE*)HeapAlloc(GetProcessHeap(), 0, Length);
    if (!tmp) return (NTSTATUS)0xC0000017L;
    OVERLAPPED ovR = {0}, ovW = {0};
    if (SourceOffset) { ovR.Offset = SourceOffset->LowPart; ovR.OffsetHigh = (DWORD)SourceOffset->HighPart; }
    if (DestOffset)   { ovW.Offset = DestOffset->LowPart;   ovW.OffsetHigh = (DWORD)DestOffset->HighPart; }
    DWORD br = 0, bw = 0;
    BOOL ok = ReadFile(SourceHandle, tmp, Length, &br, SourceOffset ? &ovR : NULL) &&
              WriteFile(DestHandle, tmp, br, &bw, DestOffset ? &ovW : NULL);
    HeapFree(GetProcessHeap(), 0, tmp);
    return ok ? STATUS_SUCCESS : (NTSTATUS)0xC0000001L;
}

ULONG NTAPI WbNtGetCurrentProcessorNumberEx(PPROCESSOR_NUMBER ProcNumber) {
    GetCurrentProcessorNumberEx(ProcNumber);
    return ProcNumber ? ProcNumber->Number : 0;
}

/* ============================================================================
 * 3. Memory Partition & Enclave Native Stubs (Graceful STATUS_NOT_SUPPORTED)
 * ============================================================================ */
NTSTATUS NTAPI WbNtCreatePartition(HANDLE ParentPartitionHandle, PHANDLE PartitionHandle, ACCESS_MASK DesiredAccess, PVOID ObjectAttributes, ULONG PreferredNode) {
    (void)ParentPartitionHandle; (void)DesiredAccess; (void)ObjectAttributes; (void)PreferredNode;
    if (PartitionHandle) *PartitionHandle = NULL;
    return STATUS_NOT_SUPPORTED;
}
NTSTATUS NTAPI WbNtOpenPartition(PHANDLE PartitionHandle, ACCESS_MASK DesiredAccess, PVOID ObjectAttributes) {
    (void)DesiredAccess; (void)ObjectAttributes;
    if (PartitionHandle) *PartitionHandle = NULL;
    return STATUS_NOT_SUPPORTED;
}
NTSTATUS NTAPI WbNtManagePartition(HANDLE TargetHandle, HANDLE SourceHandle, ULONG PartitionInformationClass, PVOID PartitionInformation, ULONG PartitionInformationLength) {
    (void)TargetHandle; (void)SourceHandle; (void)PartitionInformationClass; (void)PartitionInformation; (void)PartitionInformationLength;
    return STATUS_NOT_SUPPORTED;
}
NTSTATUS NTAPI WbNtCreateEnclave(HANDLE ProcessHandle, PVOID* BaseAddress, ULONG_PTR ZeroBits, SIZE_T Size, SIZE_T InitialCommitment, ULONG EnclaveType, PVOID EnclaveInformation, ULONG EnclaveInformationLength, PULONG EnclaveError) {
    (void)ProcessHandle; (void)BaseAddress; (void)ZeroBits; (void)Size; (void)InitialCommitment; (void)EnclaveType; (void)EnclaveInformation; (void)EnclaveInformationLength;
    if (EnclaveError) *EnclaveError = ERROR_NOT_SUPPORTED;
    return STATUS_NOT_SUPPORTED;
}
NTSTATUS NTAPI WbNtInitializeEnclave(HANDLE ProcessHandle, PVOID BaseAddress, PVOID EnclaveInformation, ULONG EnclaveInformationLength, PULONG EnclaveError) {
    (void)ProcessHandle; (void)BaseAddress; (void)EnclaveInformation; (void)EnclaveInformationLength;
    if (EnclaveError) *EnclaveError = ERROR_NOT_SUPPORTED;
    return STATUS_NOT_SUPPORTED;
}
NTSTATUS NTAPI WbNtLoadEnclaveData(HANDLE ProcessHandle, PVOID BaseAddress, PVOID Buffer, SIZE_T BufferSize, ULONG Protect, PVOID PageInformation, ULONG PageInformationLength, PSIZE_T NumberOfBytesWritten, PULONG EnclaveError) {
    (void)ProcessHandle; (void)BaseAddress; (void)Buffer; (void)BufferSize; (void)Protect; (void)PageInformation; (void)PageInformationLength;
    if (NumberOfBytesWritten) *NumberOfBytesWritten = 0;
    if (EnclaveError) *EnclaveError = ERROR_NOT_SUPPORTED;
    return STATUS_NOT_SUPPORTED;
}
NTSTATUS NTAPI WbNtCallEnclave(PVOID Routine, PVOID Parameter, BOOLEAN WaitForThread, PVOID* ReturnValue) {
    (void)Routine; (void)Parameter; (void)WaitForThread;
    if (ReturnValue) *ReturnValue = NULL;
    return STATUS_NOT_SUPPORTED;
}
NTSTATUS NTAPI WbNtTerminateEnclave(PVOID BaseAddress, BOOLEAN WaitForThread) {
    (void)BaseAddress; (void)WaitForThread;
    return STATUS_NOT_SUPPORTED;
}

/* ============================================================================
 * 4. RTL & Loader Win10 Extensions (Long Paths, SRWLock, Sandboxing, CFG)
 * ============================================================================ */
BOOLEAN NTAPI WbRtlAreLongPathsEnabled(void) {
    return TRUE;
}

VOID NTAPI WbRtlConvertSRWLockExclusiveToShared(PSRWLOCK SRWLock) {
    if (!SRWLock) return;
    ReleaseSRWLockExclusive(SRWLock);
    AcquireSRWLockShared(SRWLock);
}

NTSTATUS NTAPI WbRtlCapabilityCheck(HANDLE TokenHandle, WB_UNICODE_STR* CapabilityName, PBOOLEAN HasCapability) {
    (void)TokenHandle; (void)CapabilityName;
    if (HasCapability) *HasCapability = TRUE; /* Classic desktop Win32 apps have full access */
    return STATUS_SUCCESS;
}

NTSTATUS NTAPI WbRtlCheckSandboxedToken(HANDLE TokenHandle, PBOOLEAN IsSandboxed) {
    (void)TokenHandle;
    if (IsSandboxed) *IsSandboxed = FALSE;
    return STATUS_SUCCESS;
}

NTSTATUS NTAPI WbRtlDosLongPathNameToNtPathName_U_WithStatus(PCWSTR DosFileName, WB_UNICODE_STR* NtFileName, PWSTR* FilePart, PVOID RelativeName) {
    typedef NTSTATUS (NTAPI *PFN_DosToNt)(PCWSTR, WB_UNICODE_STR*, PWSTR*, PVOID);
    PFN_DosToNt pFn = (PFN_DosToNt)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlDosPathNameToNtPathName_U_WithStatus");
    return pFn ? pFn(DosFileName, NtFileName, FilePart, RelativeName) : STATUS_NOT_IMPLEMENTED;
}

VOID NTAPI WbRtlFillMemoryNonTemporal(VOID* Destination, SIZE_T Length, UCHAR Fill) {
    if (Destination && Length > 0) memset(Destination, Fill, Length);
}

NTSTATUS NTAPI WbRtlEncodeRemotePointer(HANDLE ProcessHandle, PVOID Ptr, PVOID* EncodedPtr) {
    (void)ProcessHandle;
    if (!EncodedPtr) return STATUS_INVALID_PARAMETER;
    *EncodedPtr = EncodePointer(Ptr);
    return STATUS_SUCCESS;
}

NTSTATUS NTAPI WbRtlDecodeRemotePointer(HANDLE ProcessHandle, PVOID Ptr, PVOID* DecodedPtr) {
    (void)ProcessHandle;
    if (!DecodedPtr) return STATUS_INVALID_PARAMETER;
    *DecodedPtr = DecodePointer(Ptr);
    return STATUS_SUCCESS;
}

VOID NTAPI WbRtlCaptureContext2(PCONTEXT ContextRecord) {
    if (ContextRecord) RtlCaptureContext(ContextRecord);
}

NTSTATUS NTAPI WbRtlConvertDeviceFamilyInfoToString(PULONG PulDeviceFamilyBufferSize, PULONG PulDeviceFormBufferSize, PWSTR DeviceFamily, PWSTR DeviceForm) {
    const wchar_t* fam = L"Windows.Desktop";
    const wchar_t* frm = L"Desktop";
    ULONG famBytes = (ULONG)((wcslen(fam) + 1) * sizeof(wchar_t));
    ULONG frmBytes = (ULONG)((wcslen(frm) + 1) * sizeof(wchar_t));
    if (PulDeviceFamilyBufferSize && DeviceFamily && *PulDeviceFamilyBufferSize >= famBytes) memcpy(DeviceFamily, fam, famBytes);
    if (PulDeviceFormBufferSize && DeviceForm && *PulDeviceFormBufferSize >= frmBytes) memcpy(DeviceForm, frm, frmBytes);
    if (PulDeviceFamilyBufferSize) *PulDeviceFamilyBufferSize = famBytes;
    if (PulDeviceFormBufferSize) *PulDeviceFormBufferSize = frmBytes;
    return STATUS_SUCCESS;
}

BOOLEAN NTAPI WbLdrControlFlowGuardEnforced(void) {
    return FALSE;
}

NTSTATUS NTAPI WbLdrIsModuleSxsRedirected(PVOID DllHandle) {
    (void)DllHandle;
    return STATUS_SUCCESS;
}

NTSTATUS NTAPI WbLdrUpdatePackageSearchPath(PCWSTR SearchPath) {
    (void)SearchPath;
    return STATUS_SUCCESS;
}

/* ============================================================================
 * 5. WinBridge v2.2 — Universal Win10 NTDLL State Separation & Package Identity
 * ============================================================================ */
BOOLEAN NTAPI WbRtlIsStateSeparationEnabled(void) {
    return FALSE;
}

NTSTATUS NTAPI WbRtlGetPersistedStateLocation(PCWSTR SourceID, PCWSTR CustomValue, PCWSTR DefaultPath, ULONG StateLocationType, PWCHAR TargetPath, ULONG BufferLengthIn, PULONG BufferLengthOut) {
    (void)SourceID; (void)CustomValue; (void)StateLocationType;
    if (!DefaultPath) return (NTSTATUS)0xC0000034L; /* STATUS_OBJECT_NAME_NOT_FOUND */
    ULONG need = (ULONG)((wcslen(DefaultPath) + 1) * sizeof(wchar_t));
    if (BufferLengthOut) *BufferLengthOut = need;
    if (!TargetPath || BufferLengthIn < need) return (NTSTATUS)0x80000005L; /* STATUS_BUFFER_OVERFLOW */
    memcpy(TargetPath, DefaultPath, need);
    return STATUS_SUCCESS;
}

NTSTATUS NTAPI WbRtlQueryPackageIdentity(HANDLE TokenHandle, PWSTR PackageFullName, PSIZE_T PackageSize, PWSTR PackageRelativeApplicationId, PSIZE_T AppIdSize, PBOOLEAN Packaged) {
    (void)TokenHandle; (void)PackageFullName; (void)PackageSize; (void)PackageRelativeApplicationId; (void)AppIdSize;
    if (Packaged) *Packaged = FALSE;
    return (NTSTATUS)0xC0000225L; /* STATUS_NOT_FOUND (classic Win32 desktop app) */
}

NTSTATUS NTAPI WbRtlQueryPackageIdentityEx(HANDLE TokenHandle, PWSTR PackageFullName, PSIZE_T PackageSize, PWSTR PackageRelativeApplicationId, PSIZE_T AppIdSize, PVOID PackageFlags, PBOOLEAN Packaged) {
    (void)PackageFlags;
    return WbRtlQueryPackageIdentity(TokenHandle, PackageFullName, PackageSize, PackageRelativeApplicationId, AppIdSize, Packaged);
}

NTSTATUS NTAPI WbNtCompareSigningLevels(UCHAR First, UCHAR Second) {
    return (First >= Second) ? STATUS_SUCCESS : (NTSTATUS)0xC0000428L;
}

VOID NTAPI WbLdrFastFailInLoaderCallout(void) {
    __fastfail(1);
}

static char g_PlaceholderMode = 2; /* PHCM_EXPOSE_PLACEHOLDERS */
char NTAPI WbRtlSetProcessPlaceholderCompatibilityMode(char Mode) {
    char prev = g_PlaceholderMode;
    g_PlaceholderMode = Mode;
    return prev;
}
char NTAPI WbRtlQueryProcessPlaceholderCompatibilityMode(void) {
    return g_PlaceholderMode;
}
