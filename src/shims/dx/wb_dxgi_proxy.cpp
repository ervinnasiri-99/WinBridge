/*
 * WinBridge v2.1 — DXGI 1.4 / 1.5 / 1.6 COM Upgrade Proxy (wb_dx.dll)
 * Author: Ervin (2026) | License: MIT
 *
 * Clean-room COM inheritance wrapper upgrading Windows 7 SP1 (IDXGIFactory1) and
 * Windows 8.1 (IDXGIFactory2) up to Windows 10/11 IDXGIFactory6 & IDXGIAdapter4:
 *   - IDXGIFactory3: GetCreationFlags
 *   - IDXGIFactory4: EnumAdapterByLuid, EnumWarpAdapter
 *   - IDXGIFactory5: CheckFeatureSupport (DXGI_FEATURE_PRESENT_ALLOW_TEARING)
 *   - IDXGIFactory6: EnumAdapterByGpuPreference (sorts real host GPUs by VRAM!)
 *   - IDXGIAdapter3/4: QueryVideoMemoryInfo, GetDesc3
 *
 * When a user deploys DXVK (dxgi.dll) next to a game/app, native CreateDXGIFactory2
 * already implements IDXGIFactory6 and is returned directly with zero overhead!
 */

#include <windows.h>
#include <dxgi1_6.h>
#include <atomic>
#include <cstring>
#include <vector>
#include <algorithm>

/* ============================================================================
 * 1. IDXGIAdapter4 Proxy (wraps native IDXGIAdapter1/2 on Win7/Win8.1)
 * ============================================================================ */
class WbDXGIAdapterProxy final : public IDXGIAdapter4 {
    std::atomic<ULONG> ref_{1};
    IDXGIAdapter*  a0_ = nullptr;
    IDXGIAdapter1* a1_ = nullptr;
    IDXGIAdapter2* a2_ = nullptr;
    UINT64         reservation_ = 0;

public:
    explicit WbDXGIAdapterProxy(IDXGIAdapter1* base) : a1_(base) {
        if (a1_) {
            a1_->AddRef();
            a1_->QueryInterface(__uuidof(IDXGIAdapter),  reinterpret_cast<void**>(&a0_));
            a1_->QueryInterface(__uuidof(IDXGIAdapter2), reinterpret_cast<void**>(&a2_));
        }
    }
    ~WbDXGIAdapterProxy() {
        if (a2_) a2_->Release();
        if (a1_) a1_->Release();
        if (a0_) a0_->Release();
    }

    IDXGIAdapter1* Unwrap() const { return a1_; }

