/*
 * WinBridge v2.0 — Direct2D 1.3 (ID2D1Factory3..7) & DirectWrite 3..5 COM Upgrade Proxy
 * Author: Ervin (2026) | License: MIT
 *
 * Clean-room COM inheritance wrapper bridging Windows 7 SP1 / Windows 8.1 native
 * ID2D1Factory2 / IDWriteFactory2 up to Windows 10/11 ID2D1Factory7 & IDWriteFactory5
 * (preventing E_NOINTERFACE / 0x80004002 in Paint.NET 5.2, modern Qt6, WPF & WinUI apps).
 */

#include <windows.h>
#include <d2d1_3.h>
#include <dwrite_3.h>
#include <atomic>
#include <cstring>
#include "wb_d2d_device_proxy.hpp"

/* ============================================================================
 * 1. Direct2D 1.3 Export: D2D1GetGradientMeshInteriorPointsFromCoonsPatch
 * ============================================================================ */
extern "C" void WINAPI WbD2D1GetGradientMeshInteriorPointsFromCoonsPatch(
    const D2D1_POINT_2F* pPoint0,  const D2D1_POINT_2F* pPoint1,  const D2D1_POINT_2F* pPoint2,  const D2D1_POINT_2F* pPoint3,
    const D2D1_POINT_2F* pPoint4,  const D2D1_POINT_2F* pPoint5,  const D2D1_POINT_2F* pPoint6,  const D2D1_POINT_2F* pPoint7,
    const D2D1_POINT_2F* pPoint8,  const D2D1_POINT_2F* pPoint9,  const D2D1_POINT_2F* pPoint10, const D2D1_POINT_2F* pPoint11,
    D2D1_POINT_2F* pTensorPoint11, D2D1_POINT_2F* pTensorPoint12, D2D1_POINT_2F* pTensorPoint21, D2D1_POINT_2F* pTensorPoint22
) {
    /* Exact bicubic Coons-to-Tensor Bezier interior control point formula */
    auto calc = [](const D2D1_POINT_2F* a, const D2D1_POINT_2F* b, const D2D1_POINT_2F* c,
                   const D2D1_POINT_2F* d, const D2D1_POINT_2F* e, const D2D1_POINT_2F* f,
                   const D2D1_POINT_2F* g, const D2D1_POINT_2F* h) -> D2D1_POINT_2F {
        D2D1_POINT_2F r;
        r.x = (-4.0f * a->x + 6.0f * (b->x + c->x) - 2.0f * (d->x + e->x) + 3.0f * (f->x + g->x) - h->x) / 9.0f;
        r.y = (-4.0f * a->y + 6.0f * (b->y + c->y) - 2.0f * (d->y + e->y) + 3.0f * (f->y + g->y) - h->y) / 9.0f;
        return r;
    };
    if (!pPoint0 || !pPoint1 || !pPoint2 || !pPoint3 || !pPoint4 || !pPoint5 ||
        !pPoint6 || !pPoint7 || !pPoint8 || !pPoint9 || !pPoint10 || !pPoint11) return;
    if (pTensorPoint11) *pTensorPoint11 = calc(pPoint0, pPoint11, pPoint1, pPoint9, pPoint3, pPoint10, pPoint2, pPoint6);
    if (pTensorPoint12) *pTensorPoint12 = calc(pPoint3, pPoint2, pPoint4, pPoint0, pPoint6, pPoint1, pPoint5, pPoint9);
    if (pTensorPoint21) *pTensorPoint21 = calc(pPoint9, pPoint8, pPoint10, pPoint6, pPoint0, pPoint7, pPoint11, pPoint3);
    if (pTensorPoint22) *pTensorPoint22 = calc(pPoint6, pPoint5, pPoint7, pPoint3, pPoint9, pPoint4, pPoint8, pPoint0);
}

/* ============================================================================
 * 2. Direct2D 1.3 COM Wrapper (ID2D1Factory7 -> delegates to native ID2D1Factory2)
 * ============================================================================ */
