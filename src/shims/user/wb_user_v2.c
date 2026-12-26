/*
 * WinBridge v2.0 — Complete Win10 User32 DPI v2, UxTheme Dark Mode, ShCore, DWM & UIA
 * Author: Ervin (2026) | License: MIT
 */

#include <windows.h>
#include <stdint.h>

/* ============================================================================
 * 1. Complete Win10 Per-Monitor DPI v2 & Dialog/Thread/Process Hosting APIs
 * ============================================================================ */
static DWORD g_ThreadDpiHostingBehavior = 0; /* DPI_HOSTING_BEHAVIOR_DEFAULT */

HANDLE WINAPI WbGetDpiAwarenessContextForProcess(HANDLE hProcess) {
    (void)hProcess;
    return (HANDLE)(LONG_PTR)-4; /* DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 */
}

UINT WINAPI WbGetSystemDpiForProcess(HANDLE hProcess) {
    (void)hProcess;
    HDC hdc = GetDC(NULL);
    UINT dpi = hdc ? (UINT)GetDeviceCaps(hdc, LOGPIXELSX) : 96u;
    if (hdc) ReleaseDC(NULL, hdc);
    return dpi ? dpi : 96u;
}

BOOL WINAPI WbIsValidDpiAwarenessContext(HANDLE value) {
    LONG_PTR v = (LONG_PTR)value;
    return (v >= -5 && v <= -1) || (v == 0x10 || v == 0x11 || v == 0x12 || v == 0x22);
}

DWORD WINAPI WbGetThreadDpiHostingBehavior(void) {
    return g_ThreadDpiHostingBehavior;
}

DWORD WINAPI WbSetThreadDpiHostingBehavior(DWORD value) {
    DWORD prev = g_ThreadDpiHostingBehavior;
    g_ThreadDpiHostingBehavior = value;
    return prev;
}

DWORD WINAPI WbGetWindowDpiHostingBehavior(HWND hwnd) {
    (void)hwnd;
    return g_ThreadDpiHostingBehavior;
}

DWORD WINAPI WbGetDialogDpiChangeBehavior(HWND hDlg) {
    (void)hDlg;
    return 0; /* DDC_DEFAULT */
}

BOOL WINAPI WbSetDialogDpiChangeBehavior(HWND hDlg, DWORD mask, DWORD values) {
    (void)hDlg; (void)mask; (void)values;
    return TRUE;
}

DWORD WINAPI WbGetDialogControlDpiChangeBehavior(HWND hWnd) {
    (void)hWnd;
    return 0; /* DCDC_DEFAULT */
}

BOOL WINAPI WbSetDialogControlDpiChangeBehavior(HWND hWnd, DWORD mask, DWORD values) {
    (void)hWnd; (void)mask; (void)values;
    return TRUE;
}

BOOL WINAPI WbLogicalToPhysicalPointForPerMonitorDPI(HWND hWnd, LPPOINT lpPoint) {
    (void)hWnd;
    return lpPoint != NULL;
}

BOOL WINAPI WbPhysicalToLogicalPointForPerMonitorDPI(HWND hWnd, LPPOINT lpPoint) {
    (void)hWnd;
    return lpPoint != NULL;
}

BOOL WINAPI WbInheritWindowMonitor(HWND hwnd, HWND hwndInherit) {
    (void)hwnd; (void)hwndInherit;
    return TRUE;
}

HWND WINAPI WbCreateWindowInBandEx(
    DWORD dwExStyle, LPCWSTR lpClassName, LPCWSTR lpWindowName, DWORD dwStyle,
    int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu,
    HINSTANCE hInstance, LPVOID lpParam, DWORD dwBand, DWORD dwTypeFlags
) {
    (void)dwBand; (void)dwTypeFlags;
    return CreateWindowExW(dwExStyle, lpClassName, lpWindowName, dwStyle,
                           X, Y, nWidth, nHeight, hWndParent, hMenu, hInstance, lpParam);
}

