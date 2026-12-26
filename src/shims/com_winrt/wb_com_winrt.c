/*
 * WinBridge — COM & WinRT Desktop Bridge Shim (wb_com_winrt.dll)
 * Author: Ervin (2026) | License: MIT
 *
 * Implements:
 *   - Full HSTRING runtime (WindowsCreateString, WindowsCreateStringReference,
 *     WindowsDeleteString, WindowsDuplicateString, WindowsGetStringRawBuffer,
 *     WindowsGetStringLen, WindowsIsStringEmpty, WindowsCompareStringOrdinal,
 *     WindowsConcatString, WindowsSubstring, WindowsStringHasEmbeddedNull)
 *     -> Fixes 32-bit CEF / Ubisoft Connect / Electron WinRT import crashes!
 *   - RoInitialize / RoUninitialize / RoGetActivationFactory / RoActivateInstance / RoOriginateError
 *   - Built-in Desktop WinRT COM objects:
 *       Windows.UI.ViewManagement.UISettings (dark/light theme & accent color)
 *       Windows.Globalization.Language
 *       Windows.System.Profile.AnalyticsInfo
 *       Windows.Storage.UserDataPaths
 */

#define COBJMACROS
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <stdint.h>
#include <string.h>
#include "winbridge/wb_common.h"

/* ============================================================================
 * 1. Complete HSTRING Runtime (Fast-Pass Reference + Heap Refcounted)
 * ============================================================================ */
#define WB_HSTRING_FLAG_REFERENCE 0x00000001u
#define WB_HSTRING_MAGIC          0x57424853u /* 'WBHS' */

typedef struct _WB_HSTRING_INTERNAL {
    uint32_t       flags;
    uint32_t       length;
    uint32_t       magic;
    volatile long  refCount;
    const wchar_t* buffer;
} WB_HSTRING_INTERNAL;

typedef struct _WB_HSTRING_HEADER_COMPAT {
    union {
        PVOID Reserved1;
#if defined(_WIN64)
        char  Reserved2[24];
#else
        char  Reserved2[20];
#endif
    } Reserved;
} WB_HSTRING_HEADER_COMPAT;

typedef void* WB_HSTRING;

HRESULT WINAPI WbWindowsCreateString(PCWSTR sourceString, UINT32 length, WB_HSTRING* string) {
    if (!string) return E_INVALIDARG;
    *string = NULL;

    if (length == 0) {
        return S_OK; /* NULL HSTRING represents empty string per WinRT ABI */
    }
    if (!sourceString) return E_POINTER;

    size_t allocSize = sizeof(WB_HSTRING_INTERNAL) + ((size_t)length + 1) * sizeof(wchar_t);
    WB_HSTRING_INTERNAL* hs = (WB_HSTRING_INTERNAL*)HeapAlloc(GetProcessHeap(), 0, allocSize);
    if (!hs) return E_OUTOFMEMORY;

    wchar_t* strBuf = (wchar_t*)(hs + 1);
    memcpy(strBuf, sourceString, (size_t)length * sizeof(wchar_t));
    strBuf[length] = L'\0';

    hs->flags    = 0;
    hs->length   = length;
    hs->magic    = WB_HSTRING_MAGIC;
    hs->refCount = 1;
    hs->buffer   = strBuf;

    *string = (WB_HSTRING)hs;
    return S_OK;
}

HRESULT WINAPI WbWindowsCreateStringReference(
    PCWSTR sourceString,
    UINT32 length,
    WB_HSTRING_HEADER_COMPAT* hstringHeader,
    WB_HSTRING* string
) {
    if (!hstringHeader || !string) return E_INVALIDARG;
    *string = NULL;

    if (length == 0) {
        return S_OK;
    }
    if (!sourceString) return E_POINTER;
    if (sourceString[length] != L'\0') return E_INVALIDARG;

    /* Store fast-pass descriptor inside caller-provided HSTRING_HEADER */
    WB_HSTRING_INTERNAL* hs = (WB_HSTRING_INTERNAL*)HeapAlloc(GetProcessHeap(), 0, sizeof(WB_HSTRING_INTERNAL));
    if (!hs) return E_OUTOFMEMORY;
    hs->flags    = WB_HSTRING_FLAG_REFERENCE;
    hs->length   = length;
    hs->magic    = WB_HSTRING_MAGIC;
    hs->refCount = 1;
    hs->buffer   = sourceString;
    hstringHeader->Reserved.Reserved1 = hs;

    *string = (WB_HSTRING)hs;
    return S_OK;
}

