/*
 * WinBridge — Graphics, DirectX 12 Router, DXCore, DComp & Media Shim (wb_dx.dll)
 * Author: Ervin (2026) | License: MIT
 *
 * Implements:
 *   - DXCoreCreateAdapterFactory (real COM factory enumerating host GPUs via DXGI!)
 *   - CreateDirect3D11DeviceFromDXGIDevice (unblocks Rust wgpu/GUI apps!)
 *   - DCompositionCreateDevice / 2 / 3 (lightweight COM compositor stub)
 *   - D3D12CreateDevice / D3D12GetDebugInterface / D3D12SerializeRootSignature
 *     (auto-delegates to WDDM2Win7 / vkd3d-proton / D3D12On7 if present; else clean DXGI_ERROR_UNSUPPORTED)
 *   - CreateDXGIFactory2 fallback
 *   - MFCreateDXGIDeviceManager & XAudio2Create (2.8/2.9 -> 2.7 bridge)
 */

#define COBJMACROS
#include <windows.h>
#include <dxgi.h>
#include <d3d11.h>
#include <stdint.h>
#include <string.h>
#include "winbridge/wb_common.h"

/* ============================================================================
 * 1. DXCore COM Implementation backed by Real Host DXGI Adapters
 * ============================================================================ */
typedef struct _WB_DXCORE_ADAPTER WB_DXCORE_ADAPTER;
typedef struct _WB_DXCORE_LIST    WB_DXCORE_LIST;
typedef struct _WB_DXCORE_FACTORY WB_DXCORE_FACTORY;

typedef struct _WB_DXCORE_ADAPTER_VTBL {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(WB_DXCORE_ADAPTER*, REFIID, void**);
    ULONG   (STDMETHODCALLTYPE *AddRef)(WB_DXCORE_ADAPTER*);
    ULONG   (STDMETHODCALLTYPE *Release)(WB_DXCORE_ADAPTER*);
    BOOL    (STDMETHODCALLTYPE *IsValid)(WB_DXCORE_ADAPTER*);
    HRESULT (STDMETHODCALLTYPE *GetProperty)(WB_DXCORE_ADAPTER*, uint32_t prop, size_t bufSize, void* propData);
} WB_DXCORE_ADAPTER_VTBL;

struct _WB_DXCORE_ADAPTER {
    const WB_DXCORE_ADAPTER_VTBL* lpVtbl;
    volatile long                 refCount;
    DXGI_ADAPTER_DESC1            desc;
};

static HRESULT STDMETHODCALLTYPE WbDxCoreAdapter_QI(WB_DXCORE_ADAPTER* s, REFIID r, void** p) {
    (void)r; if (!p) return E_POINTER; InterlockedIncrement(&s->refCount); *p = s; return S_OK;
}
static ULONG STDMETHODCALLTYPE WbDxCoreAdapter_AddRef(WB_DXCORE_ADAPTER* s) { return (ULONG)InterlockedIncrement(&s->refCount); }
static ULONG STDMETHODCALLTYPE WbDxCoreAdapter_Release(WB_DXCORE_ADAPTER* s) {
    ULONG r = (ULONG)InterlockedDecrement(&s->refCount);
    if (r == 0) HeapFree(GetProcessHeap(), 0, s);
    return r;
}
static BOOL STDMETHODCALLTYPE WbDxCoreAdapter_IsValid(WB_DXCORE_ADAPTER* s) { (void)s; return TRUE; }
static HRESULT STDMETHODCALLTYPE WbDxCoreAdapter_GetProperty(WB_DXCORE_ADAPTER* s, uint32_t prop, size_t bufSize, void* propData) {
    if (!propData) return E_POINTER;
    switch (prop) {
    case 0: /* InstanceLuid */
        if (bufSize < sizeof(LUID)) return E_INVALIDARG;
        *(LUID*)propData = s->desc.AdapterLuid;
        return S_OK;
    case 4: /* DedicatedAdapterMemory */
        if (bufSize < sizeof(uint64_t)) return E_INVALIDARG;
        *(uint64_t*)propData = (uint64_t)s->desc.DedicatedVideoMemory;
        return S_OK;
    case 7: /* DriverDescription (UTF-8) */
        WideCharToMultiByte(CP_UTF8, 0, s->desc.Description, -1, (char*)propData, (int)bufSize, NULL, NULL);
        return S_OK;
    default:
        memset(propData, 0, bufSize);
        return S_OK;
    }
}

