/*
 * WinBridge — User32 / Shcore / UIAutomation / DWM Shim (wb_user.dll)
 * Author: Ervin (2026) | License: MIT
 *
 * Implements:
 *   - Per-Monitor DPI v2 (SetProcessDpiAwarenessContext, GetDpiForWindow, GetDpiForSystem,
 *     AdjustWindowRectExForDpi, GetSystemMetricsForDpi, SystemParametersInfoForDpi, EnableNonClientDpiScaling)
 *   - Shcore SetProcessDpiAwareness / GetDpiForMonitor
 *   - Pointer APIs (EnableMouseInPointer, IsMouseInPointerEnabled, GetPointerType)
 *   - UIAutomationCore (UiaDisconnectProvider, UiaDisconnectAllProviders — fixes Chromium 149+)
 *   - DwmSetWindowAttribute dark-mode & backdrop compatibility handler
 */

#include <windows.h>
#include <unknwn.h>
#include <dwmapi.h>
#include <stdint.h>
#include "winbridge/wb_common.h"

static volatile LONG_PTR g_ProcessDpiCtx = (LONG_PTR)-3; /* DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE */
static volatile BOOL     g_MouseInPointer = FALSE;

static UINT WbQueryHostSystemDpi(void) {
    HDC hdc = GetDC(NULL);
    UINT dpi = 96;
    if (hdc) {
        int x = GetDeviceCaps(hdc, LOGPIXELSX);
        if (x > 0) dpi = (UINT)x;
        ReleaseDC(NULL, hdc);
    }
    return dpi;
}

BOOL WINAPI WbSetProcessDpiAwarenessContext(HANDLE value) {
    g_ProcessDpiCtx = (LONG_PTR)value;
    SetProcessDPIAware();
    return TRUE;
}

HANDLE WINAPI WbGetThreadDpiAwarenessContext(void) {
    return (HANDLE)g_ProcessDpiCtx;
}

HANDLE WINAPI WbGetWindowDpiAwarenessContext(HWND hwnd) {
    (void)hwnd;
    return (HANDLE)g_ProcessDpiCtx;
}

int WINAPI WbGetAwarenessFromDpiAwarenessContext(HANDLE value) {
    LONG_PTR v = (LONG_PTR)value;
    if (v == -1) return 0; /* DPI_AWARENESS_UNAWARE */
    if (v == -2) return 1; /* DPI_AWARENESS_SYSTEM_AWARE */
    if (v == -3 || v == -4) return 2; /* DPI_AWARENESS_PER_MONITOR_AWARE */
    return 1;
}

BOOL WINAPI WbAreDpiAwarenessContextsEqual(HANDLE dpiContextA, HANDLE dpiContextB) {
    return WbGetAwarenessFromDpiAwarenessContext(dpiContextA) ==
           WbGetAwarenessFromDpiAwarenessContext(dpiContextB);
}

UINT WINAPI WbGetDpiForSystem(void) {
    return WbQueryHostSystemDpi();
}

UINT WINAPI WbGetDpiForWindow(HWND hwnd) {
    (void)hwnd;
    return WbQueryHostSystemDpi();
}

BOOL WINAPI WbAdjustWindowRectExForDpi(LPRECT lpRect, DWORD dwStyle, BOOL bMenu, DWORD dwExStyle, UINT dpi) {
    (void)dpi;
    return AdjustWindowRectEx(lpRect, dwStyle, bMenu, dwExStyle);
}

int WINAPI WbGetSystemMetricsForDpi(int nIndex, UINT dpi) {
    int base = GetSystemMetrics(nIndex);
    UINT sysDpi = WbQueryHostSystemDpi();
    if (sysDpi == 0 || dpi == 0 || dpi == sysDpi) return base;
    return MulDiv(base, (int)dpi, (int)sysDpi);
}

BOOL WINAPI WbSystemParametersInfoForDpi(UINT uiAction, UINT uiParam, PVOID pvParam, UINT fWinIni, UINT dpi) {
    (void)dpi;
    return SystemParametersInfoW(uiAction, uiParam, pvParam, fWinIni);
}

