#pragma once
/*
 * WinBridge — Per-Application Configuration & Registry Schema
 * Author: Ervin (2026) | License: MIT
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WB_REG_ROOT_KEY_W         L"SOFTWARE\\WinBridge"
#define WB_REG_PROFILES_KEY_W     L"SOFTWARE\\WinBridge\\Profiles"
#define WB_REG_IFEO_KEY_W         L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Image File Execution Options"
#define WB_ENV_TARGET_OS_W        L"WINBRIDGE_TARGET_OS"
#define WB_ENV_SIMULATE_HOST_W    L"WB_SIMULATE_HOST_OS"
#define WB_ENV_STRICT_LEGACY_W    L"WB_STRICT_LEGACY_OS"
#define WB_ENV_BIN_DIR_W          L"WINBRIDGE_BIN_DIR"
#define WB_ENV_FLAGS_W            L"WINBRIDGE_FLAGS"
#define WB_ENV_TRACE_W            L"WINBRIDGE_TRACE"

#define WB_MAX_PROFILE_PATH 520

typedef struct WB_APP_PROFILE {
    wchar_t  exe_path[WB_MAX_PROFILE_PATH];
    wchar_t  exe_name[128];
    uint32_t target_os;  /* WB_TARGET_OS */
    uint32_t flags;      /* WB_FLAG_* */
    uint32_t use_ifeo;   /* 1 if registered in HKLM IFEO */
} WB_APP_PROFILE;

#ifdef __cplusplus
}
#endif