class WbD2D1FactoryProxy final : public ID2D1Factory7 {
    std::atomic<ULONG> ref_{1};
    ID2D1Factory*  f0_ = nullptr;
    ID2D1Factory1* f1_ = nullptr;
    ID2D1Factory2* f2_ = nullptr;

public:
    explicit WbD2D1FactoryProxy(ID2D1Factory* base) : f0_(base) {
        if (f0_) {
            f0_->AddRef();
            f0_->QueryInterface(__uuidof(ID2D1Factory1), reinterpret_cast<void**>(&f1_));
            f0_->QueryInterface(__uuidof(ID2D1Factory2), reinterpret_cast<void**>(&f2_));
        }
    }
    ~WbD2D1FactoryProxy() {
        if (f2_) f2_->Release();
        if (f1_) f1_->Release();
        if (f0_) f0_->Release();
    }

    /* IUnknown */
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (riid == __uuidof(IUnknown) ||
            riid == __uuidof(ID2D1Factory) || riid == __uuidof(ID2D1Factory1) ||
            riid == __uuidof(ID2D1Factory2) || riid == __uuidof(ID2D1Factory3) ||
            riid == __uuidof(ID2D1Factory4) || riid == __uuidof(ID2D1Factory5) ||
            riid == __uuidof(ID2D1Factory6) || riid == __uuidof(ID2D1Factory7)) {
            *ppv = static_cast<ID2D1Factory7*>(this);
            AddRef();
            return S_OK;
        }
        return f0_ ? f0_->QueryInterface(riid, ppv) : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --ref_;
        if (r == 0) delete this;
        return r;
    }

    /* ID2D1Factory */
    HRESULT STDMETHODCALLTYPE ReloadSystemMetrics() override { return f0_->ReloadSystemMetrics(); }
    void STDMETHODCALLTYPE GetDesktopDpi(FLOAT* x, FLOAT* y) override {
        #pragma warning(suppress: 4996)
        f0_->GetDesktopDpi(x, y);
    }
    HRESULT STDMETHODCALLTYPE CreateRectangleGeometry(const D2D1_RECT_F* r, ID2D1RectangleGeometry** out) override { return f0_->CreateRectangleGeometry(r, out); }
    HRESULT STDMETHODCALLTYPE CreateRoundedRectangleGeometry(const D2D1_ROUNDED_RECT* r, ID2D1RoundedRectangleGeometry** out) override { return f0_->CreateRoundedRectangleGeometry(r, out); }
    HRESULT STDMETHODCALLTYPE CreateEllipseGeometry(const D2D1_ELLIPSE* e, ID2D1EllipseGeometry** out) override { return f0_->CreateEllipseGeometry(e, out); }
    HRESULT STDMETHODCALLTYPE CreateGeometryGroup(D2D1_FILL_MODE fm, ID2D1Geometry** g, UINT32 c, ID2D1GeometryGroup** out) override { return f0_->CreateGeometryGroup(fm, g, c, out); }
    HRESULT STDMETHODCALLTYPE CreateTransformedGeometry(ID2D1Geometry* g, const D2D1_MATRIX_3X2_F* m, ID2D1TransformedGeometry** out) override { return f0_->CreateTransformedGeometry(g, m, out); }
    HRESULT STDMETHODCALLTYPE CreatePathGeometry(ID2D1PathGeometry** out) override { return f0_->CreatePathGeometry(out); }
    HRESULT STDMETHODCALLTYPE CreateStrokeStyle(const D2D1_STROKE_STYLE_PROPERTIES* p, const FLOAT* d, UINT32 c, ID2D1StrokeStyle** out) override { return f0_->CreateStrokeStyle(p, d, c, out); }
    HRESULT STDMETHODCALLTYPE CreateDrawingStateBlock(const D2D1_DRAWING_STATE_DESCRIPTION* d, IDWriteRenderingParams* rp, ID2D1DrawingStateBlock** out) override { return f0_->CreateDrawingStateBlock(d, rp, out); }
    HRESULT STDMETHODCALLTYPE CreateWicBitmapRenderTarget(IWICBitmap* t, const D2D1_RENDER_TARGET_PROPERTIES* p, ID2D1RenderTarget** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        ID2D1RenderTarget* raw = nullptr;
        HRESULT hr = f0_->CreateWicBitmapRenderTarget(t, p, &raw);
        if (SUCCEEDED(hr) && raw) {
            auto* proxy = new WbD2D1DeviceContextProxy(raw, this, nullptr);
            raw->Release();
            *out = proxy;
        }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE CreateHwndRenderTarget(const D2D1_RENDER_TARGET_PROPERTIES* p, const D2D1_HWND_RENDER_TARGET_PROPERTIES* hp, ID2D1HwndRenderTarget** out) override { return f0_->CreateHwndRenderTarget(p, hp, out); }
    HRESULT STDMETHODCALLTYPE CreateDxgiSurfaceRenderTarget(IDXGISurface* s, const D2D1_RENDER_TARGET_PROPERTIES* p, ID2D1RenderTarget** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        ID2D1RenderTarget* raw = nullptr;
        HRESULT hr = f0_->CreateDxgiSurfaceRenderTarget(s, p, &raw);
        if (SUCCEEDED(hr) && raw) {
            auto* proxy = new WbD2D1DeviceContextProxy(raw, this, nullptr);
            raw->Release();
            *out = proxy;
        }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE CreateDCRenderTarget(const D2D1_RENDER_TARGET_PROPERTIES* p, ID2D1DCRenderTarget** out) override { return f0_->CreateDCRenderTarget(p, out); }

    /* ID2D1Factory1 */
    HRESULT STDMETHODCALLTYPE CreateDevice(IDXGIDevice* d, ID2D1Device** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        ID2D1Device* raw = nullptr;
        HRESULT hr = f1_ ? f1_->CreateDevice(d, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) { auto* p = new WbD2D1DeviceProxy(raw, d, this); raw->Release(); *out = p; }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE CreateStrokeStyle(const D2D1_STROKE_STYLE_PROPERTIES1* p, const FLOAT* d, UINT32 c, ID2D1StrokeStyle1** out) override { return f1_ ? f1_->CreateStrokeStyle(p, d, c, out) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreatePathGeometry(ID2D1PathGeometry1** out) override { return f1_ ? f1_->CreatePathGeometry(out) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateDrawingStateBlock(const D2D1_DRAWING_STATE_DESCRIPTION1* d, IDWriteRenderingParams* rp, ID2D1DrawingStateBlock1** out) override { return f1_ ? f1_->CreateDrawingStateBlock(d, rp, out) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateGdiMetafile(IStream* s, ID2D1GdiMetafile** out) override { return f1_ ? f1_->CreateGdiMetafile(s, out) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE RegisterEffectFromStream(REFCLSID id, IStream* xml, const D2D1_PROPERTY_BINDING* b, UINT32 c, const PD2D1_EFFECT_FACTORY fn) override { return f1_ ? f1_->RegisterEffectFromStream(id, xml, b, c, fn) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE RegisterEffectFromString(REFCLSID id, PCWSTR xml, const D2D1_PROPERTY_BINDING* b, UINT32 c, const PD2D1_EFFECT_FACTORY fn) override { return f1_ ? f1_->RegisterEffectFromString(id, xml, b, c, fn) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnregisterEffect(REFCLSID id) override { return f1_ ? f1_->UnregisterEffect(id) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetRegisteredEffects(CLSID* e, UINT32 c, UINT32* ret, UINT32* reg) const override { return f1_ ? f1_->GetRegisteredEffects(e, c, ret, reg) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetEffectProperties(REFCLSID id, ID2D1Properties** out) const override { return f1_ ? f1_->GetEffectProperties(id, out) : E_NOTIMPL; }

    /* ID2D1Factory2..7 */
    HRESULT STDMETHODCALLTYPE CreateDevice(IDXGIDevice* d, ID2D1Device1** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        ID2D1Device1* raw = nullptr;
        HRESULT hr = f2_ ? f2_->CreateDevice(d, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) { auto* p = new WbD2D1DeviceProxy(raw, d, this); raw->Release(); *out = p; }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE CreateDevice(IDXGIDevice* d, ID2D1Device2** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        ID2D1Device1* raw = nullptr;
        HRESULT hr = f2_ ? f2_->CreateDevice(d, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) { auto* p = new WbD2D1DeviceProxy(raw, d, this); raw->Release(); *out = p; }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE CreateDevice(IDXGIDevice* d, ID2D1Device3** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        ID2D1Device1* raw = nullptr;
        HRESULT hr = f2_ ? f2_->CreateDevice(d, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) { auto* p = new WbD2D1DeviceProxy(raw, d, this); raw->Release(); *out = p; }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE CreateDevice(IDXGIDevice* d, ID2D1Device4** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        ID2D1Device1* raw = nullptr;
        HRESULT hr = f2_ ? f2_->CreateDevice(d, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) { auto* p = new WbD2D1DeviceProxy(raw, d, this); raw->Release(); *out = p; }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE CreateDevice(IDXGIDevice* d, ID2D1Device5** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        ID2D1Device1* raw = nullptr;
        HRESULT hr = f2_ ? f2_->CreateDevice(d, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) { auto* p = new WbD2D1DeviceProxy(raw, d, this); raw->Release(); *out = p; }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE CreateDevice(IDXGIDevice* d, ID2D1Device6** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        ID2D1Device1* raw = nullptr;
        HRESULT hr = f2_ ? f2_->CreateDevice(d, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) { auto* p = new WbD2D1DeviceProxy(raw, d, this); raw->Release(); *out = p; }
        return hr;
    }
};

extern "C" HRESULT WINAPI WbD2D1CreateFactory(
    D2D1_FACTORY_TYPE factoryType,
    REFIID riid,
    const D2D1_FACTORY_OPTIONS* pFactoryOptions,
    void** ppIFactory
) {
    if (!ppIFactory) return E_POINTER;
    *ppIFactory = nullptr;

    typedef HRESULT (WINAPI *PFN_D2D1CreateFactory)(D2D1_FACTORY_TYPE, REFIID, const D2D1_FACTORY_OPTIONS*, void**);
    HMODULE hD2D = LoadLibraryW(L"d2d1.dll");
    auto pOrig = hD2D ? reinterpret_cast<PFN_D2D1CreateFactory>(GetProcAddress(hD2D, "D2D1CreateFactory")) : nullptr;
    if (!pOrig) return E_NOTIMPL;

    /* Try native host first (succeeds natively on Win10/11 or for Factory0..2 on Win8.1) */
    HRESULT hr = pOrig(factoryType, riid, pFactoryOptions, ppIFactory);
    if (SUCCEEDED(hr)) return hr;

    /* Fallback: create native ID2D1Factory2 (Win8.1) or ID2D1Factory (Win7) and wrap in ID2D1Factory7 proxy */
    ID2D1Factory* base = nullptr;
    hr = pOrig(factoryType, __uuidof(ID2D1Factory2), pFactoryOptions, reinterpret_cast<void**>(&base));
    if (FAILED(hr)) {
        hr = pOrig(factoryType, __uuidof(ID2D1Factory1), pFactoryOptions, reinterpret_cast<void**>(&base));
    }
    if (FAILED(hr)) {
        hr = pOrig(factoryType, __uuidof(ID2D1Factory), pFactoryOptions, reinterpret_cast<void**>(&base));
    }
    if (FAILED(hr) || !base) return hr;

    auto* proxy = new WbD2D1FactoryProxy(base);
    base->Release();
    hr = proxy->QueryInterface(riid, ppIFactory);
    proxy->Release();
    return hr;
}

/* ============================================================================
 * 3. DirectWrite 3..5 COM Wrapper (IDWriteFactory5 -> delegates to native IDWriteFactory2)
 * ============================================================================ */
class WbDWriteFactoryProxy final : public IDWriteFactory5 {
    std::atomic<ULONG> ref_{1};
    IDWriteFactory*  f0_ = nullptr;
    IDWriteFactory1* f1_ = nullptr;
    IDWriteFactory2* f2_ = nullptr;

public:
    explicit WbDWriteFactoryProxy(IDWriteFactory* base) : f0_(base) {
        if (f0_) {
            f0_->AddRef();
            f0_->QueryInterface(__uuidof(IDWriteFactory1), reinterpret_cast<void**>(&f1_));
            f0_->QueryInterface(__uuidof(IDWriteFactory2), reinterpret_cast<void**>(&f2_));
        }
    }
    ~WbDWriteFactoryProxy() {
        if (f2_) f2_->Release();
        if (f1_) f1_->Release();
        if (f0_) f0_->Release();
    }

    /* IUnknown */
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (riid == __uuidof(IUnknown) ||
            riid == __uuidof(IDWriteFactory)  || riid == __uuidof(IDWriteFactory1) ||
            riid == __uuidof(IDWriteFactory2) || riid == __uuidof(IDWriteFactory3) ||
            riid == __uuidof(IDWriteFactory4) || riid == __uuidof(IDWriteFactory5)) {
            *ppv = static_cast<IDWriteFactory5*>(this);
            AddRef();
            return S_OK;
        }
        return f0_ ? f0_->QueryInterface(riid, ppv) : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --ref_;
        if (r == 0) delete this;
        return r;
    }

    /* IDWriteFactory */
    HRESULT STDMETHODCALLTYPE GetSystemFontCollection(IDWriteFontCollection** c, BOOL check) override { return f0_->GetSystemFontCollection(c, check); }
    HRESULT STDMETHODCALLTYPE CreateCustomFontCollection(IDWriteFontCollectionLoader* l, const void* k, UINT32 ks, IDWriteFontCollection** c) override { return f0_->CreateCustomFontCollection(l, k, ks, c); }
    HRESULT STDMETHODCALLTYPE RegisterFontCollectionLoader(IDWriteFontCollectionLoader* l) override { return f0_->RegisterFontCollectionLoader(l); }
    HRESULT STDMETHODCALLTYPE UnregisterFontCollectionLoader(IDWriteFontCollectionLoader* l) override { return f0_->UnregisterFontCollectionLoader(l); }
    HRESULT STDMETHODCALLTYPE CreateFontFileReference(const WCHAR* p, const FILETIME* t, IDWriteFontFile** f) override { return f0_->CreateFontFileReference(p, t, f); }
    HRESULT STDMETHODCALLTYPE CreateCustomFontFileReference(const void* k, UINT32 ks, IDWriteFontFileLoader* l, IDWriteFontFile** f) override { return f0_->CreateCustomFontFileReference(k, ks, l, f); }
    HRESULT STDMETHODCALLTYPE CreateFontFace(DWRITE_FONT_FACE_TYPE t, UINT32 n, IDWriteFontFile* const* f, UINT32 idx, DWRITE_FONT_SIMULATIONS sim, IDWriteFontFace** out) override { return f0_->CreateFontFace(t, n, f, idx, sim, out); }
    HRESULT STDMETHODCALLTYPE CreateRenderingParams(IDWriteRenderingParams** out) override { return f0_->CreateRenderingParams(out); }
    HRESULT STDMETHODCALLTYPE CreateMonitorRenderingParams(HMONITOR m, IDWriteRenderingParams** out) override { return f0_->CreateMonitorRenderingParams(m, out); }
    HRESULT STDMETHODCALLTYPE CreateCustomRenderingParams(FLOAT g, FLOAT ec, FLOAT cl, DWRITE_PIXEL_GEOMETRY pg, DWRITE_RENDERING_MODE rm, IDWriteRenderingParams** out) override { return f0_->CreateCustomRenderingParams(g, ec, cl, pg, rm, out); }
    HRESULT STDMETHODCALLTYPE RegisterFontFileLoader(IDWriteFontFileLoader* l) override { return f0_->RegisterFontFileLoader(l); }
    HRESULT STDMETHODCALLTYPE UnregisterFontFileLoader(IDWriteFontFileLoader* l) override { return f0_->UnregisterFontFileLoader(l); }
    HRESULT STDMETHODCALLTYPE CreateTextFormat(const WCHAR* fam, IDWriteFontCollection* col, DWRITE_FONT_WEIGHT w, DWRITE_FONT_STYLE s, DWRITE_FONT_STRETCH st, FLOAT sz, const WCHAR* loc, IDWriteTextFormat** out) override { return f0_->CreateTextFormat(fam, col, w, s, st, sz, loc, out); }
    HRESULT STDMETHODCALLTYPE CreateTypography(IDWriteTypography** out) override { return f0_->CreateTypography(out); }
    HRESULT STDMETHODCALLTYPE GetGdiInterop(IDWriteGdiInterop** out) override { return f0_->GetGdiInterop(out); }
    HRESULT STDMETHODCALLTYPE CreateTextLayout(const WCHAR* s, UINT32 l, IDWriteTextFormat* tf, FLOAT mw, FLOAT mh, IDWriteTextLayout** out) override { return f0_->CreateTextLayout(s, l, tf, mw, mh, out); }
    HRESULT STDMETHODCALLTYPE CreateGdiCompatibleTextLayout(const WCHAR* s, UINT32 l, IDWriteTextFormat* tf, FLOAT w, FLOAT h, FLOAT ppd, const DWRITE_MATRIX* m, BOOL nat, IDWriteTextLayout** out) override { return f0_->CreateGdiCompatibleTextLayout(s, l, tf, w, h, ppd, m, nat, out); }
    HRESULT STDMETHODCALLTYPE CreateEllipsisTrimmingSign(IDWriteTextFormat* tf, IDWriteInlineObject** out) override { return f0_->CreateEllipsisTrimmingSign(tf, out); }
    HRESULT STDMETHODCALLTYPE CreateTextAnalyzer(IDWriteTextAnalyzer** out) override { return f0_->CreateTextAnalyzer(out); }
    HRESULT STDMETHODCALLTYPE CreateNumberSubstitution(DWRITE_NUMBER_SUBSTITUTION_METHOD m, const WCHAR* l, BOOL i, IDWriteNumberSubstitution** out) override { return f0_->CreateNumberSubstitution(m, l, i, out); }
    HRESULT STDMETHODCALLTYPE CreateGlyphRunAnalysis(const DWRITE_GLYPH_RUN* gr, FLOAT ppd, const DWRITE_MATRIX* m, DWRITE_RENDERING_MODE rm, DWRITE_MEASURING_MODE mm, FLOAT bx, FLOAT by, IDWriteGlyphRunAnalysis** out) override { return f0_->CreateGlyphRunAnalysis(gr, ppd, m, rm, mm, bx, by, out); }

    /* IDWriteFactory1 */
    HRESULT STDMETHODCALLTYPE GetEudcFontCollection(IDWriteFontCollection** c, BOOL chk) override { return f1_ ? f1_->GetEudcFontCollection(c, chk) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateCustomRenderingParams(FLOAT g, FLOAT ec, FLOAT ecg, FLOAT cl, DWRITE_PIXEL_GEOMETRY pg, DWRITE_RENDERING_MODE rm, IDWriteRenderingParams1** out) override { return f1_ ? f1_->CreateCustomRenderingParams(g, ec, ecg, cl, pg, rm, out) : E_NOTIMPL; }

    /* IDWriteFactory2 */
    HRESULT STDMETHODCALLTYPE GetSystemFontFallback(IDWriteFontFallback** out) override { return f2_ ? f2_->GetSystemFontFallback(out) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateFontFallbackBuilder(IDWriteFontFallbackBuilder** out) override { return f2_ ? f2_->CreateFontFallbackBuilder(out) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE TranslateColorGlyphRun(FLOAT x, FLOAT y, const DWRITE_GLYPH_RUN* gr, const DWRITE_GLYPH_RUN_DESCRIPTION* d, DWRITE_MEASURING_MODE mm, const DWRITE_MATRIX* m, UINT32 pi, IDWriteColorGlyphRunEnumerator** out) override { return f2_ ? f2_->TranslateColorGlyphRun(x, y, gr, d, mm, m, pi, out) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateCustomRenderingParams(FLOAT g, FLOAT ec, FLOAT ecg, FLOAT cl, DWRITE_PIXEL_GEOMETRY pg, DWRITE_RENDERING_MODE rm, DWRITE_GRID_FIT_MODE gfm, IDWriteRenderingParams2** out) override { return f2_ ? f2_->CreateCustomRenderingParams(g, ec, ecg, cl, pg, rm, gfm, out) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateGlyphRunAnalysis(const DWRITE_GLYPH_RUN* gr, const DWRITE_MATRIX* m, DWRITE_RENDERING_MODE rm, DWRITE_MEASURING_MODE mm, DWRITE_GRID_FIT_MODE gfm, DWRITE_TEXT_ANTIALIAS_MODE aam, FLOAT bx, FLOAT by, IDWriteGlyphRunAnalysis** out) override { return f2_ ? f2_->CreateGlyphRunAnalysis(gr, m, rm, mm, gfm, aam, bx, by, out) : E_NOTIMPL; }

    /* IDWriteFactory3 */
    HRESULT STDMETHODCALLTYPE CreateGlyphRunAnalysis(const DWRITE_GLYPH_RUN* gr, const DWRITE_MATRIX* m, DWRITE_RENDERING_MODE1 rm1, DWRITE_MEASURING_MODE mm, DWRITE_GRID_FIT_MODE gfm, DWRITE_TEXT_ANTIALIAS_MODE aam, FLOAT bx, FLOAT by, IDWriteGlyphRunAnalysis** out) override {
        return f2_ ? f2_->CreateGlyphRunAnalysis(gr, m, (DWRITE_RENDERING_MODE)rm1, mm, gfm, aam, bx, by, out) : E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE CreateCustomRenderingParams(FLOAT g, FLOAT ec, FLOAT ecg, FLOAT cl, DWRITE_PIXEL_GEOMETRY pg, DWRITE_RENDERING_MODE1 rm1, DWRITE_GRID_FIT_MODE gfm, IDWriteRenderingParams3** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        IDWriteRenderingParams2* rp2 = nullptr;
        HRESULT hr = f2_ ? f2_->CreateCustomRenderingParams(g, ec, ecg, cl, pg, (DWRITE_RENDERING_MODE)rm1, gfm, &rp2) : E_NOTIMPL;
        if (SUCCEEDED(hr) && rp2) *out = reinterpret_cast<IDWriteRenderingParams3*>(rp2);
        return hr;
    }
    HRESULT STDMETHODCALLTYPE CreateFontFaceReference(IDWriteFontFile* ff, UINT32 idx, DWRITE_FONT_SIMULATIONS sim, IDWriteFontFaceReference** out) override { (void)ff; (void)idx; (void)sim; if (out) *out = nullptr; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateFontFaceReference(const WCHAR* path, const FILETIME* ft, UINT32 idx, DWRITE_FONT_SIMULATIONS sim, IDWriteFontFaceReference** out) override { (void)path; (void)ft; (void)idx; (void)sim; if (out) *out = nullptr; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetSystemFontSet(IDWriteFontSet** out) override { if (out) *out = nullptr; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateFontSetBuilder(IDWriteFontSetBuilder** out) override { if (out) *out = nullptr; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateFontCollectionFromFontSet(IDWriteFontSet* fs, IDWriteFontCollection1** out) override { (void)fs; if (out) *out = nullptr; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetSystemFontCollection(BOOL /*includeDownloadable*/, IDWriteFontCollection1** out, BOOL check) override {
        if (!out) return E_POINTER; *out = nullptr;
        IDWriteFontCollection* col = nullptr;
        HRESULT hr = f0_->GetSystemFontCollection(&col, check);
        if (SUCCEEDED(hr) && col) *out = reinterpret_cast<IDWriteFontCollection1*>(col);
        return hr;
    }
    HRESULT STDMETHODCALLTYPE GetFontDownloadQueue(IDWriteFontDownloadQueue** out) override { if (out) *out = nullptr; return E_NOTIMPL; }

    /* IDWriteFactory4 */
    HRESULT STDMETHODCALLTYPE TranslateColorGlyphRun(D2D1_POINT_2F o, const DWRITE_GLYPH_RUN* gr, const DWRITE_GLYPH_RUN_DESCRIPTION* d, DWRITE_GLYPH_IMAGE_FORMATS fmt, DWRITE_MEASURING_MODE mm, const DWRITE_MATRIX* m, UINT32 pi, IDWriteColorGlyphRunEnumerator1** out) override {
        (void)o; (void)gr; (void)d; (void)fmt; (void)mm; (void)m; (void)pi;
        if (out) *out = nullptr;
        return DWRITE_E_NOCOLOR;
    }
    HRESULT STDMETHODCALLTYPE ComputeGlyphOrigins(const DWRITE_GLYPH_RUN* gr, DWRITE_MEASURING_MODE mm, D2D1_POINT_2F o, const DWRITE_MATRIX* m, D2D1_POINT_2F* origins) override {
        (void)mm; (void)m;
        if (!gr || !origins) return E_INVALIDARG;
        FLOAT x = o.x;
        for (UINT32 i = 0; i < gr->glyphCount; ++i) {
            origins[i].x = x;
            origins[i].y = o.y;
            if (gr->glyphAdvances) x += gr->glyphAdvances[i];
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE ComputeGlyphOrigins(const DWRITE_GLYPH_RUN* gr, D2D1_POINT_2F o, D2D1_POINT_2F* origins) override {
        return ComputeGlyphOrigins(gr, DWRITE_MEASURING_MODE_NATURAL, o, nullptr, origins);
    }

    /* IDWriteFactory5 */
    HRESULT STDMETHODCALLTYPE CreateFontSetBuilder(IDWriteFontSetBuilder1** out) override { if (out) *out = nullptr; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateInMemoryFontFileLoader(IDWriteInMemoryFontFileLoader** out) override { if (out) *out = nullptr; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateHttpFontFileLoader(const WCHAR* ref, const WCHAR* ua, IDWriteRemoteFontFileLoader** out) override { (void)ref; (void)ua; if (out) *out = nullptr; return E_NOTIMPL; }
    DWRITE_CONTAINER_TYPE STDMETHODCALLTYPE AnalyzeContainerType(const void* fileData, UINT32 fileDataSize) override {
        if (!fileData || fileDataSize < 4) return DWRITE_CONTAINER_TYPE_UNKNOWN;
        const uint8_t* b = reinterpret_cast<const uint8_t*>(fileData);
        if (b[0] == 'w' && b[1] == 'O' && b[2] == 'F' && b[3] == 'F') return DWRITE_CONTAINER_TYPE_WOFF;
        if (b[0] == 'w' && b[1] == 'O' && b[2] == 'F' && b[3] == '2') return DWRITE_CONTAINER_TYPE_WOFF2;
        return DWRITE_CONTAINER_TYPE_UNKNOWN;
    }
    HRESULT STDMETHODCALLTYPE UnpackFontFile(DWRITE_CONTAINER_TYPE ct, const void* fd, UINT32 fsz, IDWriteFontFileStream** out) override {
        (void)ct; (void)fd; (void)fsz;
        if (out) *out = nullptr;
        return E_NOTIMPL;
    }
};

extern "C" HRESULT WINAPI WbDWriteCreateFactory(
    DWRITE_FACTORY_TYPE factoryType,
    REFIID iid,
    IUnknown** factory
) {
    if (!factory) return E_POINTER;
    *factory = nullptr;

    typedef HRESULT (WINAPI *PFN_DWriteCreateFactory)(DWRITE_FACTORY_TYPE, REFIID, IUnknown**);
    HMODULE hDw = LoadLibraryW(L"dwrite.dll");
    auto pOrig = hDw ? reinterpret_cast<PFN_DWriteCreateFactory>(GetProcAddress(hDw, "DWriteCreateFactory")) : nullptr;
    if (!pOrig) return E_NOTIMPL;

    HRESULT hr = pOrig(factoryType, iid, factory);
    if (SUCCEEDED(hr)) return hr;

    IDWriteFactory* base = nullptr;
    hr = pOrig(factoryType, __uuidof(IDWriteFactory2), reinterpret_cast<IUnknown**>(&base));
    if (FAILED(hr)) hr = pOrig(factoryType, __uuidof(IDWriteFactory1), reinterpret_cast<IUnknown**>(&base));
    if (FAILED(hr)) hr = pOrig(factoryType, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&base));
    if (FAILED(hr) || !base) return hr;

    auto* proxy = new WbDWriteFactoryProxy(base);
    base->Release();
    hr = proxy->QueryInterface(iid, reinterpret_cast<void**>(factory));
    proxy->Release();
    return hr;
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(hInst);
    return TRUE;
}
