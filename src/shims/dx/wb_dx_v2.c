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
