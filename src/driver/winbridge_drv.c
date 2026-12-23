/*
 * WinBridge — Optional PatchGuard-Safe Companion Kernel Driver (winbridge.sys)
 * Author: Ervin (2026) | License: MIT
 *
 * Uses strictly documented Windows NT 6.1 / 6.3 kernel callbacks:
 *   - PsSetCreateProcessNotifyRoutineEx (per-app & Windows Service policy tracking + child propagation)
 *   - PsSetLoadImageNotifyRoutine (early module load observation)
 *   - IOCTL control device (\\Device\\WinBridgeDrv -> \\\\.\\WinBridgeDrv)
 *
 * Zero SSDT hooks, zero ntoskrnl.exe binary patches, 100% PatchGuard-safe.
 */

#include "winbridge/km_compat.h"
#include "winbridge/wb_common.h"
#include "winbridge/wb_ioctl.h"

#define WB_TRACKED_PID_CAP 256

typedef struct _WB_TRACKED_PID {
    HANDLE   pid;
    uint32_t target_os;
    uint32_t flags;
    BOOLEAN  active;
} WB_TRACKED_PID;

typedef struct _WB_DRV_STATE {
    PDEVICE_OBJECT      device_object;
    KSPIN_LOCK          lock;
    BOOLEAN             process_cb_registered;
    BOOLEAN             image_cb_registered;
    uint32_t            nt_major;
    uint32_t            nt_minor;
    uint32_t            nt_build;
    uint32_t            policy_count;
    WB_DRV_POLICY_ENTRY policies[WB_DRV_MAX_POLICIES];
    WB_TRACKED_PID      tracked_pids[WB_TRACKED_PID_CAP];
    WB_DRV_TELEMETRY    telemetry;
} WB_DRV_STATE;

static WB_DRV_STATE g_Drv;

static WCHAR WbKmToLowerW(WCHAR c) {
    return (c >= L'A' && c <= L'Z') ? (WCHAR)(c + (L'a' - L'A')) : c;
}

static void WbKmZero(void* dst, SIZE_T len) {
    UCHAR* p = (UCHAR*)dst;
    while (len--) *p++ = 0;
}

static void WbKmCopy(void* dst, const void* src, SIZE_T len) {
    UCHAR* d = (UCHAR*)dst;
    const UCHAR* s = (const UCHAR*)src;
    while (len--) *d++ = *s++;
}

static SIZE_T WbKmWcsLen(const WCHAR* s, SIZE_T maxChars) {
    SIZE_T n = 0;
    if (!s) return 0;
    while (n < maxChars && s[n] != L'\0') ++n;
    return n;
}

/* Case-insensitive suffix match against NT kernel image paths (\Device\HarddiskVolume1\...) */
static BOOLEAN WbKmEndsWithUnicodeI(PCUNICODE_STRING fullPath, const WCHAR* suffix) {
    if (!fullPath || !fullPath->Buffer || !suffix) return FALSE;
    SIZE_T fullChars = fullPath->Length / sizeof(WCHAR);
    SIZE_T sufChars  = WbKmWcsLen(suffix, WB_DRV_MAX_PATH_CHARS);
    if (sufChars == 0 || sufChars > fullChars) return FALSE;

    SIZE_T offset = fullChars - sufChars;
    for (SIZE_T i = 0; i < sufChars; ++i) {
        if (WbKmToLowerW(fullPath->Buffer[offset + i]) != WbKmToLowerW(suffix[i])) {
            return FALSE;
        }
    }
    return TRUE;
}

static BOOLEAN WbKmWcsICmp(const WCHAR* a, const WCHAR* b, SIZE_T maxChars) {
    for (SIZE_T i = 0; i < maxChars; ++i) {
        WCHAR ca = WbKmToLowerW(a[i]);
        WCHAR cb = WbKmToLowerW(b[i]);
        if (ca != cb) return FALSE;
        if (ca == L'\0') return TRUE;
    }
    return TRUE;
}

static int WbFindTrackedPidLocked(HANDLE pid) {
    for (int i = 0; i < WB_TRACKED_PID_CAP; ++i) {
        if (g_Drv.tracked_pids[i].active && g_Drv.tracked_pids[i].pid == pid) {
            return i;
        }
    }
    return -1;
}

static void WbTrackPidLocked(HANDLE pid, uint32_t targetOs, uint32_t flags) {
    int existing = WbFindTrackedPidLocked(pid);
    if (existing >= 0) {
        g_Drv.tracked_pids[existing].target_os = targetOs;
        g_Drv.tracked_pids[existing].flags     = flags;
        return;
    }
    for (int i = 0; i < WB_TRACKED_PID_CAP; ++i) {
        if (!g_Drv.tracked_pids[i].active) {
            g_Drv.tracked_pids[i].pid       = pid;
            g_Drv.tracked_pids[i].target_os = targetOs;
            g_Drv.tracked_pids[i].flags     = flags;
            g_Drv.tracked_pids[i].active    = TRUE;
            return;
        }
    }
}

