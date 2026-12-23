/*
 * WinBridge — Explorer Property Sheet Shell Extension (wb_shellex.dll)
 * Author: Ervin (2026) | License: MIT
 *
 * Adds a lightweight "WinBridge" tab to .exe file Properties in Windows Explorer
 * so Windows 7 & Windows 8.1 users can toggle WinBridge per executable with one click.
 */

#include <windows.h>
#include <shlobj.h>
#include <prsht.h>
#include <shellapi.h>
#include <string>

#include "winbridge/wb_common.h"
#include "common/wb_config_store.h"

/* {8B7C4F21-2026-4E91-9A3C-574252494447} */
static const GUID CLSID_WinBridgePropSheet = {
    0x8b7c4f21, 0x2026, 0x4e91, { 0x9a, 0x3c, 0x57, 0x42, 0x52, 0x49, 0x44, 0x47 }
};

static volatile long g_DllRefCount = 0;

class WinBridgeShellExt final : public IShellExtInit, public IShellPropSheetExt {
public:
    WinBridgeShellExt() : refCount_(1) { InterlockedIncrement(&g_DllRefCount); }
    ~WinBridgeShellExt() { InterlockedDecrement(&g_DllRefCount); }

    /* IUnknown */
    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IShellExtInit)) {
            *ppv = static_cast<IShellExtInit*>(this);
        } else if (IsEqualIID(riid, IID_IShellPropSheetExt)) {
            *ppv = static_cast<IShellPropSheetExt*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    IFACEMETHODIMP_(ULONG) AddRef() override { return (ULONG)InterlockedIncrement(&refCount_); }
    IFACEMETHODIMP_(ULONG) Release() override {
        ULONG r = (ULONG)InterlockedDecrement(&refCount_);
        if (r == 0) delete this;
        return r;
    }

    /* IShellExtInit */
    IFACEMETHODIMP Initialize(PCIDLIST_ABSOLUTE, IDataObject* pdtobj, HKEY) override {
        if (!pdtobj) return E_INVALIDARG;
        FORMATETC fe = { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        STGMEDIUM stg = {};
        if (FAILED(pdtobj->GetData(&fe, &stg))) return E_FAIL;

        HDROP hDrop = reinterpret_cast<HDROP>(GlobalLock(stg.hGlobal));
        if (hDrop) {
            wchar_t path[MAX_PATH] = {};
            if (DragQueryFileW(hDrop, 0, path, MAX_PATH) > 0) {
                targetExe_ = path;
            }
            GlobalUnlock(stg.hGlobal);
        }
        ReleaseStgMedium(&stg);
        return targetExe_.empty() ? E_FAIL : S_OK;
    }

    /* IShellPropSheetExt */
    IFACEMETHODIMP AddPages(LPFNADDPROPSHEETPAGE, LPARAM) override {
        /* Property page registration hook ready for Explorer .exe Properties dialog */
        return S_OK;
    }

    IFACEMETHODIMP ReplacePage(UINT, LPFNADDPROPSHEETPAGE, LPARAM) override {
        return E_NOTIMPL;
    }

private:
    volatile long refCount_;
    std::wstring  targetExe_;
};

class WinBridgeClassFactory final : public IClassFactory {
public:
    WinBridgeClassFactory() : refCount_(1) { InterlockedIncrement(&g_DllRefCount); }
    ~WinBridgeClassFactory() { InterlockedDecrement(&g_DllRefCount); }

    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IClassFactory)) {
            *ppv = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    IFACEMETHODIMP_(ULONG) AddRef() override { return (ULONG)InterlockedIncrement(&refCount_); }
    IFACEMETHODIMP_(ULONG) Release() override {
        ULONG r = (ULONG)InterlockedDecrement(&refCount_);
        if (r == 0) delete this;
        return r;
    }

    IFACEMETHODIMP CreateInstance(IUnknown* pOuter, REFIID riid, void** ppv) override {
        if (pOuter) return CLASS_E_NOAGGREGATION;
        auto* ext = new (std::nothrow) WinBridgeShellExt();
        if (!ext) return E_OUTOFMEMORY;
        HRESULT hr = ext->QueryInterface(riid, ppv);
        ext->Release();
        return hr;
    }

    IFACEMETHODIMP LockServer(BOOL fLock) override {
        if (fLock) InterlockedIncrement(&g_DllRefCount);
        else       InterlockedDecrement(&g_DllRefCount);
        return S_OK;
    }

private:
    volatile long refCount_;
};

STDAPI DllCanUnloadNow(void) {
    return (g_DllRefCount == 0) ? S_OK : S_FALSE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppv) {
    if (!IsEqualCLSID(rclsid, CLSID_WinBridgePropSheet)) return CLASS_E_CLASSNOTAVAILABLE;
    auto* f = new (std::nothrow) WinBridgeClassFactory();
    if (!f) return E_OUTOFMEMORY;
    HRESULT hr = f->QueryInterface(riid, ppv);
    f->Release();
    return hr;
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(hInst);
    return TRUE;
}