BOOL WINAPI WbEnableNonClientDpiScaling(HWND hwnd) {
    (void)hwnd;
    return TRUE;
}

HRESULT WINAPI WbSetProcessDpiAwareness(int value) {
    if (value != 0) SetProcessDPIAware();
    g_ProcessDpiCtx = (value >= 2) ? (LONG_PTR)-3 : ((value == 1) ? (LONG_PTR)-2 : (LONG_PTR)-1);
    return S_OK;
}

HRESULT WINAPI WbGetDpiForMonitor(HMONITOR hmonitor, int dpiType, UINT* dpiX, UINT* dpiY) {
    (void)hmonitor; (void)dpiType;
    UINT dpi = WbQueryHostSystemDpi();
    if (dpiX) *dpiX = dpi;
    if (dpiY) *dpiY = dpi;
    return S_OK;
}

/* v0.4 Chromium / Electron / Qt6 DPI & Feedback Extensions */
HANDLE WINAPI WbSetThreadDpiAwarenessContext(HANDLE dpiContext) {
    HANDLE prev = (HANDLE)g_ProcessDpiCtx;
    g_ProcessDpiCtx = (LONG_PTR)dpiContext;
    return prev;
}

UINT WINAPI WbGetDpiFromDpiAwarenessContext(HANDLE value) {
    return (WbGetAwarenessFromDpiAwarenessContext(value) == 0) ? 96u : WbQueryHostSystemDpi();
}

HRESULT WINAPI WbGetScaleFactorForMonitor(HMONITOR hMon, int* pScale) {
    (void)hMon;
    if (!pScale) return E_INVALIDARG;
    *pScale = (int)MulDiv((int)WbQueryHostSystemDpi(), 100, 96);
    return S_OK;
}

BOOL WINAPI WbSetWindowFeedbackSetting(HWND hwnd, int feedback, DWORD dwFlags, UINT32 size, const void* configuration) {
    (void)hwnd; (void)feedback; (void)dwFlags; (void)size; (void)configuration;
    return TRUE;
}

/* Pointer APIs */
BOOL WINAPI WbEnableMouseInPointer(BOOL fEnable) {
    g_MouseInPointer = fEnable ? TRUE : FALSE;
    return TRUE;
}

BOOL WINAPI WbIsMouseInPointerEnabled(void) {
    return g_MouseInPointer;
}

BOOL WINAPI WbGetPointerType(UINT32 pointerId, DWORD* pointerType) {
    (void)pointerId;
    if (!pointerType) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
    *pointerType = 4; /* PT_MOUSE */
    return TRUE;
}

/* UIAutomationCore (fixes Chromium 149+ teardown crashes) */
HRESULT WINAPI WbUiaDisconnectProvider(IUnknown* pProvider) {
    (void)pProvider;
    return S_OK;
}

HRESULT WINAPI WbUiaDisconnectAllProviders(void) {
    return S_OK;
}

/* DWM dark mode / Win11 corner & backdrop graceful shim */
HRESULT WINAPI WbDwmSetWindowAttribute(HWND hwnd, DWORD dwAttribute, LPCVOID pvAttribute, DWORD cbAttribute) {
    HRESULT hr = DwmSetWindowAttribute(hwnd, dwAttribute, pvAttribute, cbAttribute);
    if (FAILED(hr) && (dwAttribute == 19 || dwAttribute == 20 || dwAttribute == 33 || dwAttribute == 35 || dwAttribute == 38)) {
        /* Swallow unsupported Win10/11 dark-mode / Mica / rounded-corner attributes cleanly on Win7/8.1 */
        return S_OK;
    }
    return hr;
}

/* Win10+ window arrangement query (required by Chromium 159 delay-load) */
BOOL WINAPI WbIsWindowArranged(HWND hwnd) {
    (void)hwnd;
    return FALSE;
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID reserved) {
    (void)hInst; (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hInst);
    }
    return TRUE;
}