static void WbUntrackPidLocked(HANDLE pid) {
    int idx = WbFindTrackedPidLocked(pid);
    if (idx >= 0) {
        g_Drv.tracked_pids[idx].active = FALSE;
    }
}

/* Documented NT Callback #1: Process creation / termination & child propagation */
static void __stdcall WbProcessNotifyEx(
    PVOID Process,
    HANDLE ProcessId,
    PPS_CREATE_NOTIFY_INFO CreateInfo
) {
    UNREFERENCED_PARAMETER(Process);
    KIRQL oldIrql = 0;
    KeAcquireSpinLock(&g_Drv.lock, &oldIrql);

    if (!CreateInfo) {
        /* Process exited */
        WbUntrackPidLocked(ProcessId);
        KeReleaseSpinLock(&g_Drv.lock, oldIrql);
        return;
    }

    g_Drv.telemetry.processes_observed++;

    BOOLEAN matched = FALSE;
    uint32_t matchedTarget = WB_TARGET_WIN10_22H2;
    uint32_t matchedFlags  = WB_FLAGS_DEFAULT;

    if (CreateInfo->ImageFileName) {
        for (uint32_t i = 0; i < g_Drv.policy_count; ++i) {
            if (WbKmEndsWithUnicodeI(CreateInfo->ImageFileName, g_Drv.policies[i].image_path)) {
                matched       = TRUE;
                matchedTarget = g_Drv.policies[i].target_os;
                matchedFlags  = g_Drv.policies[i].flags;
                g_Drv.telemetry.processes_matched++;
                if (matchedFlags & WB_FLAG_ALLOW_SERVICES) {
                    g_Drv.telemetry.services_matched++;
                }
                break;
            }
        }
    }

    /* Inherit policy if parent is a tracked WinBridge process with propagation enabled */
    if (!matched) {
        int parentIdx = WbFindTrackedPidLocked(CreateInfo->ParentProcessId);
        if (parentIdx >= 0 && (g_Drv.tracked_pids[parentIdx].flags & WB_FLAG_PROPAGATE_CHILDREN)) {
            matched       = TRUE;
            matchedTarget = g_Drv.tracked_pids[parentIdx].target_os;
            matchedFlags  = g_Drv.tracked_pids[parentIdx].flags;
            g_Drv.telemetry.children_propagated++;
        }
    }

    if (matched) {
        WbTrackPidLocked(ProcessId, matchedTarget, matchedFlags);
    }

    KeReleaseSpinLock(&g_Drv.lock, oldIrql);
}

/* Documented NT Callback #2: Module load telemetry for tracked processes */
static void __stdcall WbImageNotify(
    PUNICODE_STRING FullImageName,
    HANDLE ProcessId,
    PIMAGE_INFO ImageInfo
) {
    UNREFERENCED_PARAMETER(FullImageName);
    UNREFERENCED_PARAMETER(ImageInfo);

    KIRQL oldIrql = 0;
    KeAcquireSpinLock(&g_Drv.lock, &oldIrql);
    if (WbFindTrackedPidLocked(ProcessId) >= 0) {
        g_Drv.telemetry.images_observed++;
    }
    KeReleaseSpinLock(&g_Drv.lock, oldIrql);
}

