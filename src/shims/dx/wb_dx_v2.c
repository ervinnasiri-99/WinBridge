/*
 * WinBridge v2.0 — Extended DX11On12, DirectComposition, DXGI & Media Foundation Shims
 * Author: Ervin (2026) | License: MIT
 */

#define COBJMACROS
#include <windows.h>
#include <objbase.h>
#include <stdint.h>

/* ============================================================================
 * 1. D3D11 / D3D11On12 / DirectComposition / DXGI Win10 Extensions
 * ============================================================================ */
HRESULT WINAPI WbCreateDirect3D11SurfaceFromDXGISurface(IUnknown* dxgiSurface, IUnknown** graphicsSurface) {
    if (!dxgiSurface || !graphicsSurface) return E_POINTER;
    dxgiSurface->lpVtbl->AddRef(dxgiSurface);
    *graphicsSurface = dxgiSurface;
    return S_OK;
}

HRESULT WINAPI WbD3D11On12CreateDevice(
    IUnknown* pDevice, UINT Flags, const DWORD* pFeatureLevels, UINT FeatureLevels,
    IUnknown* const* ppCommandQueues, UINT NumQueues, UINT NodeMask,
    IUnknown** ppDevice, IUnknown** ppImmediateContext, DWORD* pChosenFeatureLevel
) {
    (void)pDevice; (void)Flags; (void)pFeatureLevels; (void)FeatureLevels;
    (void)ppCommandQueues; (void)NumQueues; (void)NodeMask;
    if (ppDevice) *ppDevice = NULL;
    if (ppImmediateContext) *ppImmediateContext = NULL;
    if (pChosenFeatureLevel) *pChosenFeatureLevel = 0;
    return E_NOINTERFACE;
}

HRESULT WINAPI WbD3D11CreateDeviceForD3D12(
    IUnknown* pDevice, UINT Flags, const DWORD* pFeatureLevels, UINT FeatureLevels,
    UINT NumQueues, UINT NodeMask, IUnknown** ppDevice, IUnknown** ppImmediateContext, DWORD* pChosenFeatureLevel
) {
    return WbD3D11On12CreateDevice(pDevice, Flags, pFeatureLevels, FeatureLevels, NULL, NumQueues, NodeMask,
                                   ppDevice, ppImmediateContext, pChosenFeatureLevel);
}

HRESULT WINAPI WbDCompositionAttachMouseDragToHwnd(IUnknown* visual, HWND hwnd, BOOL enable) {
    (void)visual; (void)hwnd; (void)enable;
    return S_OK;
}

HRESULT WINAPI WbDCompositionAttachMouseWheelToHwnd(IUnknown* visual, HWND hwnd, BOOL enable) {
    (void)visual; (void)hwnd; (void)enable;
    return S_OK;
}

HRESULT WINAPI WbApplyCompatResolutionQuirking(PVOID a, PVOID b) {
    (void)a; (void)b;
    return S_OK;
}

HRESULT WINAPI WbPIXBeginCapture(DWORD flags, PVOID params) { (void)flags; (void)params; return S_OK; }
HRESULT WINAPI WbPIXEndCapture(BOOL discard) { (void)discard; return S_OK; }
DWORD   WINAPI WbPIXGetCaptureState(void) { return 0; }

/* ============================================================================
 * 2. Media Foundation (mfplat.dll) Windows 10 Extensions
 * ============================================================================ */
