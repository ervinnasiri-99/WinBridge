#pragma once
/*
 * WinBridge — WDK / Standalone MSVC /kernel Header Compatibility Bridge
 * Author: Ervin (2026) | License: MIT
 *
 * When WDK is installed (WB_HAS_WDK=1), includes real <ntddk.h>.
 * When WDK is absent (WB_HAS_WDK=0), provides exact NT 6.1/6.3 kernel ABI
 * definitions so winbridge_drv.c compiles cleanly under MSVC /kernel /W4.
 */

#if defined(WB_HAS_WDK) && WB_HAS_WDK == 1
#include <ntddk.h>
#else

#include <stdint.h>
#include <stddef.h>

typedef long               NTSTATUS;
typedef unsigned char      BOOLEAN;
typedef unsigned char      UCHAR;
typedef unsigned short     USHORT;
typedef unsigned long      ULONG;
typedef unsigned long long ULONGLONG;
typedef long long          LONGLONG;
typedef intptr_t           LONG_PTR;
typedef uintptr_t          ULONG_PTR;
typedef size_t             SIZE_T;
typedef void*              PVOID;
typedef void*              HANDLE;
typedef wchar_t            WCHAR;
typedef char               CHAR;
typedef const wchar_t*     PCWSTR;
typedef wchar_t*           PWSTR;
typedef const char*        PCSTR;
typedef char               CCHAR;

#ifndef NTAPI
#define NTAPI __stdcall
#endif

#ifndef TRUE
#define TRUE  1
#define FALSE 0
#endif

#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

#ifndef UNREFERENCED_PARAMETER
#define UNREFERENCED_PARAMETER(P) (void)(P)
#endif

#ifndef STATUS_SUCCESS
#define STATUS_SUCCESS                   ((NTSTATUS)0x00000000L)
#define STATUS_UNSUCCESSFUL              ((NTSTATUS)0xC0000001L)
#define STATUS_NOT_IMPLEMENTED           ((NTSTATUS)0xC0000002L)
#define STATUS_INVALID_PARAMETER         ((NTSTATUS)0xC000000DL)
#define STATUS_INVALID_DEVICE_REQUEST    ((NTSTATUS)0xC0000010L)
#define STATUS_BUFFER_TOO_SMALL          ((NTSTATUS)0xC0000023L)
#define STATUS_INSUFFICIENT_RESOURCES    ((NTSTATUS)0xC000009AL)
#define STATUS_OBJECT_NAME_NOT_FOUND     ((NTSTATUS)0xC0000034L)
#endif

#define FILE_DEVICE_SECURE_OPEN 0x00000100
#define DO_BUFFERED_IO          0x00000004
#define DO_DEVICE_INITIALIZING  0x00000080

#define IRP_MJ_CREATE           0x00
#define IRP_MJ_CLOSE            0x02
#define IRP_MJ_DEVICE_CONTROL   0x0E
#define IRP_MJ_MAXIMUM_FUNCTION 0x1B

#define IO_NO_INCREMENT         0

typedef struct _UNICODE_STRING {
    USHORT Length;
    USHORT MaximumLength;
    PWSTR  Buffer;
} UNICODE_STRING, *PUNICODE_STRING;
typedef const UNICODE_STRING* PCUNICODE_STRING;

typedef struct _LIST_ENTRY {
    struct _LIST_ENTRY* Flink;
    struct _LIST_ENTRY* Blink;
} LIST_ENTRY, *PLIST_ENTRY;

typedef struct _IO_STATUS_BLOCK {
    union {
        NTSTATUS Status;
        PVOID    Pointer;
    };
    ULONG_PTR Information;
} IO_STATUS_BLOCK, *PIO_STATUS_BLOCK;

typedef struct _IO_STACK_LOCATION {
    UCHAR MajorFunction;
    UCHAR MinorFunction;
    UCHAR Flags;
    UCHAR Control;
    union {
        struct {
            ULONG OutputBufferLength;
            ULONG InputBufferLength;
            ULONG IoControlCode;
            PVOID Type3InputBuffer;
        } DeviceIoControl;
    } Parameters;
} IO_STACK_LOCATION, *PIO_STACK_LOCATION;

typedef struct _IRP {
    IO_STATUS_BLOCK IoStatus;
    union {
        PVOID SystemBuffer;
    } AssociatedIrp;
    PIO_STACK_LOCATION CurrentStackLocation;
} IRP, *PIRP;

typedef struct _DEVICE_OBJECT {
    ULONG Flags;
    PVOID DeviceExtension;
} DEVICE_OBJECT, *PDEVICE_OBJECT;

typedef struct _DRIVER_OBJECT DRIVER_OBJECT, *PDRIVER_OBJECT;
typedef void     (__stdcall *PDRIVER_UNLOAD)(PDRIVER_OBJECT DriverObject);
typedef NTSTATUS (__stdcall *PDRIVER_DISPATCH)(PDEVICE_OBJECT DeviceObject, PIRP Irp);

struct _DRIVER_OBJECT {
    PDRIVER_UNLOAD   DriverUnload;
    PDRIVER_DISPATCH MajorFunction[IRP_MJ_MAXIMUM_FUNCTION + 1];
};