HRESULT WINAPI WbWindowsDeleteString(WB_HSTRING string) {
    if (!string) return S_OK;
    WB_HSTRING_INTERNAL* hs = (WB_HSTRING_INTERNAL*)string;
    if (hs->magic != WB_HSTRING_MAGIC) return S_OK;

    if (InterlockedDecrement(&hs->refCount) == 0) {
        hs->magic = 0;
        HeapFree(GetProcessHeap(), 0, hs);
    }
    return S_OK;
}

HRESULT WINAPI WbWindowsDuplicateString(WB_HSTRING string, WB_HSTRING* newString) {
    if (!newString) return E_INVALIDARG;
    *newString = NULL;
    if (!string) return S_OK;

    WB_HSTRING_INTERNAL* hs = (WB_HSTRING_INTERNAL*)string;
    if (hs->flags & WB_HSTRING_FLAG_REFERENCE) {
        return WbWindowsCreateString(hs->buffer, hs->length, newString);
    }
    InterlockedIncrement(&hs->refCount);
    *newString = string;
    return S_OK;
}

PCWSTR WINAPI WbWindowsGetStringRawBuffer(WB_HSTRING string, UINT32* length) {
    if (!string) {
        if (length) *length = 0;
        return L"";
    }
    WB_HSTRING_INTERNAL* hs = (WB_HSTRING_INTERNAL*)string;
    if (length) *length = hs->length;
    return hs->buffer ? hs->buffer : L"";
}

UINT32 WINAPI WbWindowsGetStringLen(WB_HSTRING string) {
    if (!string) return 0;
    return ((WB_HSTRING_INTERNAL*)string)->length;
}

BOOL WINAPI WbWindowsIsStringEmpty(WB_HSTRING string) {
    return (WbWindowsGetStringLen(string) == 0) ? TRUE : FALSE;
}

HRESULT WINAPI WbWindowsCompareStringOrdinal(WB_HSTRING string1, WB_HSTRING string2, INT32* result) {
    if (!result) return E_INVALIDARG;
    UINT32 len1 = 0, len2 = 0;
    PCWSTR s1 = WbWindowsGetStringRawBuffer(string1, &len1);
    PCWSTR s2 = WbWindowsGetStringRawBuffer(string2, &len2);
    UINT32 minLen = len1 < len2 ? len1 : len2;

    for (UINT32 i = 0; i < minLen; ++i) {
        if (s1[i] != s2[i]) {
            *result = (s1[i] < s2[i]) ? -1 : 1;
            return S_OK;
        }
    }
    if (len1 == len2) *result = 0;
    else *result = (len1 < len2) ? -1 : 1;
    return S_OK;
}

HRESULT WINAPI WbWindowsConcatString(WB_HSTRING string1, WB_HSTRING string2, WB_HSTRING* newString) {
    if (!newString) return E_INVALIDARG;
    *newString = NULL;

    UINT32 len1 = 0, len2 = 0;
    PCWSTR s1 = WbWindowsGetStringRawBuffer(string1, &len1);
    PCWSTR s2 = WbWindowsGetStringRawBuffer(string2, &len2);
    UINT32 total = len1 + len2;
    if (total == 0) return S_OK;

    wchar_t* tmp = (wchar_t*)HeapAlloc(GetProcessHeap(), 0, ((size_t)total + 1) * sizeof(wchar_t));
    if (!tmp) return E_OUTOFMEMORY;
    if (len1) memcpy(tmp, s1, (size_t)len1 * sizeof(wchar_t));
    if (len2) memcpy(tmp + len1, s2, (size_t)len2 * sizeof(wchar_t));
    tmp[total] = L'\0';

    HRESULT hr = WbWindowsCreateString(tmp, total, newString);
    HeapFree(GetProcessHeap(), 0, tmp);
    return hr;
}

HRESULT WINAPI WbWindowsSubstring(WB_HSTRING string, UINT32 startIndex, WB_HSTRING* newString) {
    if (!newString) return E_INVALIDARG;
    *newString = NULL;
    UINT32 len = 0;
    PCWSTR s = WbWindowsGetStringRawBuffer(string, &len);
    if (startIndex > len) return E_BOUNDS;
    return WbWindowsCreateString(s + startIndex, len - startIndex, newString);
}