HRESULT WINAPI WbMFTEnum2(
    GUID guidCategory, UINT32 Flags, const void* pInputType, const void* pOutputType,
    IUnknown* pAttributes, IUnknown*** pppMFTActivate, UINT32* pnumMFTActivate
) {
    (void)pAttributes;
    typedef HRESULT (WINAPI *PFN_MFTEnumEx)(GUID, UINT32, const void*, const void*, IUnknown***, UINT32*);
    HMODULE hMf = LoadLibraryW(L"mfplat.dll");
    PFN_MFTEnumEx pFn = hMf ? (PFN_MFTEnumEx)GetProcAddress(hMf, "MFTEnumEx") : NULL;
    if (pFn) return pFn(guidCategory, Flags, pInputType, pOutputType, pppMFTActivate, pnumMFTActivate);
    if (pppMFTActivate) *pppMFTActivate = NULL;
    if (pnumMFTActivate) *pnumMFTActivate = 0;
    return S_OK;
}

HRESULT WINAPI WbMFCreateMemoryBufferFromRawBuffer(DWORD cbMaxLength, BYTE* pbBuffer, IUnknown** ppBuffer) {
    typedef HRESULT (WINAPI *PFN_MFCreateMemoryBuffer)(DWORD, IUnknown**);
    HMODULE hMf = LoadLibraryW(L"mfplat.dll");
    PFN_MFCreateMemoryBuffer pFn = hMf ? (PFN_MFCreateMemoryBuffer)GetProcAddress(hMf, "MFCreateMemoryBuffer") : NULL;
    (void)pbBuffer;
    return pFn ? pFn(cbMaxLength, ppBuffer) : E_NOTIMPL;
}

HRESULT WINAPI WbMFCreateMFByteStreamOnIStreamWithFlags(IUnknown* pStream, DWORD flags, IUnknown** ppByteStream) {
    (void)flags;
    typedef HRESULT (WINAPI *PFN_MFCreateBS)(IUnknown*, IUnknown**);
    HMODULE hMf = LoadLibraryW(L"mfplat.dll");
    PFN_MFCreateBS pFn = hMf ? (PFN_MFCreateBS)GetProcAddress(hMf, "MFCreateMFByteStreamOnIStream") : NULL;
    return pFn ? pFn(pStream, ppByteStream) : E_NOTIMPL;
}

HRESULT WINAPI WbMFCreateD3D12SynchronizationObject(IUnknown* pDevice, REFIID riid, void** ppvSyncObject) {
    (void)pDevice; (void)riid;
    if (ppvSyncObject) *ppvSyncObject = NULL;
    return E_NOINTERFACE;
}

HRESULT WINAPI WbMFSetMinimumMemoryAlignment(DWORD alignment) {
    (void)alignment;
    return S_OK;
}

/* ============================================================================
 * 3. Proton-Class Gaming Shims: XInput 1.4/UAP -> 1.3/9_1_0, GameInput, DirectStorage
 * ============================================================================ */
static HMODULE WbLoadNativeXInput(void) {
    static HMODULE s_XInput = NULL;
    static LONG    s_Loaded = 0;
    if (InterlockedCompareExchange(&s_Loaded, 1, 0) == 0) {
        HMODULE h = LoadLibraryW(L"xinput1_4.dll");
        if (!h) h = LoadLibraryW(L"xinput1_3.dll");
        if (!h) h = LoadLibraryW(L"xinput9_1_0.dll");
        s_XInput = h;
    }
    return s_XInput;
}

DWORD WINAPI WbXInputGetState(DWORD dwUserIndex, void* pState) {
    HMODULE h = WbLoadNativeXInput();
    if (h) {
        typedef DWORD (WINAPI *PFN_XI)(DWORD, void*);
        PFN_XI fn = (PFN_XI)GetProcAddress(h, "XInputGetState");
        if (fn) return fn(dwUserIndex, pState);
    }
    return ERROR_DEVICE_NOT_CONNECTED;
}

DWORD WINAPI WbXInputSetState(DWORD dwUserIndex, void* pVibration) {
    HMODULE h = WbLoadNativeXInput();
    if (h) {
        typedef DWORD (WINAPI *PFN_XI)(DWORD, void*);
        PFN_XI fn = (PFN_XI)GetProcAddress(h, "XInputSetState");
        if (fn) return fn(dwUserIndex, pVibration);
    }
    return ERROR_DEVICE_NOT_CONNECTED;
}