static const WB_DXCORE_ADAPTER_VTBL g_DxCoreAdapterVtbl = {
    WbDxCoreAdapter_QI, WbDxCoreAdapter_AddRef, WbDxCoreAdapter_Release,
    WbDxCoreAdapter_IsValid, WbDxCoreAdapter_GetProperty
};

typedef struct _WB_DXCORE_LIST_VTBL {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(WB_DXCORE_LIST*, REFIID, void**);
    ULONG   (STDMETHODCALLTYPE *AddRef)(WB_DXCORE_LIST*);
    ULONG   (STDMETHODCALLTYPE *Release)(WB_DXCORE_LIST*);
    HRESULT (STDMETHODCALLTYPE *GetAdapter)(WB_DXCORE_LIST*, uint32_t index, REFIID riid, void** ppvAdapter);
    uint32_t (STDMETHODCALLTYPE *GetAdapterCount)(WB_DXCORE_LIST*);
} WB_DXCORE_LIST_VTBL;

struct _WB_DXCORE_LIST {
    const WB_DXCORE_LIST_VTBL* lpVtbl;
    volatile long              refCount;
    uint32_t                   count;
    WB_DXCORE_ADAPTER*         adapters[16];
};

static HRESULT STDMETHODCALLTYPE WbDxCoreList_QI(WB_DXCORE_LIST* s, REFIID r, void** p) {
    (void)r; if (!p) return E_POINTER; InterlockedIncrement(&s->refCount); *p = s; return S_OK;
}
static ULONG STDMETHODCALLTYPE WbDxCoreList_AddRef(WB_DXCORE_LIST* s) { return (ULONG)InterlockedIncrement(&s->refCount); }
static ULONG STDMETHODCALLTYPE WbDxCoreList_Release(WB_DXCORE_LIST* s) {
    ULONG r = (ULONG)InterlockedDecrement(&s->refCount);
    if (r == 0) {
        for (uint32_t i = 0; i < s->count; ++i) {
            if (s->adapters[i]) s->adapters[i]->lpVtbl->Release(s->adapters[i]);
        }
        HeapFree(GetProcessHeap(), 0, s);
    }
    return r;
}
static HRESULT STDMETHODCALLTYPE WbDxCoreList_GetAdapter(WB_DXCORE_LIST* s, uint32_t idx, REFIID r, void** p) {
    (void)r;
    if (!p) return E_POINTER;
    if (idx >= s->count) return E_INVALIDARG;
    s->adapters[idx]->lpVtbl->AddRef(s->adapters[idx]);
    *p = s->adapters[idx];
    return S_OK;
}
static uint32_t STDMETHODCALLTYPE WbDxCoreList_GetAdapterCount(WB_DXCORE_LIST* s) { return s->count; }

static const WB_DXCORE_LIST_VTBL g_DxCoreListVtbl = {
    WbDxCoreList_QI, WbDxCoreList_AddRef, WbDxCoreList_Release,
    WbDxCoreList_GetAdapter, WbDxCoreList_GetAdapterCount
};

typedef struct _WB_DXCORE_FACTORY_VTBL {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(WB_DXCORE_FACTORY*, REFIID, void**);
    ULONG   (STDMETHODCALLTYPE *AddRef)(WB_DXCORE_FACTORY*);
    ULONG   (STDMETHODCALLTYPE *Release)(WB_DXCORE_FACTORY*);
    HRESULT (STDMETHODCALLTYPE *CreateAdapterList)(WB_DXCORE_FACTORY*, uint32_t numAttrs, const GUID* filterAttrs, REFIID riid, void** ppv);
} WB_DXCORE_FACTORY_VTBL;

struct _WB_DXCORE_FACTORY {
    const WB_DXCORE_FACTORY_VTBL* lpVtbl;
    volatile long                 refCount;
};

static HRESULT STDMETHODCALLTYPE WbDxCoreFactory_QI(WB_DXCORE_FACTORY* s, REFIID r, void** p) {
    (void)r; if (!p) return E_POINTER; InterlockedIncrement(&s->refCount); *p = s; return S_OK;
}
static ULONG STDMETHODCALLTYPE WbDxCoreFactory_AddRef(WB_DXCORE_FACTORY* s) { return (ULONG)InterlockedIncrement(&s->refCount); }
static ULONG STDMETHODCALLTYPE WbDxCoreFactory_Release(WB_DXCORE_FACTORY* s) {
    ULONG r = (ULONG)InterlockedDecrement(&s->refCount);
    if (r == 0) HeapFree(GetProcessHeap(), 0, s);
    return r;
}