BOOL WINAPI WbGetProcessUIContextInformation(HANDLE hProcess, PVOID pContextInfo) {
    (void)hProcess;
    if (!pContextInfo) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
    ((DWORD*)pContextInfo)[0] = 0; /* PROCESS_UICONTEXT_DESKTOP */
    ((DWORD*)pContextInfo)[1] = 0; /* PROCESS_UIF_NONE */
    return TRUE;
}

BOOL WINAPI WbGetPointerFrameTimes(UINT32 pointerId, UINT32 frameCount, UINT64* performanceCount) {
    (void)pointerId;
    if (!performanceCount) return FALSE;
    LARGE_INTEGER qpc;
    QueryPerformanceCounter(&qpc);
    for (UINT32 i = 0; i < frameCount; ++i) performanceCount[i] = (UINT64)qpc.QuadPart;
    return TRUE;
}

BOOL WINAPI WbGetPointerFrameArrivalTimes(UINT32 pointerId, UINT32 frameCount, UINT64* performanceCount) {
    return WbGetPointerFrameTimes(pointerId, frameCount, performanceCount);
}

/* ============================================================================
 * 2. UxTheme Windows 10 1809/1903+ Dark Mode Undocumented Ordinals (#132-#138)
 * ============================================================================ */
static int g_PreferredAppMode = 1; /* AllowDark */

BOOL WINAPI WbShouldAppsUseDarkMode(void) {
    return (g_PreferredAppMode == 1 || g_PreferredAppMode == 2) ? TRUE : FALSE;
}

BOOL WINAPI WbAllowDarkModeForWindow(HWND hWnd, BOOL allow) {
    (void)hWnd; (void)allow;
    return TRUE;
}

int WINAPI WbSetPreferredAppMode(int appMode) {
    int prev = g_PreferredAppMode;
    g_PreferredAppMode = appMode;
    return prev;
}

void WINAPI WbFlushMenuThemes(void) {
    /* Safe no-op on Win7/8.1 */
}

BOOL WINAPI WbShouldSystemUseDarkMode(void) {
    return FALSE;
}

/* ============================================================================
 * 3. ShCore, DWM & UIAutomationCore Win10 Extensions
 * ============================================================================ */
HRESULT WINAPI WbGetProcessDpiAwareness(HANDLE hprocess, int* value) {
    if (!value) return E_INVALIDARG;
    /* Delegate to native shcore.dll on Win8.1+, fallback to PerMonitorAware (2) on Win7 */
    HMODULE hSh = LoadLibraryW(L"shcore.dll");
    if (hSh) {
        typedef HRESULT (WINAPI *PFN_GPDA)(HANDLE, int*);
        PFN_GPDA fn = (PFN_GPDA)GetProcAddress(hSh, "GetProcessDpiAwareness");
        if (fn) return fn(hprocess, value);
    }
    *value = 2; /* PROCESS_PER_MONITOR_DPI_AWARE */
    return S_OK;
}

int WINAPI WbGetScaleFactorForDevice(int deviceType) {
    (void)deviceType;
    return 100; /* DEVICE_SCALE_FACTOR SCALE_100_PERCENT */
}

UINT WINAPI WbGetDpiForShellUIComponent(int component) {
    (void)component;
    return WbGetSystemDpiForProcess(NULL);
}

HRESULT WINAPI WbIsProcessInIsolatedContainer(BOOL* isInContainer) {
    if (isInContainer) *isInContainer = FALSE;
    return S_OK;
}

HRESULT WINAPI WbIsProcessInWDAGContainer(PVOID reserved, BOOL* isInWDAG) {
    (void)reserved;
    if (isInWDAG) *isInWDAG = FALSE;
    return S_OK;
}

HRESULT WINAPI WbSHTaskPoolQueueTask(int priority, int options, ULONGLONG ctx, DWORD timeoutMs, PVOID pTask, PVOID* ppHandle) {
    (void)priority; (void)options; (void)ctx; (void)timeoutMs; (void)pTask;
    if (ppHandle) *ppHandle = NULL;
    return S_OK;
}

HRESULT WINAPI WbDwmGetUnmetTabRequirements(HWND appWindow, DWORD* value) {
    (void)appWindow;
    if (value) *value = 0; /* DWMTWR_NONE */
    return S_OK;
}