DWORD WINAPI WbXInputGetCapabilities(DWORD dwUserIndex, DWORD dwFlags, void* pCaps) {
    HMODULE h = WbLoadNativeXInput();
    if (h) {
        typedef DWORD (WINAPI *PFN_XI)(DWORD, DWORD, void*);
        PFN_XI fn = (PFN_XI)GetProcAddress(h, "XInputGetCapabilities");
        if (fn) return fn(dwUserIndex, dwFlags, pCaps);
    }
    return ERROR_DEVICE_NOT_CONNECTED;
}

void WINAPI WbXInputEnable(BOOL enable) {
    HMODULE h = WbLoadNativeXInput();
    if (h) {
        typedef void (WINAPI *PFN_XI)(BOOL);
        PFN_XI fn = (PFN_XI)GetProcAddress(h, "XInputEnable");
        if (fn) fn(enable);
    }
}

DWORD WINAPI WbXInputGetBatteryInformation(DWORD dwUserIndex, BYTE devType, void* pBattery) {
    HMODULE h = WbLoadNativeXInput();
    if (h) {
        typedef DWORD (WINAPI *PFN_XI)(DWORD, BYTE, void*);
        PFN_XI fn = (PFN_XI)GetProcAddress(h, "XInputGetBatteryInformation");
        if (fn) return fn(dwUserIndex, devType, pBattery);
    }
    return ERROR_DEVICE_NOT_CONNECTED;
}

DWORD WINAPI WbXInputGetKeystroke(DWORD dwUserIndex, DWORD dwReserved, void* pKeystroke) {
    HMODULE h = WbLoadNativeXInput();
    if (h) {
        typedef DWORD (WINAPI *PFN_XI)(DWORD, DWORD, void*);
        PFN_XI fn = (PFN_XI)GetProcAddress(h, "XInputGetKeystroke");
        if (fn) return fn(dwUserIndex, dwReserved, pKeystroke);
    }
    return ERROR_EMPTY;
}

DWORD WINAPI WbXInputGetAudioDeviceIds(DWORD dwUserIndex, LPWSTR pRenderId, UINT* pRenderCount, LPWSTR pCaptureId, UINT* pCaptureCount) {
    (void)dwUserIndex;
    if (pRenderId && pRenderCount && *pRenderCount > 0) pRenderId[0] = L'\0';
    if (pCaptureId && pCaptureCount && *pCaptureCount > 0) pCaptureId[0] = L'\0';
    if (pRenderCount) *pRenderCount = 0;
    if (pCaptureCount) *pCaptureCount = 0;
    return ERROR_DEVICE_NOT_CONNECTED;
}

HRESULT WINAPI WbGameInputCreate(void** ppGameInput) {
    if (ppGameInput) *ppGameInput = NULL;
    return E_NOINTERFACE; /* Clean fallback to XInput/DirectInput/RawInput */
}

HRESULT WINAPI WbDStorageGetFactory(REFIID riid, void** ppv) {
    (void)riid;
    if (ppv) *ppv = NULL;
    return E_NOINTERFACE; /* Clean fallback to standard Win32 async file I/O */
}

HRESULT WINAPI WbDStorageSetConfiguration(const void* config) {
    (void)config;
    return S_OK;
}

HRESULT WINAPI WbDStorageSetConfiguration1(const void* config) {
    (void)config;
    return S_OK;
}

HRESULT WINAPI WbDStorageCreateCompressionCodec(UINT32 format, UINT32 numThreads, REFIID riid, void** ppv) {
    (void)format; (void)numThreads; (void)riid;
    if (ppv) *ppv = NULL;
    return E_NOINTERFACE;
}

HRESULT WINAPI WbUpdateHMDEmulationStatus(BOOL enable) {
    (void)enable;
    return S_OK;
}