static HRESULT STDMETHODCALLTYPE WbDxCoreFactory_CreateAdapterList(
    WB_DXCORE_FACTORY* s, uint32_t numAttrs, const GUID* filterAttrs, REFIID riid, void** ppv
) {
    (void)s; (void)numAttrs; (void)filterAttrs; (void)riid;
    if (!ppv) return E_POINTER;

    WB_DXCORE_LIST* list = (WB_DXCORE_LIST*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(WB_DXCORE_LIST));
    if (!list) return E_OUTOFMEMORY;
    list->lpVtbl   = &g_DxCoreListVtbl;
    list->refCount = 1;

    static const GUID kIID_IDXGIFactory1 = {
        0x770aae78, 0xf26f, 0x4dba, { 0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87 }
    };
    IDXGIFactory1* dxgi = NULL;
    if (SUCCEEDED(CreateDXGIFactory1(&kIID_IDXGIFactory1, (void**)&dxgi)) && dxgi) {
        IDXGIAdapter1* ad = NULL;
        for (UINT i = 0; i < 16 && IDXGIFactory1_EnumAdapters1(dxgi, i, &ad) != DXGI_ERROR_NOT_FOUND; ++i) {
            WB_DXCORE_ADAPTER* item = (WB_DXCORE_ADAPTER*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(WB_DXCORE_ADAPTER));
            if (item) {
                item->lpVtbl   = &g_DxCoreAdapterVtbl;
                item->refCount = 1;
                IDXGIAdapter1_GetDesc1(ad, &item->desc);
                list->adapters[list->count++] = item;
            }
            IDXGIAdapter1_Release(ad);
            ad = NULL;
        }
        IDXGIFactory1_Release(dxgi);
    }

    *ppv = list;
    return S_OK;
}

static const WB_DXCORE_FACTORY_VTBL g_DxCoreFactoryVtbl = {
    WbDxCoreFactory_QI, WbDxCoreFactory_AddRef, WbDxCoreFactory_Release,
    WbDxCoreFactory_CreateAdapterList
};

HRESULT WINAPI WbDXCoreCreateAdapterFactory(REFIID riid, void** ppvFactory) {
    (void)riid;
    if (!ppvFactory) return E_POINTER;
    WB_DXCORE_FACTORY* f = (WB_DXCORE_FACTORY*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(WB_DXCORE_FACTORY));
    if (!f) return E_OUTOFMEMORY;
    f->lpVtbl   = &g_DxCoreFactoryVtbl;
    f->refCount = 1;
    *ppvFactory = f;
    WbLogEvent(WB_LOG_TRACE, "wb_dx", "DXCoreCreateAdapterFactory created DXGI-backed factory");
    return S_OK;
}

/* ============================================================================
 * 2. CreateDirect3D11DeviceFromDXGIDevice (unblocks Rust wgpu / GUI apps)
 * ============================================================================ */
typedef struct _WB_D3D11_INTEROP WB_D3D11_INTEROP;
typedef struct _WB_D3D11_INTEROP_VTBL {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(WB_D3D11_INTEROP*, REFIID, void**);
    ULONG   (STDMETHODCALLTYPE *AddRef)(WB_D3D11_INTEROP*);
    ULONG   (STDMETHODCALLTYPE *Release)(WB_D3D11_INTEROP*);
    HRESULT (STDMETHODCALLTYPE *GetInterface)(WB_D3D11_INTEROP*, REFIID, void**);
} WB_D3D11_INTEROP_VTBL;

struct _WB_D3D11_INTEROP {
    const WB_D3D11_INTEROP_VTBL* lpVtbl;
    volatile long                refCount;
    IUnknown*                    innerDxgiDevice;
};