static NTSTATUS __stdcall WbDispatchCreateClose(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
    UNREFERENCED_PARAMETER(DeviceObject);
    Irp->IoStatus.Status      = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS __stdcall WbDispatchDeviceControl(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
    UNREFERENCED_PARAMETER(DeviceObject);
    PIO_STACK_LOCATION stack = IoGetCurrentIrpStackLocation(Irp);
    ULONG code   = stack->Parameters.DeviceIoControl.IoControlCode;
    ULONG inLen  = stack->Parameters.DeviceIoControl.InputBufferLength;
    ULONG outLen = stack->Parameters.DeviceIoControl.OutputBufferLength;
    PVOID sysBuf = Irp->AssociatedIrp.SystemBuffer;

    NTSTATUS status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG_PTR bytesWritten = 0;
    KIRQL oldIrql = 0;

    switch (code) {
    case IOCTL_WB_GET_VERSION:
        if (!sysBuf || outLen < sizeof(WB_DRV_VERSION_INFO)) {
            status = STATUS_BUFFER_TOO_SMALL;
        } else {
            WB_DRV_VERSION_INFO* info = (WB_DRV_VERSION_INFO*)sysBuf;
            info->major                   = WINBRIDGE_VERSION_MAJOR;
            info->minor                   = WINBRIDGE_VERSION_MINOR;
            info->patch                   = WINBRIDGE_VERSION_PATCH;
            info->nt_major                = g_Drv.nt_major;
            info->nt_minor                = g_Drv.nt_minor;
            info->nt_build                = g_Drv.nt_build;
            info->process_callback_active = g_Drv.process_cb_registered ? 1u : 0u;
            info->image_callback_active   = g_Drv.image_cb_registered ? 1u : 0u;
            bytesWritten = sizeof(WB_DRV_VERSION_INFO);
            status = STATUS_SUCCESS;
        }
        break;

    case IOCTL_WB_SET_POLICY:
        if (!sysBuf || inLen < sizeof(WB_DRV_POLICY_ENTRY)) {
            status = STATUS_INVALID_PARAMETER;
        } else {
            const WB_DRV_POLICY_ENTRY* inPol = (const WB_DRV_POLICY_ENTRY*)sysBuf;
            KeAcquireSpinLock(&g_Drv.lock, &oldIrql);
            BOOLEAN updated = FALSE;
            for (uint32_t i = 0; i < g_Drv.policy_count; ++i) {
                if (WbKmWcsICmp(g_Drv.policies[i].image_path, inPol->image_path, WB_DRV_MAX_PATH_CHARS)) {
                    g_Drv.policies[i] = *inPol;
                    g_Drv.policies[i].image_path[WB_DRV_MAX_PATH_CHARS - 1] = L'\0';
                    updated = TRUE;
                    break;
                }
            }
            if (!updated) {
                if (g_Drv.policy_count < WB_DRV_MAX_POLICIES) {
                    g_Drv.policies[g_Drv.policy_count] = *inPol;
                    g_Drv.policies[g_Drv.policy_count].image_path[WB_DRV_MAX_PATH_CHARS - 1] = L'\0';
                    g_Drv.policy_count++;
                    g_Drv.telemetry.active_policy_count = g_Drv.policy_count;
                    status = STATUS_SUCCESS;
                } else {
                    status = STATUS_INSUFFICIENT_RESOURCES;
                }
            } else {
                status = STATUS_SUCCESS;
            }
            KeReleaseSpinLock(&g_Drv.lock, oldIrql);
        }
        break;

    case IOCTL_WB_REMOVE_POLICY:
        if (!sysBuf || inLen < sizeof(WB_DRV_POLICY_ENTRY)) {
            status = STATUS_INVALID_PARAMETER;
        } else {
            const WB_DRV_POLICY_ENTRY* inPol = (const WB_DRV_POLICY_ENTRY*)sysBuf;
            KeAcquireSpinLock(&g_Drv.lock, &oldIrql);
            status = STATUS_OBJECT_NAME_NOT_FOUND;
            for (uint32_t i = 0; i < g_Drv.policy_count; ++i) {
                if (WbKmWcsICmp(g_Drv.policies[i].image_path, inPol->image_path, WB_DRV_MAX_PATH_CHARS)) {
                    for (uint32_t j = i + 1; j < g_Drv.policy_count; ++j) {
                        g_Drv.policies[j - 1] = g_Drv.policies[j];
                    }
                    g_Drv.policy_count--;
                    g_Drv.telemetry.active_policy_count = g_Drv.policy_count;
                    status = STATUS_SUCCESS;
                    break;
                }
            }
            KeReleaseSpinLock(&g_Drv.lock, oldIrql);
        }
        break;

    case IOCTL_WB_QUERY_POLICY:
        if (!sysBuf || inLen < sizeof(WB_DRV_POLICY_ENTRY) || outLen < sizeof(WB_DRV_POLICY_ENTRY)) {
            status = STATUS_BUFFER_TOO_SMALL;
        } else {
            WB_DRV_POLICY_ENTRY* buf = (WB_DRV_POLICY_ENTRY*)sysBuf;
            KeAcquireSpinLock(&g_Drv.lock, &oldIrql);
            status = STATUS_OBJECT_NAME_NOT_FOUND;
            for (uint32_t i = 0; i < g_Drv.policy_count; ++i) {
                if (WbKmWcsICmp(g_Drv.policies[i].image_path, buf->image_path, WB_DRV_MAX_PATH_CHARS)) {
                    WbKmCopy(buf, &g_Drv.policies[i], sizeof(WB_DRV_POLICY_ENTRY));
                    bytesWritten = sizeof(WB_DRV_POLICY_ENTRY);
                    status = STATUS_SUCCESS;
                    break;
                }
            }
            KeReleaseSpinLock(&g_Drv.lock, oldIrql);
        }
        break;

    case IOCTL_WB_GET_TELEMETRY:
        if (!sysBuf || outLen < sizeof(WB_DRV_TELEMETRY)) {
            status = STATUS_BUFFER_TOO_SMALL;
        } else {
            KeAcquireSpinLock(&g_Drv.lock, &oldIrql);
            WbKmCopy(sysBuf, &g_Drv.telemetry, sizeof(WB_DRV_TELEMETRY));
            KeReleaseSpinLock(&g_Drv.lock, oldIrql);
            bytesWritten = sizeof(WB_DRV_TELEMETRY);
            status = STATUS_SUCCESS;
        }
        break;

    default:
        status = STATUS_INVALID_DEVICE_REQUEST;
        break;
    }

    Irp->IoStatus.Status      = status;
    Irp->IoStatus.Information = bytesWritten;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return status;
}

static void __stdcall WbDriverUnload(PDRIVER_OBJECT DriverObject) {
    UNREFERENCED_PARAMETER(DriverObject);

    if (g_Drv.image_cb_registered) {
        PsRemoveLoadImageNotifyRoutine(WbImageNotify);
        g_Drv.image_cb_registered = FALSE;
    }
    if (g_Drv.process_cb_registered) {
        PsSetCreateProcessNotifyRoutineEx(WbProcessNotifyEx, TRUE);
        g_Drv.process_cb_registered = FALSE;
    }

    UNICODE_STRING symLink;
    RtlInitUnicodeString(&symLink, WB_DRV_SYMLINK_NAME_W);
    IoDeleteSymbolicLink(&symLink);

    if (g_Drv.device_object) {
        IoDeleteDevice(g_Drv.device_object);
        g_Drv.device_object = NULL;
    }

    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_INFO_LEVEL, "WinBridgeDrv: Unloaded cleanly\n");
}