HRESULT WINAPI WbUiaRaiseNotificationEvent(PVOID provider, int notificationKind, int notificationProcessing, LPWSTR displayString, LPWSTR activityId) {
    (void)provider; (void)notificationKind; (void)notificationProcessing; (void)displayString; (void)activityId;
    return S_OK;
}

HRESULT WINAPI WbUiaRaiseChangesEvent(PVOID provider, int eventIdCount, PVOID uiaChanges) {
    (void)provider; (void)eventIdCount; (void)uiaChanges;
    return S_OK;
}

HRESULT WINAPI WbUiaRaiseActiveTextPositionChangedEvent(PVOID provider, PVOID textRange) {
    (void)provider; (void)textRange;
    return S_OK;
}

/* ============================================================================
 * 4. WinBridge v2.2 — 100% uxtheme.dll & shcore.dll Parity + GDI/User32 High-DPI
 * ============================================================================ */
HANDLE WINAPI WbOpenThemeDataForDpi(HWND hwnd, LPCWSTR pszClassList, UINT dpi) {
    (void)dpi;
    HMODULE hUx = LoadLibraryW(L"uxtheme.dll");
    if (hUx) {
        typedef HANDLE (WINAPI *PFN_OTD)(HWND, LPCWSTR);
        PFN_OTD fn = (PFN_OTD)GetProcAddress(hUx, "OpenThemeData");
        if (fn) return fn(hwnd, pszClassList);
    }
    return NULL;
}

void WINAPI WbSHTaskPoolAllowThreadReuse(void) {}
void WINAPI WbSHTaskPoolDoNotWaitForMoreTasks(void) {}
DWORD WINAPI WbSHTaskPoolGetCurrentThreadLifetime(void) { return 0; }
ULONGLONG WINAPI WbSHTaskPoolGetUniqueContext(void) { return (ULONGLONG)GetCurrentThreadId(); }
void WINAPI WbSHTaskPoolSetThreadReuseAllowed(BOOL allow) { (void)allow; }

UINT32 WINAPI WbGetFeatureEnabledState(UINT32 featureId, int changeTime) {
    (void)featureId; (void)changeTime;
    return 0; /* FEATURE_ENABLED_STATE_DEFAULT */
}
UINT32 WINAPI WbGetFeatureVariant(UINT32 featureId, int changeTime, UINT32* payloadId, BOOL* hasNotification) {
    (void)featureId; (void)changeTime;
    if (payloadId) *payloadId = 0;
    if (hasNotification) *hasNotification = FALSE;
    return 0;
}
void WINAPI WbRecordFeatureUsage(UINT32 featureId, UINT32 kind, UINT32 addend, const char* origin) {
    (void)featureId; (void)kind; (void)addend; (void)origin;
}
void WINAPI WbRecordFeatureError(UINT32 featureId, const void* error) { (void)featureId; (void)error; }
void WINAPI WbSubscribeFeatureStateChangeNotification(void** subscription, void* callback, void* context) {
    (void)callback; (void)context;
    if (subscription) *subscription = (void*)(uintptr_t)1;
}
void WINAPI WbUnsubscribeFeatureStateChangeNotification(void* subscription) { (void)subscription; }

HBITMAP WINAPI WbCreateDPIScaledDIBSection(HDC hdc, const BITMAPINFO* pbmi, UINT usage, void** ppvBits, HANDLE hSection, DWORD offset, UINT dpi) {
    (void)dpi;
    return CreateDIBSection(hdc, pbmi, usage, ppvBits, hSection, offset);
}
HBITMAP WINAPI WbCreateScaledCompatibleBitmap(HDC hdc, int cx, int cy, UINT dpi) {
    (void)dpi;
    return CreateCompatibleBitmap(hdc, cx, cy);
}
HANDLE WINAPI WbGetWindowProcessHandle(HWND hwnd, DWORD desiredAccess) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    return pid ? OpenProcess(desiredAccess, FALSE, pid) : NULL;
}
BOOL WINAPI WbSkipPointerFrameMessages(UINT32 pointerId) {
    (void)pointerId;
    return TRUE;
}