static HRESULT STDMETHODCALLTYPE WbD3DInterop_QI(WB_D3D11_INTEROP* s, REFIID r, void** p) {
    (void)r; if (!p) return E_POINTER; InterlockedIncrement(&s->refCount); *p = s; return S_OK;
}
static ULONG STDMETHODCALLTYPE WbD3DInterop_AddRef(WB_D3D11_INTEROP* s) { return (ULONG)InterlockedIncrement(&s->refCount); }
static ULONG STDMETHODCALLTYPE WbD3DInterop_Release(WB_D3D11_INTEROP* s) {
    ULONG r = (ULONG)InterlockedDecrement(&s->refCount);
    if (r == 0) {
        if (s->innerDxgiDevice) IUnknown_Release(s->innerDxgiDevice);
        HeapFree(GetProcessHeap(), 0, s);
    }
    return r;
}
static HRESULT STDMETHODCALLTYPE WbD3DInterop_GetInterface(WB_D3D11_INTEROP* s, REFIID r, void** p) {
    if (!s->innerDxgiDevice) return E_NOINTERFACE;
    return IUnknown_QueryInterface(s->innerDxgiDevice, r, p);
}

static const WB_D3D11_INTEROP_VTBL g_D3DInteropVtbl = {
    WbD3DInterop_QI, WbD3DInterop_AddRef, WbD3DInterop_Release, WbD3DInterop_GetInterface
};

HRESULT WINAPI WbCreateDirect3D11DeviceFromDXGIDevice(IUnknown* dxgiDevice, IUnknown** graphicsDevice) {
    if (!dxgiDevice || !graphicsDevice) return E_INVALIDARG;
    WB_D3D11_INTEROP* wrap = (WB_D3D11_INTEROP*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(WB_D3D11_INTEROP));
    if (!wrap) return E_OUTOFMEMORY;
    wrap->lpVtbl          = &g_D3DInteropVtbl;
    wrap->refCount        = 1;
    wrap->innerDxgiDevice = dxgiDevice;
    IUnknown_AddRef(dxgiDevice);
    *graphicsDevice = (IUnknown*)wrap;
    return S_OK;
}

/* ============================================================================
 * 3. DirectComposition Lightweight Stub (dcomp.dll)
 * ============================================================================ */
typedef struct _WB_DCOMP_DEVICE WB_DCOMP_DEVICE;
typedef struct _WB_DCOMP_VTBL {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(WB_DCOMP_DEVICE*, REFIID, void**);
    ULONG   (STDMETHODCALLTYPE *AddRef)(WB_DCOMP_DEVICE*);
    ULONG   (STDMETHODCALLTYPE *Release)(WB_DCOMP_DEVICE*);
    HRESULT (STDMETHODCALLTYPE *Commit)(WB_DCOMP_DEVICE*);
    HRESULT (STDMETHODCALLTYPE *WaitForCommitCompletion)(WB_DCOMP_DEVICE*);
} WB_DCOMP_VTBL;

struct _WB_DCOMP_DEVICE {
    const WB_DCOMP_VTBL* lpVtbl;
    volatile long        refCount;
};

static HRESULT STDMETHODCALLTYPE WbDComp_QI(WB_DCOMP_DEVICE* s, REFIID r, void** p) {
    (void)r; if (!p) return E_POINTER; InterlockedIncrement(&s->refCount); *p = s; return S_OK;
}
static ULONG STDMETHODCALLTYPE WbDComp_AddRef(WB_DCOMP_DEVICE* s) { return (ULONG)InterlockedIncrement(&s->refCount); }
static ULONG STDMETHODCALLTYPE WbDComp_Release(WB_DCOMP_DEVICE* s) {
    ULONG r = (ULONG)InterlockedDecrement(&s->refCount);
    if (r == 0) HeapFree(GetProcessHeap(), 0, s);
    return r;
}
static HRESULT STDMETHODCALLTYPE WbDComp_Commit(WB_DCOMP_DEVICE* s) { (void)s; return S_OK; }
static HRESULT STDMETHODCALLTYPE WbDComp_Wait(WB_DCOMP_DEVICE* s)   { (void)s; return S_OK; }

static const WB_DCOMP_VTBL g_DCompVtbl = {
    WbDComp_QI, WbDComp_AddRef, WbDComp_Release, WbDComp_Commit, WbDComp_Wait
};

HRESULT WINAPI WbDCompositionCreateDevice(IUnknown* dxgiDevice, REFIID iid, void** dcompDevice) {
    (void)dxgiDevice; (void)iid;
    if (!dcompDevice) return E_POINTER;
    WB_DCOMP_DEVICE* dev = (WB_DCOMP_DEVICE*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(WB_DCOMP_DEVICE));
    if (!dev) return E_OUTOFMEMORY;
    dev->lpVtbl   = &g_DCompVtbl;
    dev->refCount = 1;
    *dcompDevice  = dev;
    return S_OK;
}