NTSTATUS __stdcall DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    UNREFERENCED_PARAMETER(RegistryPath);
    WbKmZero(&g_Drv, sizeof(g_Drv));
    KeInitializeSpinLock(&g_Drv.lock);

    RTL_OSVERSIONINFOW osvi;
    WbKmZero(&osvi, sizeof(osvi));
    osvi.dwOSVersionInfoSize = sizeof(osvi);
    if (NT_SUCCESS(RtlGetVersion(&osvi))) {
        g_Drv.nt_major = osvi.dwMajorVersion;
        g_Drv.nt_minor = osvi.dwMinorVersion;
        g_Drv.nt_build = osvi.dwBuildNumber;
    }

    UNICODE_STRING devName;
    UNICODE_STRING symLink;
    RtlInitUnicodeString(&devName, WB_DRV_DEVICE_NAME_W);
    RtlInitUnicodeString(&symLink, WB_DRV_SYMLINK_NAME_W);

    NTSTATUS status = IoCreateDevice(
        DriverObject, 0, &devName, FILE_DEVICE_WINBRIDGE,
        FILE_DEVICE_SECURE_OPEN, FALSE, &g_Drv.device_object
    );
    if (!NT_SUCCESS(status)) return status;

    g_Drv.device_object->Flags |= DO_BUFFERED_IO;

    status = IoCreateSymbolicLink(&symLink, &devName);
    if (!NT_SUCCESS(status)) {
        IoDeleteDevice(g_Drv.device_object);
        g_Drv.device_object = NULL;
        return status;
    }

    DriverObject->DriverUnload                         = WbDriverUnload;
    DriverObject->MajorFunction[IRP_MJ_CREATE]         = WbDispatchCreateClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE]          = WbDispatchCreateClose;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = WbDispatchDeviceControl;

    if (NT_SUCCESS(PsSetCreateProcessNotifyRoutineEx(WbProcessNotifyEx, FALSE))) {
        g_Drv.process_cb_registered = TRUE;
    }
    if (NT_SUCCESS(PsSetLoadImageNotifyRoutine(WbImageNotify))) {
        g_Drv.image_cb_registered = TRUE;
    }

    g_Drv.device_object->Flags &= ~DO_DEVICE_INITIALIZING;
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_INFO_LEVEL,
        "WinBridgeDrv v%u.%u.%u by Ervin loaded on NT %u.%u.%u\n",
        WINBRIDGE_VERSION_MAJOR, WINBRIDGE_VERSION_MINOR, WINBRIDGE_VERSION_PATCH,
        g_Drv.nt_major, g_Drv.nt_minor, g_Drv.nt_build);

    return STATUS_SUCCESS;
}