typedef struct _PS_CREATE_NOTIFY_INFO {
    SIZE_T           Size;
    ULONG            Flags;
    HANDLE           ParentProcessId;
    PVOID            CreatingThreadId;
    PVOID            FileObject;
    PCUNICODE_STRING ImageFileName;
    PCUNICODE_STRING CommandLine;
    NTSTATUS         CreationStatus;
} PS_CREATE_NOTIFY_INFO, *PPS_CREATE_NOTIFY_INFO;

typedef struct _IMAGE_INFO {
    ULONG_PTR Properties;
    PVOID     ImageBase;
    ULONG     ImageSelector;
    SIZE_T    ImageSize;
    ULONG     ImageSectionNumber;
} IMAGE_INFO, *PIMAGE_INFO;

typedef void (__stdcall *PCREATE_PROCESS_NOTIFY_ROUTINE_EX)(
    PVOID Process,
    HANDLE ProcessId,
    PPS_CREATE_NOTIFY_INFO CreateInfo
);

typedef void (__stdcall *PLOAD_IMAGE_NOTIFY_ROUTINE)(
    PUNICODE_STRING FullImageName,
    HANDLE ProcessId,
    PIMAGE_INFO ImageInfo
);

typedef struct _KSPIN_LOCK_COMPAT {
    ULONG_PTR Lock;
} KSPIN_LOCK, *PKSPIN_LOCK;
typedef UCHAR KIRQL, *PKIRQL;

typedef struct _RTL_OSVERSIONINFOW {
    ULONG dwOSVersionInfoSize;
    ULONG dwMajorVersion;
    ULONG dwMinorVersion;
    ULONG dwBuildNumber;
    ULONG dwPlatformId;
    WCHAR szCSDVersion[128];
} RTL_OSVERSIONINFOW, *PRTL_OSVERSIONINFOW;

typedef enum _POOL_TYPE {
    NonPagedPool = 0,
    PagedPool = 1,
    NonPagedPoolNx = 512
} POOL_TYPE;

/* Imported NT kernel executive routines */
__declspec(dllimport) void     __stdcall RtlInitUnicodeString(PUNICODE_STRING DestinationString, PCWSTR SourceString);
__declspec(dllimport) NTSTATUS __stdcall RtlGetVersion(PRTL_OSVERSIONINFOW lpVersionInformation);
__declspec(dllimport) NTSTATUS __stdcall IoCreateDevice(PDRIVER_OBJECT DriverObject, ULONG DeviceExtensionSize, PUNICODE_STRING DeviceName, ULONG DeviceType, ULONG DeviceCharacteristics, BOOLEAN Exclusive, PDEVICE_OBJECT* DeviceObject);
__declspec(dllimport) void     __stdcall IoDeleteDevice(PDEVICE_OBJECT DeviceObject);
__declspec(dllimport) NTSTATUS __stdcall IoCreateSymbolicLink(PUNICODE_STRING SymbolicLinkName, PUNICODE_STRING DeviceName);
__declspec(dllimport) NTSTATUS __stdcall IoDeleteSymbolicLink(PUNICODE_STRING SymbolicLinkName);
__declspec(dllimport) void     __stdcall IoCompleteRequest(PIRP Irp, CCHAR PriorityBoost);
__declspec(dllimport) NTSTATUS __stdcall PsSetCreateProcessNotifyRoutineEx(PCREATE_PROCESS_NOTIFY_ROUTINE_EX NotifyRoutine, BOOLEAN Remove);
__declspec(dllimport) NTSTATUS __stdcall PsSetLoadImageNotifyRoutine(PLOAD_IMAGE_NOTIFY_ROUTINE NotifyRoutine);
__declspec(dllimport) NTSTATUS __stdcall PsRemoveLoadImageNotifyRoutine(PLOAD_IMAGE_NOTIFY_ROUTINE NotifyRoutine);
__declspec(dllimport) void     __stdcall KeInitializeSpinLock(PKSPIN_LOCK SpinLock);
__declspec(dllimport) void     __stdcall KeAcquireSpinLock(PKSPIN_LOCK SpinLock, PKIRQL OldIrql);
__declspec(dllimport) void     __stdcall KeReleaseSpinLock(PKSPIN_LOCK SpinLock, KIRQL NewIrql);
__declspec(dllimport) PVOID    __stdcall ExAllocatePoolWithTag(POOL_TYPE PoolType, SIZE_T NumberOfBytes, ULONG Tag);
__declspec(dllimport) void     __stdcall ExFreePoolWithTag(PVOID P, ULONG Tag);
__declspec(dllimport) ULONG    __cdecl   DbgPrintEx(ULONG ComponentId, ULONG Level, PCSTR Format, ...);

#define DPFLTR_IHVDRIVER_ID 77
#define DPFLTR_INFO_LEVEL   3
#define DPFLTR_ERROR_LEVEL  0

static inline PIO_STACK_LOCATION IoGetCurrentIrpStackLocation(PIRP Irp) {
    return Irp->CurrentStackLocation;
}

#endif /* WB_HAS_WDK */