    /* IUnknown */
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDXGIObject) ||
            riid == __uuidof(IDXGIAdapter)  || riid == __uuidof(IDXGIAdapter1) ||
            riid == __uuidof(IDXGIAdapter2) || riid == __uuidof(IDXGIAdapter3) ||
            riid == __uuidof(IDXGIAdapter4)) {
            *ppv = static_cast<IDXGIAdapter4*>(this);
            AddRef();
            return S_OK;
        }
        return a1_ ? a1_->QueryInterface(riid, ppv) : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --ref_;
        if (r == 0) delete this;
        return r;
    }

    /* IDXGIObject */
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID n, UINT sz, const void* d) override { return a1_->SetPrivateData(n, sz, d); }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID n, const IUnknown* u) override { return a1_->SetPrivateDataInterface(n, u); }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID n, UINT* sz, void* d) override { return a1_->GetPrivateData(n, sz, d); }
    HRESULT STDMETHODCALLTYPE GetParent(REFIID r, void** p) override { return a1_->GetParent(r, p); }

    /* IDXGIAdapter */
    HRESULT STDMETHODCALLTYPE EnumOutputs(UINT o, IDXGIOutput** out) override { return a1_->EnumOutputs(o, out); }
    HRESULT STDMETHODCALLTYPE GetDesc(DXGI_ADAPTER_DESC* d) override { return a1_->GetDesc(d); }
    HRESULT STDMETHODCALLTYPE CheckInterfaceSupport(REFGUID g, LARGE_INTEGER* u) override { return a1_->CheckInterfaceSupport(g, u); }

    /* IDXGIAdapter1 */
    HRESULT STDMETHODCALLTYPE GetDesc1(DXGI_ADAPTER_DESC1* d) override { return a1_->GetDesc1(d); }

    /* IDXGIAdapter2 */
    HRESULT STDMETHODCALLTYPE GetDesc2(DXGI_ADAPTER_DESC2* d) override {
        if (!d) return E_POINTER;
        if (a2_) return a2_->GetDesc2(d);
        DXGI_ADAPTER_DESC1 d1 = {};
        HRESULT hr = a1_->GetDesc1(&d1);
        if (FAILED(hr)) return hr;
        std::memset(d, 0, sizeof(*d));
        std::memcpy(d->Description, d1.Description, sizeof(d->Description));
        d->VendorId              = d1.VendorId;
        d->DeviceId              = d1.DeviceId;
        d->SubSysId              = d1.SubSysId;
        d->Revision              = d1.Revision;
        d->DedicatedVideoMemory  = d1.DedicatedVideoMemory;
        d->DedicatedSystemMemory = d1.DedicatedSystemMemory;
        d->SharedSystemMemory    = d1.SharedSystemMemory;
        d->AdapterLuid           = d1.AdapterLuid;
        d->Flags                 = d1.Flags;
        d->GraphicsPreemptionGranularity = DXGI_GRAPHICS_PREEMPTION_DMA_BUFFER_BOUNDARY;
        d->ComputePreemptionGranularity  = DXGI_COMPUTE_PREEMPTION_DMA_BUFFER_BOUNDARY;
        return S_OK;
    }

    /* IDXGIAdapter3 */
    HRESULT STDMETHODCALLTYPE RegisterHardwareContentProtectionTeardownStatusEvent(HANDLE h, DWORD* cookie) override {
        (void)h;
        if (cookie) *cookie = 1;
        return S_OK;
    }
    void STDMETHODCALLTYPE UnregisterHardwareContentProtectionTeardownStatus(DWORD cookie) override { (void)cookie; }
    HRESULT STDMETHODCALLTYPE QueryVideoMemoryInfo(UINT nodeIndex, DXGI_MEMORY_SEGMENT_GROUP group, DXGI_QUERY_VIDEO_MEMORY_INFO* info) override {
        (void)nodeIndex;
        if (!info) return E_POINTER;
        DXGI_ADAPTER_DESC1 d1 = {};
        a1_->GetDesc1(&d1);
        UINT64 total = (group == DXGI_MEMORY_SEGMENT_GROUP_LOCAL)
            ? (d1.DedicatedVideoMemory ? (UINT64)d1.DedicatedVideoMemory : (UINT64)d1.SharedSystemMemory)
            : (UINT64)d1.SharedSystemMemory;
        if (total == 0) total = 512ULL * 1024ULL * 1024ULL;
        info->Budget                   = (total * 85ULL) / 100ULL;
        info->CurrentUsage             = total / 8ULL;
        info->AvailableForReservation  = total / 2ULL;
        info->CurrentReservation       = reservation_;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetVideoMemoryReservation(UINT nodeIndex, DXGI_MEMORY_SEGMENT_GROUP group, UINT64 bytes) override {
        (void)nodeIndex; (void)group;
        reservation_ = bytes;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE RegisterVideoMemoryBudgetChangeNotificationEvent(HANDLE h, DWORD* cookie) override {
        (void)h;
        if (cookie) *cookie = 2;
        return S_OK;
    }
    void STDMETHODCALLTYPE UnregisterVideoMemoryBudgetChangeNotification(DWORD cookie) override { (void)cookie; }

    /* IDXGIAdapter4 */
    HRESULT STDMETHODCALLTYPE GetDesc3(DXGI_ADAPTER_DESC3* d) override {
        if (!d) return E_POINTER;
        DXGI_ADAPTER_DESC2 d2 = {};
        HRESULT hr = GetDesc2(&d2);
        if (FAILED(hr)) return hr;
        std::memset(d, 0, sizeof(*d));
        std::memcpy(d->Description, d2.Description, sizeof(d->Description));
        d->VendorId              = d2.VendorId;
        d->DeviceId              = d2.DeviceId;
        d->SubSysId              = d2.SubSysId;
        d->Revision              = d2.Revision;
        d->DedicatedVideoMemory  = d2.DedicatedVideoMemory;
        d->DedicatedSystemMemory = d2.DedicatedSystemMemory;
        d->SharedSystemMemory    = d2.SharedSystemMemory;
        d->AdapterLuid           = d2.AdapterLuid;
        d->Flags                 = (DXGI_ADAPTER_FLAG3)d2.Flags;
        d->GraphicsPreemptionGranularity = d2.GraphicsPreemptionGranularity;
        d->ComputePreemptionGranularity  = d2.ComputePreemptionGranularity;
        return S_OK;
    }
};

/* ============================================================================
 * 2. IDXGIFactory6 Proxy (wraps native IDXGIFactory1/2 on Win7/Win8.1)
 * ============================================================================ */
class WbDXGIFactoryProxy final : public IDXGIFactory7 {
    std::atomic<ULONG> ref_{1};
    IDXGIFactory1* f1_ = nullptr;
    IDXGIFactory2* f2_ = nullptr;
    UINT           creationFlags_ = 0;

    static HRESULT WrapAdapter(IDXGIAdapter1* raw, REFIID riid, void** ppv) {
        if (!raw || !ppv) return E_POINTER;
        /* If caller asked for IDXGIAdapter/1/2 directly, returning raw avoids breaking
         * D3D11CreateDevice's internal private QI on stock Win7/8.1 d3d11.dll! */
        if (riid == __uuidof(IDXGIAdapter) || riid == __uuidof(IDXGIAdapter1) || riid == __uuidof(IDXGIAdapter2)) {
            HRESULT hr = raw->QueryInterface(riid, ppv);
            if (SUCCEEDED(hr)) return hr;
        }
        auto* proxy = new WbDXGIAdapterProxy(raw);
        HRESULT hr = proxy->QueryInterface(riid, ppv);
        proxy->Release();
        return hr;
    }

public:
    WbDXGIFactoryProxy(IDXGIFactory1* base, UINT flags) : f1_(base), creationFlags_(flags) {
        if (f1_) {
            f1_->AddRef();
            f1_->QueryInterface(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&f2_));
        }
    }
    ~WbDXGIFactoryProxy() {
        if (f2_) f2_->Release();
        if (f1_) f1_->Release();
    }

    /* IUnknown */
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDXGIObject) ||
            riid == __uuidof(IDXGIFactory)  || riid == __uuidof(IDXGIFactory1) ||
            riid == __uuidof(IDXGIFactory2) || riid == __uuidof(IDXGIFactory3) ||
            riid == __uuidof(IDXGIFactory4) || riid == __uuidof(IDXGIFactory5) ||
            riid == __uuidof(IDXGIFactory6) || riid == __uuidof(IDXGIFactory7)) {
            *ppv = static_cast<IDXGIFactory7*>(this);
            AddRef();
            return S_OK;
        }
        return f1_ ? f1_->QueryInterface(riid, ppv) : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --ref_;
        if (r == 0) delete this;
        return r;
    }

    /* IDXGIObject */
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID n, UINT sz, const void* d) override { return f1_->SetPrivateData(n, sz, d); }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID n, const IUnknown* u) override { return f1_->SetPrivateDataInterface(n, u); }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID n, UINT* sz, void* d) override { return f1_->GetPrivateData(n, sz, d); }
    HRESULT STDMETHODCALLTYPE GetParent(REFIID r, void** p) override { return f1_->GetParent(r, p); }

    /* IDXGIFactory */
    HRESULT STDMETHODCALLTYPE EnumAdapters(UINT a, IDXGIAdapter** out) override { return f1_->EnumAdapters(a, out); }
    HRESULT STDMETHODCALLTYPE MakeWindowAssociation(HWND h, UINT f) override { return f1_->MakeWindowAssociation(h, f); }
    HRESULT STDMETHODCALLTYPE GetWindowAssociation(HWND* h) override { return f1_->GetWindowAssociation(h); }
    HRESULT STDMETHODCALLTYPE CreateSwapChain(IUnknown* d, DXGI_SWAP_CHAIN_DESC* desc, IDXGISwapChain** out) override { return f1_->CreateSwapChain(d, desc, out); }
    HRESULT STDMETHODCALLTYPE CreateSoftwareAdapter(HMODULE m, IDXGIAdapter** out) override { return f1_->CreateSoftwareAdapter(m, out); }

    /* IDXGIFactory1 */
    HRESULT STDMETHODCALLTYPE EnumAdapters1(UINT a, IDXGIAdapter1** out) override { return f1_->EnumAdapters1(a, out); }
    BOOL    STDMETHODCALLTYPE IsCurrent() override { return f1_->IsCurrent(); }

    /* IDXGIFactory2 */
    BOOL    STDMETHODCALLTYPE IsWindowedStereoEnabled() override { return f2_ ? f2_->IsWindowedStereoEnabled() : FALSE; }
    HRESULT STDMETHODCALLTYPE CreateSwapChainForHwnd(IUnknown* d, HWND h, const DXGI_SWAP_CHAIN_DESC1* desc, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fs, IDXGIOutput* o, IDXGISwapChain1** out) override {
        if (!f2_) return E_NOTIMPL;
        DXGI_SWAP_CHAIN_DESC1 safeDesc = *desc;
        /* Strip Win10-only DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING (0x800) on Win7/8.1 */
        safeDesc.Flags &= ~0x800u;
        HRESULT hr = f2_->CreateSwapChainForHwnd(d, h, &safeDesc, fs, o, out);
        /* Win8.1 doesn't support DXGI_SWAP_EFFECT_FLIP_DISCARD (4); retry with FLIP_SEQUENTIAL (3) -> DISCARD (0) */
        if (FAILED(hr) && safeDesc.SwapEffect == DXGI_SWAP_EFFECT_FLIP_DISCARD) {
            safeDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            hr = f2_->CreateSwapChainForHwnd(d, h, &safeDesc, fs, o, out);
            if (FAILED(hr)) {
                safeDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
                hr = f2_->CreateSwapChainForHwnd(d, h, &safeDesc, fs, o, out);
            }
        }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE CreateSwapChainForCoreWindow(IUnknown* d, IUnknown* w, const DXGI_SWAP_CHAIN_DESC1* desc, IDXGIOutput* o, IDXGISwapChain1** out) override {
        return f2_ ? f2_->CreateSwapChainForCoreWindow(d, w, desc, o, out) : E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE GetSharedResourceAdapterLuid(HANDLE h, LUID* l) override {
        return f2_ ? f2_->GetSharedResourceAdapterLuid(h, l) : E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE RegisterStereoStatusWindow(HWND h, UINT m, DWORD* c) override { return f2_ ? f2_->RegisterStereoStatusWindow(h, m, c) : S_OK; }
    HRESULT STDMETHODCALLTYPE RegisterStereoStatusEvent(HANDLE h, DWORD* c) override { return f2_ ? f2_->RegisterStereoStatusEvent(h, c) : S_OK; }
    void    STDMETHODCALLTYPE UnregisterStereoStatus(DWORD c) override { if (f2_) f2_->UnregisterStereoStatus(c); }
    HRESULT STDMETHODCALLTYPE RegisterOcclusionStatusWindow(HWND h, UINT m, DWORD* c) override { return f2_ ? f2_->RegisterOcclusionStatusWindow(h, m, c) : S_OK; }
    HRESULT STDMETHODCALLTYPE RegisterOcclusionStatusEvent(HANDLE h, DWORD* c) override { return f2_ ? f2_->RegisterOcclusionStatusEvent(h, c) : S_OK; }
    void    STDMETHODCALLTYPE UnregisterOcclusionStatus(DWORD c) override { if (f2_) f2_->UnregisterOcclusionStatus(c); }
    HRESULT STDMETHODCALLTYPE CreateSwapChainForComposition(IUnknown* d, const DXGI_SWAP_CHAIN_DESC1* desc, IDXGIOutput* o, IDXGISwapChain1** out) override {
        return f2_ ? f2_->CreateSwapChainForComposition(d, desc, o, out) : E_NOTIMPL;
    }

    /* IDXGIFactory3 */
    UINT STDMETHODCALLTYPE GetCreationFlags() override { return creationFlags_; }

    /* IDXGIFactory4 */
    HRESULT STDMETHODCALLTYPE EnumAdapterByLuid(LUID adapterLuid, REFIID riid, void** ppvAdapter) override {
        if (!ppvAdapter) return E_POINTER;
        *ppvAdapter = nullptr;
        for (UINT i = 0; i < 32; ++i) {
            IDXGIAdapter1* ad = nullptr;
            if (f1_->EnumAdapters1(i, &ad) == DXGI_ERROR_NOT_FOUND) break;
            DXGI_ADAPTER_DESC1 desc = {};
            ad->GetDesc1(&desc);
            if (desc.AdapterLuid.LowPart == adapterLuid.LowPart &&
                desc.AdapterLuid.HighPart == adapterLuid.HighPart) {
                HRESULT hr = WrapAdapter(ad, riid, ppvAdapter);
                ad->Release();
                return hr;
            }
            ad->Release();
        }
        return DXGI_ERROR_NOT_FOUND;
    }

    HRESULT STDMETHODCALLTYPE EnumWarpAdapter(REFIID riid, void** ppvAdapter) override {
        if (!ppvAdapter) return E_POINTER;
        *ppvAdapter = nullptr;
        IDXGIAdapter1* fallback = nullptr;
        for (UINT i = 0; i < 32; ++i) {
            IDXGIAdapter1* ad = nullptr;
            if (f1_->EnumAdapters1(i, &ad) == DXGI_ERROR_NOT_FOUND) break;
            DXGI_ADAPTER_DESC1 desc = {};
            ad->GetDesc1(&desc);
            if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) || desc.VendorId == 0x1414) {
                HRESULT hr = WrapAdapter(ad, riid, ppvAdapter);
                ad->Release();
                if (fallback) fallback->Release();
                return hr;
            }
            if (!fallback) { fallback = ad; fallback->AddRef(); }
            ad->Release();
        }
        if (fallback) {
            HRESULT hr = WrapAdapter(fallback, riid, ppvAdapter);
            fallback->Release();
            return hr;
        }
        return DXGI_ERROR_NOT_FOUND;
    }

    /* IDXGIFactory5 */
    HRESULT STDMETHODCALLTYPE CheckFeatureSupport(DXGI_FEATURE feature, void* data, UINT dataSize) override {
        if (!data) return E_POINTER;
        if (feature == DXGI_FEATURE_PRESENT_ALLOW_TEARING && dataSize >= sizeof(BOOL)) {
            *reinterpret_cast<BOOL*>(data) = FALSE;
            return S_OK;
        }
        return E_INVALIDARG;
    }

    /* IDXGIFactory6 */
    HRESULT STDMETHODCALLTYPE EnumAdapterByGpuPreference(UINT adapterIdx, DXGI_GPU_PREFERENCE pref, REFIID riid, void** ppvAdapter) override {
        if (!ppvAdapter) return E_POINTER;
        *ppvAdapter = nullptr;
        struct Entry { IDXGIAdapter1* ad; SIZE_T vram; bool isSw; };
        std::vector<Entry> list;
        for (UINT i = 0; i < 32; ++i) {
            IDXGIAdapter1* ad = nullptr;
            if (f1_->EnumAdapters1(i, &ad) == DXGI_ERROR_NOT_FOUND) break;
            DXGI_ADAPTER_DESC1 desc = {};
            ad->GetDesc1(&desc);
            bool sw = ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0) || (desc.VendorId == 0x1414);
            list.push_back({ ad, desc.DedicatedVideoMemory, sw });
        }
        if (pref == DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE) {
            std::stable_sort(list.begin(), list.end(), [](const Entry& a, const Entry& b) {
                if (a.isSw != b.isSw) return !a.isSw;
                return a.vram > b.vram;
            });
        } else if (pref == DXGI_GPU_PREFERENCE_MINIMUM_POWER) {
            std::stable_sort(list.begin(), list.end(), [](const Entry& a, const Entry& b) {
                if (a.isSw != b.isSw) return !a.isSw;
                return a.vram < b.vram;
            });
        }
        HRESULT hr = DXGI_ERROR_NOT_FOUND;
        if (adapterIdx < list.size()) {
            hr = WrapAdapter(list[adapterIdx].ad, riid, ppvAdapter);
        }
        for (auto& e : list) e.ad->Release();
        return hr;
    }

    /* IDXGIFactory7 */
    HRESULT STDMETHODCALLTYPE RegisterAdaptersChangedEvent(HANDLE hEvent, DWORD* pdwCookie) override {
        (void)hEvent;
        if (pdwCookie) *pdwCookie = 7;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE UnregisterAdaptersChangedEvent(DWORD dwCookie) override {
        (void)dwCookie;
        return S_OK;
    }
};

