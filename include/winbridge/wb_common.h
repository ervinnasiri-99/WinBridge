#pragma once
/*
 * WinBridge — Common Types, OS-Delta Definitions & Diagnostic Structures
 * Author: Ervin (2026) | License: MIT
 */

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WINBRIDGE_NAME_A        "WinBridge"
#define WINBRIDGE_NAME_W        L"WinBridge"
#define WINBRIDGE_AUTHOR_A      "Ervin"
#define WINBRIDGE_AUTHOR_W      L"Ervin"
#define WINBRIDGE_VERSION_STR_A "1.3.0"
#define WINBRIDGE_VERSION_STR_W L"1.3.0"
#define WINBRIDGE_BUILD_YEAR    2026

/* Host Operating System classification */
typedef enum WB_HOST_OS {
    WB_HOST_UNKNOWN    = 0,
    WB_HOST_WIN7_SP1   = 61,  /* NT 6.1.7601 */
    WB_HOST_WIN81      = 63,  /* NT 6.3.9600 */
    WB_HOST_WIN10_PLUS = 100  /* NT 10.0+ (dev/simulation host) */
} WB_HOST_OS;

/* Target spoofed OS profiles */
typedef enum WB_TARGET_OS {
    WB_TARGET_NATIVE      = 0,
    WB_TARGET_WIN10_22H2  = 1, /* 10.0.19045 */
    WB_TARGET_WIN11_24H2  = 2  /* 10.0.26100 */
} WB_TARGET_OS;

/* OS-Delta activation bitmask */
#define WB_DELTA_NONE        0x00000000u
#define WB_DELTA_NT61_TO_63  0x00000001u /* Active on Windows 7 SP1 only */
#define WB_DELTA_NT63_TO_100 0x00000002u /* Active on Windows 7 SP1 & Windows 8.1 */
#define WB_DELTA_SIMULATED   0x80000000u /* Set when host OS is simulated via WB_SIMULATE_HOST_OS */

/* Per-app feature flags */
#define WB_FLAG_ENABLED            0x00000001u
#define WB_FLAG_CALLER_AWARE_SPOOF 0x00000002u
#define WB_FLAG_DPI_PMV2           0x00000004u
#define WB_FLAG_TLS13_BRIDGE       0x00000008u
#define WB_FLAG_DX12_FALLBACK      0x00000010u
#define WB_FLAG_WINRT_BRIDGE       0x00000020u
#define WB_FLAG_PROPAGATE_CHILDREN 0x00000040u
#define WB_FLAG_TRACE_LOGGING      0x00000080u
#define WB_FLAG_ALLOW_SERVICES     0x00000100u
#define WB_FLAG_SUBSYSTEM_BYPASS   0x00000200u

#define WB_FLAGS_DEFAULT ( \
    WB_FLAG_ENABLED | \
    WB_FLAG_CALLER_AWARE_SPOOF | \
    WB_FLAG_DPI_PMV2 | \
    WB_FLAG_TLS13_BRIDGE | \
    WB_FLAG_DX12_FALLBACK | \
    WB_FLAG_WINRT_BRIDGE | \
    WB_FLAG_PROPAGATE_CHILDREN | \
    WB_FLAG_SUBSYSTEM_BYPASS \
)

typedef struct WB_OS_VERSION_INFO {
    uint32_t major;
    uint32_t minor;
    uint32_t build;
    uint32_t platform_id;
    uint16_t sp_major;
    uint16_t sp_minor;
} WB_OS_VERSION_INFO;

/* Structured diagnostic ring buffer entry */
typedef enum WB_LOG_LEVEL {
    WB_LOG_INFO  = 0,
    WB_LOG_WARN  = 1,
    WB_LOG_ERROR = 2,
    WB_LOG_TRACE = 3
} WB_LOG_LEVEL;

#define WB_LOG_RING_CAPACITY 256
#define WB_LOG_MSG_MAX       224

typedef struct WB_LOG_ENTRY {
    uint64_t seq;
    uint32_t pid;
    uint32_t tid;
    uint32_t level;
    char     category[24];
    char     message[WB_LOG_MSG_MAX];
} WB_LOG_ENTRY;

/* WinBridge loader public C API (exported by wb_loader.dll) */
#if defined(WB_LOADER_EXPORTS)
#define WB_LOADER_API __declspec(dllexport)
#else
#define WB_LOADER_API __declspec(dllimport)
#endif

WB_LOADER_API int      __stdcall WbInitialize(void);
WB_LOADER_API uint32_t __stdcall WbGetHostOs(void);
WB_LOADER_API uint32_t __stdcall WbGetActiveDeltaMask(void);
WB_LOADER_API void     __stdcall WbSetSimulatedHostOs(uint32_t hostOs);
WB_LOADER_API uint32_t __stdcall WbGetTargetSpoofOs(void);
WB_LOADER_API void     __stdcall WbSetTargetSpoofOs(uint32_t targetOs);
WB_LOADER_API uint32_t __stdcall WbGetActiveFlags(void);
WB_LOADER_API void     __stdcall WbSetActiveFlags(uint32_t flags);

/* Caller-aware version spoofing API */
WB_LOADER_API int      __stdcall WbIsSystemModulePathW(const wchar_t* fullPath);
WB_LOADER_API int      __stdcall WbIsSystemCaller(const void* callerAddress);
WB_LOADER_API void     __stdcall WbGetEffectiveVersion(const void* callerAddress, WB_OS_VERSION_INFO* outInfo);
WB_LOADER_API void     __stdcall WbGetEffectiveVersionForModuleW(const wchar_t* callerModulePath, WB_OS_VERSION_INFO* outInfo);
WB_LOADER_API int32_t  __stdcall WbSpoofRtlGetVersion(void* rtlOsVersionInfo, const void* callerAddress);

/* Virtual API Set v6 Resolver */
WB_LOADER_API int      __stdcall WbResolveApiSetW(const wchar_t* apiSetName, wchar_t* outTargetDll, uint32_t outChars);
WB_LOADER_API int      __stdcall WbQueryApiSetPresenceW(const wchar_t* apiSetName);

/* Diagnostic ring buffer */
WB_LOADER_API void     __stdcall WbLogEvent(uint32_t level, const char* category, const char* message);
WB_LOADER_API uint32_t __stdcall WbReadLogRing(WB_LOG_ENTRY* outEntries, uint32_t maxEntries);
WB_LOADER_API void     __stdcall WbClearLogRing(void);

/* Kernel driver presence check */
WB_LOADER_API int      __stdcall WbIsKernelDriverAvailable(void);

/* v0.2 Live Runtime Hook & VM-less Strict Legacy Mode (--strict-os=win7|win81) */
typedef struct WB_STRICT_STATS {
    uint32_t strict_os_mode;      /* 0=off, 61=Strict Win7, 63=Strict Win8.1 */
    uint32_t iat_modules_hooked;
    uint32_t iat_thunks_patched;
    uint32_t dll_redirects;
    uint32_t proc_redirects;
    uint32_t proc_strict_missing;
    uint32_t child_propagations;
} WB_STRICT_STATS;

WB_LOADER_API void     __stdcall WbSetStrictLegacyMode(uint32_t strictHostOs);
WB_LOADER_API uint32_t __stdcall WbGetStrictLegacyMode(void);
WB_LOADER_API void*    __stdcall WbResolveShimProcA(const char* procName, uint32_t* outWasRedirected);
WB_LOADER_API uint32_t __stdcall WbHookCurrentProcess(void);
WB_LOADER_API void     __stdcall WbGetStrictStats(WB_STRICT_STATS* outStats);

#ifdef __cplusplus
}
#endif
