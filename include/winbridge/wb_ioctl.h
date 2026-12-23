#pragma once
/*
 * WinBridge — Shared User-Mode / Kernel-Mode IOCTL Contract
 * Author: Ervin (2026) | License: MIT
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WB_DRV_DEVICE_NAME_W      L"\\Device\\WinBridgeDrv"
#define WB_DRV_SYMLINK_NAME_W     L"\\DosDevices\\WinBridgeDrv"
#define WB_DRV_USER_PATH_W        L"\\\\.\\WinBridgeDrv"
#define WB_DRV_SERVICE_NAME_W     L"WinBridgeDrv"

#define FILE_DEVICE_WINBRIDGE     0x00008777u

#ifndef CTL_CODE
#define CTL_CODE(DeviceType, Function, Method, Access) ( \
    ((DeviceType) << 16) | ((Access) << 14) | ((Function) << 2) | (Method) \
)
#endif

#ifndef METHOD_BUFFERED
#define METHOD_BUFFERED 0
#endif

#ifndef FILE_ANY_ACCESS
#define FILE_ANY_ACCESS 0
#endif

#ifndef FILE_READ_ACCESS
#define FILE_READ_ACCESS 0x0001
#endif

#ifndef FILE_WRITE_ACCESS
#define FILE_WRITE_ACCESS 0x0002
#endif

#define IOCTL_WB_GET_VERSION \
    CTL_CODE(FILE_DEVICE_WINBRIDGE, 0x800, METHOD_BUFFERED, FILE_ANY_ACCESS)

#define IOCTL_WB_SET_POLICY \
    CTL_CODE(FILE_DEVICE_WINBRIDGE, 0x801, METHOD_BUFFERED, FILE_WRITE_ACCESS)

#define IOCTL_WB_REMOVE_POLICY \
    CTL_CODE(FILE_DEVICE_WINBRIDGE, 0x802, METHOD_BUFFERED, FILE_WRITE_ACCESS)

#define IOCTL_WB_QUERY_POLICY \
    CTL_CODE(FILE_DEVICE_WINBRIDGE, 0x803, METHOD_BUFFERED, FILE_READ_ACCESS)

#define IOCTL_WB_GET_TELEMETRY \
    CTL_CODE(FILE_DEVICE_WINBRIDGE, 0x804, METHOD_BUFFERED, FILE_READ_ACCESS)

#define WB_DRV_MAX_PATH_CHARS 260
#define WB_DRV_MAX_POLICIES   128

typedef struct WB_DRV_VERSION_INFO {
    uint32_t major;
    uint32_t minor;
    uint32_t patch;
    uint32_t nt_major;
    uint32_t nt_minor;
    uint32_t nt_build;
    uint32_t process_callback_active;
    uint32_t image_callback_active;
} WB_DRV_VERSION_INFO;

typedef struct WB_DRV_POLICY_ENTRY {
    uint32_t target_os;
    uint32_t flags;
    wchar_t  image_path[WB_DRV_MAX_PATH_CHARS];
} WB_DRV_POLICY_ENTRY;

typedef struct WB_DRV_TELEMETRY {
    uint64_t processes_observed;
    uint64_t processes_matched;
    uint64_t services_matched;
    uint64_t children_propagated;
    uint64_t images_observed;
    uint32_t active_policy_count;
    uint32_t reserved;
} WB_DRV_TELEMETRY;

#ifdef __cplusplus
}
#endif