extern "C" HRESULT WINAPI WbCreateDXGIFactory1(REFIID riid, void** ppFactory) {
    if (!ppFactory) return E_POINTER;
    *ppFactory = nullptr;

    typedef HRESULT (WINAPI *PFN_CreateDXGIFactory1)(REFIID, void**);
    HMODULE hDxgi = LoadLibraryW(L"dxgi.dll");
    auto pOrig1 = hDxgi ? reinterpret_cast<PFN_CreateDXGIFactory1>(GetProcAddress(hDxgi, "CreateDXGIFactory1")) : nullptr;
    if (!pOrig1) return E_NOTIMPL;

    /* Try native first (succeeds natively on Win10/11 AND whenever DXVK dxgi.dll is deployed!) */
    HRESULT hr = pOrig1(riid, ppFactory);
    if (SUCCEEDED(hr)) return hr;

    /* Fallback on Win7/8.1: create native IDXGIFactory2/1 and wrap in IDXGIFactory6 proxy */
    IDXGIFactory1* base = nullptr;
    hr = pOrig1(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&base));
    if (FAILED(hr)) hr = pOrig1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&base));
    if (FAILED(hr) || !base) return hr;

    auto* proxy = new WbDXGIFactoryProxy(base, 0);
    base->Release();
    hr = proxy->QueryInterface(riid, ppFactory);
    proxy->Release();
    return hr;
}