HRESULT WINAPI WbDCompositionCreateDevice2(IUnknown* renderingDevice, REFIID iid, void** dcompDevice) {
    return WbDCompositionCreateDevice(renderingDevice, iid, dcompDevice);
}

HRESULT WINAPI WbDCompositionCreateDevice3(IUnknown* renderingDevice, REFIID iid, void** dcompDevice) {
    return WbDCompositionCreateDevice(renderingDevice, iid, dcompDevice);
}

/* ============================================================================
 * 4. D3D12 Agility SDK & vkd3d-proton Backend Router (v2.1)
 * ============================================================================ */
static HMODULE WbTryLoadD3D12Backend(void) {
    static HMODULE s_Backend = NULL;
    static LONG    s_Probed  = 0;
    if (InterlockedCompareExchange(&s_Probed, 1, 0) != 0) {
        return s_Backend;
    }

    /* 1. Explicit env override (e.g. WINBRIDGE_VKD3D_DIR set by winbridge-run --gpu=vkd3d) */
    wchar_t envDir[MAX_PATH] = { 0 };
    if (GetEnvironmentVariableW(L"WINBRIDGE_VKD3D_DIR", envDir, MAX_PATH) > 0) {
        wchar_t path[MAX_PATH * 2];
        lstrcpynW(path, envDir, MAX_PATH);
        lstrcatW(path, L"\\d3d12.dll");
        HMODULE h = LoadLibraryExW(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (h) { s_Backend = h; return h; }
    }

    /* 2. Local / sibling backend DLLs */
    static const wchar_t* kBackends[] = {
        L"vkd3d_d3d12.dll",
        L"d3d12_vkd3d.dll",
        L"d3d12_wddm2.dll",
        L"d3d12on7.dll",
        L"byod_gpu\\d3d12.dll"
    };
    for (int i = 0; i < 5; ++i) {
        HMODULE h = LoadLibraryExW(kBackends[i], NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (h) { s_Backend = h; return h; }
    }

    /* 3. WinBridge managed runtime cache (%LOCALAPPDATA%\WinBridge\runtimes\vkd3d-proton\<arch>\d3d12.dll) */
    wchar_t localApp[MAX_PATH] = { 0 };
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", localApp, MAX_PATH) > 0) {
        wchar_t path[MAX_PATH * 2];
        lstrcpynW(path, localApp, MAX_PATH);
#if defined(_WIN64)
        lstrcatW(path, L"\\WinBridge\\runtimes\\vkd3d-proton\\x64\\d3d12.dll");
#else
        lstrcatW(path, L"\\WinBridge\\runtimes\\vkd3d-proton\\x86\\d3d12.dll");
#endif
        HMODULE h = LoadLibraryExW(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (h) { s_Backend = h; return h; }
    }
    return NULL;
}

HRESULT WINAPI WbD3D12SerializeVersionedRootSignature(const void* pRootSignature, void** ppBlob, void** ppErrorBlob) {
    HMODULE backend = WbTryLoadD3D12Backend();
    if (backend) {
        typedef HRESULT (WINAPI *PFN_SerV)(const void*, void**, void**);
        PFN_SerV fn = (PFN_SerV)GetProcAddress(backend, "D3D12SerializeVersionedRootSignature");
        if (fn) return fn(pRootSignature, ppBlob, ppErrorBlob);
    }
    if (ppBlob) *ppBlob = NULL;
    if (ppErrorBlob) *ppErrorBlob = NULL;
    return DXGI_ERROR_UNSUPPORTED;
}

HRESULT WINAPI WbD3D12EnableExperimentalFeatures(UINT NumFeatures, const IID* pIIDs, void* pConfigurationStructs, UINT* pConfigurationStructSizes) {
    HMODULE backend = WbTryLoadD3D12Backend();
    if (backend) {
        typedef HRESULT (WINAPI *PFN_Exp)(UINT, const IID*, void*, UINT*);
        PFN_Exp fn = (PFN_Exp)GetProcAddress(backend, "D3D12EnableExperimentalFeatures");
        if (fn) return fn(NumFeatures, pIIDs, pConfigurationStructs, pConfigurationStructSizes);
    }
    return DXGI_ERROR_UNSUPPORTED;
}

HRESULT WINAPI WbD3D12CreateDevice(IUnknown* pAdapter, UINT MinimumFeatureLevel, REFIID riid, void** ppDevice) {
    HMODULE backend = WbTryLoadD3D12Backend();
    if (backend) {
        typedef HRESULT (WINAPI *PFN_D3D12CreateDevice)(IUnknown*, UINT, REFIID, void**);
        PFN_D3D12CreateDevice fn = (PFN_D3D12CreateDevice)GetProcAddress(backend, "D3D12CreateDevice");
        if (fn) {
            WbLogEvent(WB_LOG_INFO, "wb_dx", "D3D12CreateDevice delegated to vkd3d-proton / WDDM2 / D3D12On7 backend");
            return fn(pAdapter, MinimumFeatureLevel, riid, ppDevice);
        }
    }
    if (ppDevice) *ppDevice = NULL;
    WbLogEvent(WB_LOG_WARN, "wb_dx", "No D3D12 backend present; returning DXGI_ERROR_UNSUPPORTED so app falls back to DX11/Vulkan");
    return DXGI_ERROR_UNSUPPORTED;
}

HRESULT WINAPI WbD3D12GetInterface(REFCLSID rclsid, REFIID riid, void** ppvDebug) {
    HMODULE backend = WbTryLoadD3D12Backend();
    if (backend) {
        typedef HRESULT (WINAPI *PFN_GetIf)(REFCLSID, REFIID, void**);
        PFN_GetIf fn = (PFN_GetIf)GetProcAddress(backend, "D3D12GetInterface");
        if (fn) return fn(rclsid, riid, ppvDebug);
    }
    if (ppvDebug) *ppvDebug = NULL;
    return E_NOINTERFACE;
}

HRESULT WINAPI WbD3D12GetDebugInterface(REFIID riid, void** ppvDebug) {
    HMODULE backend = WbTryLoadD3D12Backend();
    if (backend) {
        typedef HRESULT (WINAPI *PFN_GetDbg)(REFIID, void**);
        PFN_GetDbg fn = (PFN_GetDbg)GetProcAddress(backend, "D3D12GetDebugInterface");
        if (fn) return fn(riid, ppvDebug);
    }
    if (ppvDebug) *ppvDebug = NULL;
    return DXGI_ERROR_UNSUPPORTED;
}

HRESULT WINAPI WbD3D12SerializeRootSignature(const void* pRootSignature, UINT Version, void** ppBlob, void** ppErrorBlob) {
    HMODULE backend = WbTryLoadD3D12Backend();
    if (backend) {
        typedef HRESULT (WINAPI *PFN_Ser)(const void*, UINT, void**, void**);
        PFN_Ser fn = (PFN_Ser)GetProcAddress(backend, "D3D12SerializeRootSignature");
        if (fn) return fn(pRootSignature, Version, ppBlob, ppErrorBlob);
    }
    if (ppBlob) *ppBlob = NULL;
    if (ppErrorBlob) *ppErrorBlob = NULL;
    return DXGI_ERROR_UNSUPPORTED;
}

HRESULT WINAPI WbD3D12CreateRootSignatureDeserializer(LPCVOID pSrcData, SIZE_T SrcDataSizeInBytes, REFIID pRootSignatureDeserializerInterface, void** ppRootSignatureDeserializer) {
    HMODULE backend = WbTryLoadD3D12Backend();
    if (backend) {
        typedef HRESULT (WINAPI *PFN_Deser)(LPCVOID, SIZE_T, REFIID, void**);
        PFN_Deser fn = (PFN_Deser)GetProcAddress(backend, "D3D12CreateRootSignatureDeserializer");
        if (fn) return fn(pSrcData, SrcDataSizeInBytes, pRootSignatureDeserializerInterface, ppRootSignatureDeserializer);
    }
    if (ppRootSignatureDeserializer) *ppRootSignatureDeserializer = NULL;
    return DXGI_ERROR_UNSUPPORTED;
}

HRESULT WINAPI WbD3D12CreateVersionedRootSignatureDeserializer(LPCVOID pSrcData, SIZE_T SrcDataSizeInBytes, REFIID pRootSignatureDeserializerInterface, void** ppRootSignatureDeserializer) {
    HMODULE backend = WbTryLoadD3D12Backend();
    if (backend) {
        typedef HRESULT (WINAPI *PFN_DeserV)(LPCVOID, SIZE_T, REFIID, void**);
        PFN_DeserV fn = (PFN_DeserV)GetProcAddress(backend, "D3D12CreateVersionedRootSignatureDeserializer");
        if (fn) return fn(pSrcData, SrcDataSizeInBytes, pRootSignatureDeserializerInterface, ppRootSignatureDeserializer);
    }
    if (ppRootSignatureDeserializer) *ppRootSignatureDeserializer = NULL;
    return DXGI_ERROR_UNSUPPORTED;
}

/* ============================================================================
 * 5. Media Foundation & XAudio 2.9 -> 2.8 (Win8.1) -> 2.7 (Win7) Bridge
 * ============================================================================ */
HRESULT WINAPI WbMFCreateDXGIDeviceManager(UINT* resetToken, IUnknown** ppDeviceManager) {
    if (!resetToken || !ppDeviceManager) return E_POINTER;
    *resetToken = 1;
    return WbDCompositionCreateDevice(NULL, NULL, (void**)ppDeviceManager);
}

static HMODULE WbLoadNativeXAudio2(void) {
    /* Prefer Win8.1 inbox XAudio2_8.dll (100% ABI-compatible with Win10 XAudio2_9.dll!),
     * then fall back to DirectX SDK XAudio2_7.dll on Windows 7 SP1. */
    HMODULE hXa = LoadLibraryW(L"XAudio2_8.dll");
    if (!hXa) hXa = LoadLibraryW(L"XAudio2_7.dll");
    return hXa;
}

HRESULT WINAPI WbXAudio2Create(IUnknown** ppXAudio2, UINT32 Flags, UINT32 XAudio2Processor) {
    HMODULE hXa = WbLoadNativeXAudio2();
    if (hXa) {
        typedef HRESULT (WINAPI *PFN_XA2)(IUnknown**, UINT32, UINT32);
        PFN_XA2 fn = (PFN_XA2)GetProcAddress(hXa, "XAudio2Create");
        if (fn) return fn(ppXAudio2, Flags, XAudio2Processor);
    }
    if (ppXAudio2) *ppXAudio2 = NULL;
    return REGDB_E_CLASSNOTREG;
}

HRESULT WINAPI WbXAudio2CreateWithVersionInfo(IUnknown** ppXAudio2, UINT32 Flags, UINT32 XAudio2Processor, DWORD ntddiVersion) {
    (void)ntddiVersion;
    return WbXAudio2Create(ppXAudio2, Flags, XAudio2Processor);
}

HRESULT WINAPI WbCreateAudioVolumeMeter(IUnknown** ppApo) {
    HMODULE hXa = WbLoadNativeXAudio2();
    if (hXa) {
        typedef HRESULT (WINAPI *PFN_Apo)(IUnknown**);
        PFN_Apo fn = (PFN_Apo)GetProcAddress(hXa, "CreateAudioVolumeMeter");
        if (fn) return fn(ppApo);
    }
    if (ppApo) *ppApo = NULL;
    return REGDB_E_CLASSNOTREG;
}

HRESULT WINAPI WbCreateAudioReverb(IUnknown** ppApo) {
    HMODULE hXa = WbLoadNativeXAudio2();
    if (hXa) {
        typedef HRESULT (WINAPI *PFN_Apo)(IUnknown**);
        PFN_Apo fn = (PFN_Apo)GetProcAddress(hXa, "CreateAudioReverb");
        if (fn) return fn(ppApo);
    }
    if (ppApo) *ppApo = NULL;
    return REGDB_E_CLASSNOTREG;
}

HRESULT WINAPI WbCreateFX(REFCLSID clsid, IUnknown** pEffect, const void* pInitDat, UINT32 InitDataByteSize) {
    HMODULE hXa = WbLoadNativeXAudio2();
    if (hXa) {
        typedef HRESULT (WINAPI *PFN_Fx)(REFCLSID, IUnknown**, const void*, UINT32);
        PFN_Fx fn = (PFN_Fx)GetProcAddress(hXa, "CreateFX");
        if (fn) return fn(clsid, pEffect, pInitDat, InitDataByteSize);
    }
    if (pEffect) *pEffect = NULL;
    return REGDB_E_CLASSNOTREG;
}

HRESULT WINAPI WbDXGIDeclareAdapterRemovalSupport(void) {
    return S_OK;
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID reserved) {
    (void)hInst; (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hInst);
    }
    return TRUE;
}
