#pragma once
/*
 * WinBridge — Virtual Windows 10/11 API Set Schema v6 Table Definitions
 * Author: Ervin (2026) | License: MIT
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct WB_APISET_ENTRY {
    const wchar_t* prefix;          /* Lowercase prefix without -lX-Y-Z suffix */
    const wchar_t* win7_target;     /* Redirect target when running on NT 6.1 */
    const wchar_t* win81_target;    /* Redirect target when running on NT 6.3 (often native!) */
    const wchar_t* category;        /* Subsystem label for PE scanner / telemetry */
} WB_APISET_ENTRY;

/* Complete static Windows 10/11 API Set v6 delta map */
static const WB_APISET_ENTRY g_WbApiSetTable[] = {
    /* Core NT / API Query */
    { L"api-ms-win-core-apiquery",              L"wb_ntdll.dll",      L"wb_ntdll.dll",      L"NT Core" },
    { L"api-ms-win-core-rtlsupport",            L"wb_ntdll.dll",      L"wb_ntdll.dll",      L"NT Core" },
    { L"api-ms-win-core-sysinfo",               L"wb_kernel.dll",     L"wb_kernel.dll",     L"Kernel" },
    { L"api-ms-win-core-memory",                L"wb_kernel.dll",     L"wb_kernel.dll",     L"Kernel Memory" },
    { L"api-ms-win-core-processthreads",        L"wb_kernel.dll",     L"wb_kernel.dll",     L"Kernel Threads" },
    { L"api-ms-win-core-synch",                 L"wb_kernel.dll",     L"kernelbase.dll",    L"Kernel Synch (Win7 Delta)" },
    { L"api-ms-win-core-realtime",              L"wb_kernel.dll",     L"kernelbase.dll",    L"Kernel Time (Win7 Delta)" },
    { L"api-ms-win-core-console",               L"wb_kernel.dll",     L"wb_kernel.dll",     L"ConPTY / Console" },
    { L"api-ms-win-core-libraryloader",         L"wb_kernel.dll",     L"kernelbase.dll",    L"Loader (Win7 Delta)" },
    { L"api-ms-win-core-path",                  L"wb_kernel.dll",     L"kernelbase.dll",    L"PathCch (Win7 Delta)" },
    { L"api-ms-win-core-file",                  L"wb_kernel.dll",     L"kernelbase.dll",    L"File I/O" },
    { L"api-ms-win-core-handle",                L"wb_kernel.dll",     L"wb_kernel.dll",     L"Handles" },
    { L"api-ms-win-core-enclave",               L"wb_kernel.dll",     L"wb_kernel.dll",     L"Enclave Stubs" },
    { L"api-ms-win-core-systemtopology",        L"wb_kernel.dll",     L"wb_kernel.dll",     L"CPU Sets" },
    { L"api-ms-win-core-processtopology",       L"wb_kernel.dll",     L"wb_kernel.dll",     L"Process Topology" },
    { L"api-ms-win-core-psapi",                 L"wb_kernel.dll",     L"kernelbase.dll",    L"PSAPI" },
    { L"api-ms-win-core-localization",          L"wb_kernel.dll",     L"kernelbase.dll",    L"Localization" },
    { L"api-ms-win-core-string",                L"wb_kernel.dll",     L"kernelbase.dll",    L"Strings" },
    { L"api-ms-win-core-heap",                  L"kernel32.dll",      L"kernelbase.dll",    L"Heap" },
    { L"api-ms-win-core-errorhandling",         L"kernel32.dll",      L"kernelbase.dll",    L"Error Handling" },
    { L"api-ms-win-core-debug",                 L"kernel32.dll",      L"kernelbase.dll",    L"Debug" },
    { L"api-ms-win-core-profile",               L"kernel32.dll",      L"kernelbase.dll",    L"QPC Profile" },
    { L"api-ms-win-core-util",                  L"kernel32.dll",      L"kernelbase.dll",    L"Core Util" },
    { L"api-ms-win-core-interlocked",           L"kernel32.dll",      L"kernelbase.dll",    L"Interlocked" },
    { L"api-ms-win-core-threadpool",            L"kernel32.dll",      L"kernelbase.dll",    L"ThreadPool" },
    { L"api-ms-win-core-timezone",              L"kernel32.dll",      L"kernelbase.dll",    L"Timezone" },
    { L"api-ms-win-core-datetime",              L"kernel32.dll",      L"kernelbase.dll",    L"DateTime" },
    { L"api-ms-win-core-namedpipe",             L"kernel32.dll",      L"kernelbase.dll",    L"NamedPipe" },
    { L"api-ms-win-core-io",                    L"kernel32.dll",      L"kernelbase.dll",    L"Async I/O" },
    { L"api-ms-win-core-registry",              L"advapi32.dll",      L"kernelbase.dll",    L"Registry" },
    { L"api-ms-win-security-base",              L"advapi32.dll",      L"kernelbase.dll",    L"Security Base" },
    { L"api-ms-win-security-sddl",              L"advapi32.dll",      L"sechost.dll",       L"SDDL" },

    /* AppModel / Packaging */
    { L"api-ms-win-appmodel-runtime",           L"wb_kernel.dll",     L"wb_kernel.dll",     L"AppModel" },
    { L"api-ms-win-appmodel-identity",          L"wb_kernel.dll",     L"wb_kernel.dll",     L"AppModel" },
    { L"api-ms-win-appmodel-state",             L"wb_kernel.dll",     L"wb_kernel.dll",     L"AppModel" },

    /* COM & WinRT Desktop Bridge */
    { L"api-ms-win-core-winrt-string",          L"wb_com_winrt.dll",  L"wb_com_winrt.dll",  L"WinRT HSTRING" },
    { L"api-ms-win-core-winrt-error",           L"wb_com_winrt.dll",  L"wb_com_winrt.dll",  L"WinRT Error" },
    { L"api-ms-win-core-winrt-l1",              L"wb_com_winrt.dll",  L"wb_com_winrt.dll",  L"WinRT Activation" },
    { L"api-ms-win-core-winrt",                 L"wb_com_winrt.dll",  L"wb_com_winrt.dll",  L"WinRT Core" },
    { L"api-ms-win-core-com",                   L"wb_com_winrt.dll",  L"combase.dll",       L"COM (Win7 Delta)" },
    { L"api-ms-win-ro-typeresolution",          L"wb_com_winrt.dll",  L"wb_com_winrt.dll",  L"WinRT Metadata" },

    /* User32 / DPI / UIA / Shell */
    { L"api-ms-win-shcore-scaling",             L"wb_user.dll",       L"wb_user.dll",       L"Per-Monitor DPI" },
    { L"api-ms-win-ntuser-sysparams",           L"wb_user.dll",       L"wb_user.dll",       L"DPI SysParams" },
    { L"ext-ms-win-ntuser-dpi",                 L"wb_user.dll",       L"wb_user.dll",       L"DPI v2" },
    { L"ext-ms-win-ntuser-uicontext-ext",       L"wb_user.dll",       L"wb_user.dll",       L"UI Context" },
    { L"ext-ms-win-ntuser-window",              L"wb_user.dll",       L"wb_user.dll",       L"Windowing" },
    { L"ext-ms-win-dwmapi-ext",                 L"wb_user.dll",       L"wb_user.dll",       L"DWM Dark Mode" },

    /* Cryptography & Networking */
    { L"api-ms-win-security-cryptoapi",         L"wb_crypto_net.dll", L"wb_crypto_net.dll", L"Crypto" },
    { L"ext-ms-win-networking-winhttp",         L"wb_crypto_net.dll", L"wb_crypto_net.dll", L"WinHTTP" },

    /* Power / System / DirectX */
    { L"api-ms-win-power-base",                 L"powrprof.dll",      L"powrprof.dll",      L"Power" },
    { L"api-ms-win-power-setting",              L"powrprof.dll",      L"powrprof.dll",      L"Power" },
    { L"ext-ms-win-dxcore",                     L"wb_dx.dll",         L"wb_dx.dll",         L"DXCore" },
    { L"ext-ms-win-dcomp",                      L"wb_dx.dll",         L"wb_dx.dll",         L"DirectComposition" },

    /* UCRT passes through to ucrtbase.dll on both Win7 (with KB2999226) and Win8.1 */
    { L"api-ms-win-crt-",                       L"ucrtbase.dll",      L"ucrtbase.dll",      L"Universal CRT" }
};

#define WB_APISET_TABLE_COUNT (sizeof(g_WbApiSetTable) / sizeof(g_WbApiSetTable[0]))

#ifdef __cplusplus
}
#endif