extern "C" HRESULT WINAPI WbCreateDXGIFactory2(UINT Flags, REFIID riid, void** ppFactory) {
    if (!ppFactory) return E_POINTER;
    *ppFactory = nullptr;

    typedef HRESULT (WINAPI *PFN_CreateDXGIFactory2)(UINT, REFIID, void**);
    typedef HRESULT (WINAPI *PFN_CreateDXGIFactory1)(REFIID, void**);

    /* 1. Try loaded dxgi.dll (prefers DXVK's dxgi.dll if deployed in app directory!) */
    HMODULE hDxgi = LoadLibraryW(L"dxgi.dll");
    auto pOrig2 = hDxgi ? reinterpret_cast<PFN_CreateDXGIFactory2>(GetProcAddress(hDxgi, "CreateDXGIFactory2")) : nullptr;
    if (pOrig2) {
        HRESULT hr = pOrig2(Flags, riid, ppFactory);
        if (SUCCEEDED(hr)) return hr;
    }

    /* 2. Upgrade native IDXGIFactory2/1 via WbDXGIFactoryProxy (IDXGIFactory3..6) */
    IDXGIFactory1* base = nullptr;
    HRESULT hr = E_NOTIMPL;
    if (pOrig2) {
        hr = pOrig2(Flags, __uuidof(IDXGIFactory2), reinterpret_cast<void**>(&base));
    }
    if (FAILED(hr)) {
        auto pOrig1 = hDxgi ? reinterpret_cast<PFN_CreateDXGIFactory1>(GetProcAddress(hDxgi, "CreateDXGIFactory1")) : nullptr;
        if (pOrig1) {
            hr = pOrig1(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&base));
            if (FAILED(hr)) hr = pOrig1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&base));
        }
    }
    if (FAILED(hr) || !base) return hr;

    auto* proxy = new WbDXGIFactoryProxy(base, Flags);
    base->Release();
    hr = proxy->QueryInterface(riid, ppFactory);
    proxy->Release();
    return hr;
}