HRESULT WINAPI WbWindowsStringHasEmbeddedNull(WB_HSTRING string, BOOL* hasEmbedNull) {
    if (!hasEmbedNull) return E_INVALIDARG;
    *hasEmbedNull = FALSE;
    UINT32 len = 0;
    PCWSTR s = WbWindowsGetStringRawBuffer(string, &len);
    for (UINT32 i = 0; i < len; ++i) {
        if (s[i] == L'\0') { *hasEmbedNull = TRUE; break; }
    }
    return S_OK;
}

/* ============================================================================
 * 2. Desktop WinRT COM Objects (UISettings, Language, AnalyticsInfo, UserDataPaths)
 * ============================================================================ */
typedef struct _WB_RGBA {
    BYTE A;
    BYTE R;
    BYTE G;
    BYTE B;
} WB_RGBA;

typedef struct _WB_WINRT_OBJECT WB_WINRT_OBJECT;

typedef struct _WB_WINRT_VTBL {
    /* IUnknown */
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(WB_WINRT_OBJECT* self, REFIID riid, void** ppv);
    ULONG   (STDMETHODCALLTYPE *AddRef)(WB_WINRT_OBJECT* self);
    ULONG   (STDMETHODCALLTYPE *Release)(WB_WINRT_OBJECT* self);
    /* IInspectable */
    HRESULT (STDMETHODCALLTYPE *GetIids)(WB_WINRT_OBJECT* self, ULONG* iidCount, IID** iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(WB_WINRT_OBJECT* self, WB_HSTRING* className);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(WB_WINRT_OBJECT* self, int* trustLevel);
    /* IActivationFactory / Desktop Bridge helpers */
    HRESULT (STDMETHODCALLTYPE *ActivateInstance)(WB_WINRT_OBJECT* self, void** instance);
    HRESULT (STDMETHODCALLTYPE *GetColorValue)(WB_WINRT_OBJECT* self, int desiredColor, WB_RGBA* value);
    HRESULT (STDMETHODCALLTYPE *GetLanguageTag)(WB_WINRT_OBJECT* self, WB_HSTRING* tag);
} WB_WINRT_VTBL;

struct _WB_WINRT_OBJECT {
    const WB_WINRT_VTBL* lpVtbl;
    volatile long        refCount;
    wchar_t              className[128];
};

static const IID WB_IID_IInspectable       = { 0xAF86E2E0, 0xB12D, 0x4C6A, { 0x9C, 0x5A, 0xD7, 0xAA, 0x65, 0x10, 0x1E, 0x90 } };
static const IID WB_IID_IActivationFactory = { 0x00000035, 0x0000, 0x0000, { 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

static HRESULT STDMETHODCALLTYPE WbWinRt_QueryInterface(WB_WINRT_OBJECT* self, REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    *ppv = NULL;
    if (!riid) return E_INVALIDARG;
    /* Only advertise interfaces whose vtable slots we actually implement!
     * Blindly returning S_OK for IUISettings2/IUISettings3/etc. causes Chromium 159
     * to call ActivateInstance as get_TextScaleFactor(double*) -> 0xC0000005. */
    if (IsEqualIID(riid, &IID_IUnknown) ||
        IsEqualIID(riid, &WB_IID_IInspectable) ||
        IsEqualIID(riid, &WB_IID_IActivationFactory)) {
        InterlockedIncrement(&self->refCount);
        *ppv = self;
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE WbWinRt_AddRef(WB_WINRT_OBJECT* self) {
    return (ULONG)InterlockedIncrement(&self->refCount);
}

static ULONG STDMETHODCALLTYPE WbWinRt_Release(WB_WINRT_OBJECT* self) {
    ULONG r = (ULONG)InterlockedDecrement(&self->refCount);
    if (r == 0) HeapFree(GetProcessHeap(), 0, self);
    return r;
}

static HRESULT STDMETHODCALLTYPE WbWinRt_GetIids(WB_WINRT_OBJECT* self, ULONG* iidCount, IID** iids) {
    (void)self;
    if (iidCount) *iidCount = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE WbWinRt_GetRuntimeClassName(WB_WINRT_OBJECT* self, WB_HSTRING* className) {
    return WbWindowsCreateString(self->className, (UINT32)wcslen(self->className), className);
}

static HRESULT STDMETHODCALLTYPE WbWinRt_GetTrustLevel(WB_WINRT_OBJECT* self, int* trustLevel) {
    (void)self;
    if (trustLevel) *trustLevel = 0; /* BaseTrust */
    return S_OK;
}

static WB_WINRT_OBJECT* WbCreateWinRtObj(const wchar_t* className);

static HRESULT STDMETHODCALLTYPE WbWinRt_ActivateInstance(WB_WINRT_OBJECT* self, void** instance) {
    if (!instance) return E_POINTER;
    WB_WINRT_OBJECT* inst = WbCreateWinRtObj(self->className);
    if (!inst) return E_OUTOFMEMORY;
    *instance = inst;
    return S_OK;
}

/* UISettings::GetColorValue(UIColorType) — returns real desktop theme / dark-mode colors */
static HRESULT STDMETHODCALLTYPE WbWinRt_GetColorValue(WB_WINRT_OBJECT* self, int desiredColor, WB_RGBA* value) {
    (void)self;
    if (!value) return E_POINTER;

    DWORD appsUseLight = 1;
    DWORD cb = sizeof(appsUseLight);
    RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &appsUseLight, &cb);

    int dark = (appsUseLight == 0);
    switch (desiredColor) {
    case 0: /* Background */
        value->A = 255; value->R = dark ? 24 : 255; value->G = dark ? 24 : 255; value->B = dark ? 24 : 255;
        break;
    case 1: /* Foreground */
        value->A = 255; value->R = dark ? 245 : 16; value->G = dark ? 245 : 16; value->B = dark ? 245 : 16;
        break;
    default: /* Accent */
        value->A = 255; value->R = 0; value->G = 120; value->B = 215;
        break;
    }
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE WbWinRt_GetLanguageTag(WB_WINRT_OBJECT* self, WB_HSTRING* tag) {
    (void)self;
    wchar_t locale[LOCALE_NAME_MAX_LENGTH];
    if (GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH) <= 0) {
        wcscpy(locale, L"en-US");
    }
    return WbWindowsCreateString(locale, (UINT32)wcslen(locale), tag);
}

static const WB_WINRT_VTBL g_WbWinRtVtbl = {
    WbWinRt_QueryInterface,
    WbWinRt_AddRef,
    WbWinRt_Release,
    WbWinRt_GetIids,
    WbWinRt_GetRuntimeClassName,
    WbWinRt_GetTrustLevel,
    WbWinRt_ActivateInstance,
    WbWinRt_GetColorValue,
    WbWinRt_GetLanguageTag
};

static WB_WINRT_OBJECT* WbCreateWinRtObj(const wchar_t* className) {
    WB_WINRT_OBJECT* obj = (WB_WINRT_OBJECT*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(WB_WINRT_OBJECT));
    if (!obj) return NULL;
    obj->lpVtbl   = &g_WbWinRtVtbl;
    obj->refCount = 1;
    wcsncpy(obj->className, className ? className : L"Windows.Foundation.Object", 127);
    obj->className[127] = L'\0';
    return obj;
}

/* ============================================================================
 * 3. WinRT Initialization & Activation Entry Points
 * ============================================================================ */
HRESULT WINAPI WbRoInitialize(int initType) {
    DWORD coFlags = (initType == 0) ? COINIT_APARTMENTTHREADED : COINIT_MULTITHREADED;
    HRESULT hr = CoInitializeEx(NULL, coFlags);
    return (hr == RPC_E_CHANGED_MODE) ? S_OK : hr;
}

void WINAPI WbRoUninitialize(void) {
    CoUninitialize();
}

static int WbIsSupportedDesktopWinRtClass(const wchar_t* name) {
    if (!name) return 0;
    return _wcsicmp(name, L"Windows.UI.ViewManagement.UISettings") == 0 ||
           _wcsicmp(name, L"Windows.Globalization.Language") == 0 ||
           _wcsicmp(name, L"Windows.Globalization.GeographicRegion") == 0 ||
           _wcsicmp(name, L"Windows.System.Profile.AnalyticsInfo") == 0 ||
           _wcsicmp(name, L"Windows.Storage.UserDataPaths") == 0 ||
           _wcsicmp(name, L"Windows.ApplicationModel.DataTransfer.Clipboard") == 0 ||
           _wcsicmp(name, L"Windows.UI.Notifications.ToastNotificationManager") == 0 ||
           _wcsicmp(name, L"Windows.Security.Credentials.UI.UserConsentVerifier") == 0 ||
           _wcsicmp(name, L"Windows.Media.SystemMediaTransportControls") == 0 ||
           _wcsicmp(name, L"Windows.Devices.Input.TouchCapabilities") == 0 ||
           _wcsicmp(name, L"Windows.UI.Core.CoreWindow") == 0 ||
           _wcsnicmp(name, L"Windows.Foundation.", 19) == 0;
}

/* v0.4: C++/WinRT & Chromium HSTRING_BUFFER preallocation + RoGetAgileReference */
HRESULT WINAPI WbWindowsPreallocateStringBuffer(UINT32 length, WCHAR** charBuffer, PVOID* bufferHandle) {
    if (!charBuffer || !bufferHandle) return E_INVALIDARG;
    size_t allocSize = sizeof(WB_HSTRING_INTERNAL) + ((size_t)length + 1) * sizeof(wchar_t);
    WB_HSTRING_INTERNAL* hs = (WB_HSTRING_INTERNAL*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, allocSize);
    if (!hs) return E_OUTOFMEMORY;
    wchar_t* buf = (wchar_t*)(hs + 1);
    hs->length = length; hs->magic = WB_HSTRING_MAGIC; hs->refCount = 1; hs->buffer = buf;
    *charBuffer   = buf;
    *bufferHandle = hs;
    return S_OK;
}

HRESULT WINAPI WbWindowsPromoteStringBuffer(PVOID bufferHandle, WB_HSTRING* string) {
    if (!bufferHandle || !string) return E_INVALIDARG;
    *string = (WB_HSTRING)bufferHandle;
    return S_OK;
}

HRESULT WINAPI WbWindowsDeleteStringBuffer(PVOID bufferHandle) {
    return WbWindowsDeleteString((WB_HSTRING)bufferHandle);
}

HRESULT WINAPI WbRoGetAgileReference(int options, REFIID riid, IUnknown* pUnk, IUnknown** ppAgileReference) {
    (void)options; (void)riid;
    if (!pUnk || !ppAgileReference) return E_INVALIDARG;
    IUnknown_AddRef(pUnk);
    *ppAgileReference = pUnk;
    return S_OK;
}

/* CoreMessaging.dll shim (Godot 4.8, OBS 33 libobs-winrt.dll, WinUI/WinRT helpers) */
typedef struct _WB_DISPATCHER_QUEUE_CTRL WB_DISPATCHER_QUEUE_CTRL;
typedef struct _WB_DQC_VTBL {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(WB_DISPATCHER_QUEUE_CTRL*, REFIID, void**);
    ULONG   (STDMETHODCALLTYPE *AddRef)(WB_DISPATCHER_QUEUE_CTRL*);
    ULONG   (STDMETHODCALLTYPE *Release)(WB_DISPATCHER_QUEUE_CTRL*);
    HRESULT (STDMETHODCALLTYPE *GetIids)(WB_DISPATCHER_QUEUE_CTRL*, ULONG*, IID**);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(WB_DISPATCHER_QUEUE_CTRL*, WB_HSTRING*);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(WB_DISPATCHER_QUEUE_CTRL*, int*);
    HRESULT (STDMETHODCALLTYPE *get_DispatcherQueue)(WB_DISPATCHER_QUEUE_CTRL*, void**);
    HRESULT (STDMETHODCALLTYPE *ShutdownQueueAsync)(WB_DISPATCHER_QUEUE_CTRL*, void**);
} WB_DQC_VTBL;

struct _WB_DISPATCHER_QUEUE_CTRL {
    const WB_DQC_VTBL* lpVtbl;
    volatile long      refCount;
};

static HRESULT STDMETHODCALLTYPE WbDqc_QI(WB_DISPATCHER_QUEUE_CTRL* s, REFIID r, void** p) {
    (void)r; if (!p) return E_POINTER; InterlockedIncrement(&s->refCount); *p = s; return S_OK;
}
static ULONG STDMETHODCALLTYPE WbDqc_AddRef(WB_DISPATCHER_QUEUE_CTRL* s) { return (ULONG)InterlockedIncrement(&s->refCount); }
static ULONG STDMETHODCALLTYPE WbDqc_Release(WB_DISPATCHER_QUEUE_CTRL* s) {
    ULONG r = (ULONG)InterlockedDecrement(&s->refCount);
    if (r == 0) HeapFree(GetProcessHeap(), 0, s);
    return r;
}
static HRESULT STDMETHODCALLTYPE WbDqc_GetIids(WB_DISPATCHER_QUEUE_CTRL* s, ULONG* c, IID** ids) {
    (void)s; if (c) *c = 0; if (ids) *ids = NULL; return S_OK;
}
static HRESULT STDMETHODCALLTYPE WbDqc_GetName(WB_DISPATCHER_QUEUE_CTRL* s, WB_HSTRING* n) {
    (void)s; return WbWindowsCreateString(L"Windows.System.DispatcherQueueController", 40, n);
}
static HRESULT STDMETHODCALLTYPE WbDqc_GetTrust(WB_DISPATCHER_QUEUE_CTRL* s, int* lvl) {
    (void)s; if (lvl) *lvl = 0; return S_OK;
}
static HRESULT STDMETHODCALLTYPE WbDqc_GetQueue(WB_DISPATCHER_QUEUE_CTRL* s, void** outQ) {
    if (!outQ) return E_POINTER;
    InterlockedIncrement(&s->refCount);
    *outQ = s;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE WbDqc_Shutdown(WB_DISPATCHER_QUEUE_CTRL* s, void** outAsync) {
    (void)s; if (outAsync) *outAsync = NULL; return S_OK;
}

static const WB_DQC_VTBL g_WbDqcVtbl = {
    WbDqc_QI, WbDqc_AddRef, WbDqc_Release,
    WbDqc_GetIids, WbDqc_GetName, WbDqc_GetTrust,
    WbDqc_GetQueue, WbDqc_Shutdown
};

HRESULT WINAPI WbCreateDispatcherQueueController(PVOID options, PVOID* dispatcherQueueController) {
    (void)options;
    if (!dispatcherQueueController) return E_POINTER;
    WB_DISPATCHER_QUEUE_CTRL* obj = (WB_DISPATCHER_QUEUE_CTRL*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(WB_DISPATCHER_QUEUE_CTRL));
    if (!obj) return E_OUTOFMEMORY;
    obj->lpVtbl   = &g_WbDqcVtbl;
    obj->refCount = 1;
    *dispatcherQueueController = obj;
    return S_OK;
}

HRESULT WINAPI WbRoGetActivationFactory(WB_HSTRING activatableClassId, REFIID iid, void** factory) {
    if (!factory) return E_POINTER;
    *factory = NULL;
    PCWSTR name = WbWindowsGetStringRawBuffer(activatableClassId, NULL);
    if (!WbIsSupportedDesktopWinRtClass(name)) {
        return REGDB_E_CLASSNOTREG;
    }
    if (iid &&
        !IsEqualIID(iid, &IID_IUnknown) &&
        !IsEqualIID(iid, &WB_IID_IInspectable) &&
        !IsEqualIID(iid, &WB_IID_IActivationFactory)) {
        return E_NOINTERFACE;
    }
    WB_WINRT_OBJECT* obj = WbCreateWinRtObj(name);
    if (!obj) return E_OUTOFMEMORY;
    *factory = obj;
    WbLogEvent(WB_LOG_TRACE, "wb_com_winrt", "RoGetActivationFactory served Desktop WinRT class");
    return S_OK;
}

HRESULT WINAPI WbRoActivateInstance(WB_HSTRING activatableClassId, void** instance) {
    return WbRoGetActivationFactory(activatableClassId, NULL, instance);
}

BOOL WINAPI WbRoOriginateError(HRESULT error, WB_HSTRING message) {
    (void)error; (void)message;
    return TRUE;
}

BOOL WINAPI WbRoOriginateErrorW(HRESULT error, UINT cchMax, PCWSTR message) {
    (void)error; (void)cchMax; (void)message;
    return TRUE;
}

HRESULT WINAPI WbCoIncrementMTAUsage(PVOID* pCookie) {
    if (pCookie) *pCookie = (PVOID)(ULONG_PTR)0x57424D54u;
    return S_OK;
}

HRESULT WINAPI WbCoDecrementMTAUsage(PVOID Cookie) {
    (void)Cookie;
    return S_OK;
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID reserved) {
    (void)hInst; (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hInst);
    }
    return TRUE;
}
