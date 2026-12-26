/* Auto-generated exact COM vtable delegation for ID2D1DeviceContext6 & ID2D1Device6 */
#pragma once
#include <d2d1_3.h>
#include <atomic>
#include <cstring>

class WbD2D1FactoryProxy;
class WbD2D1DeviceProxy;
static ID2D1Device* WbWrapD2D1Device(ID2D1Device* raw, ID2D1Factory* wFac);

class WbD2D1ColorContextProxy final : public ID2D1ColorContext1 {
    std::atomic<ULONG> ref_{1};
    ID2D1ColorContext* cc_ = nullptr;
    ID2D1Factory*      wrappedFactory_ = nullptr;
    D2D1_COLOR_CONTEXT_TYPE ccType_ = D2D1_COLOR_CONTEXT_TYPE_ICC;
    DXGI_COLOR_SPACE_TYPE   dxgiSpace_ = DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
    D2D1_SIMPLE_COLOR_PROFILE simpleProf_ = {};
public:
    WbD2D1ColorContextProxy(ID2D1ColorContext* base, ID2D1Factory* wFac,
                            D2D1_COLOR_CONTEXT_TYPE t = D2D1_COLOR_CONTEXT_TYPE_ICC,
                            DXGI_COLOR_SPACE_TYPE dx = DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709)
        : cc_(base), wrappedFactory_(wFac), ccType_(t), dxgiSpace_(dx) {
        if (cc_) cc_->AddRef();
        if (wrappedFactory_) wrappedFactory_->AddRef();
        simpleProf_.redPrimary   = { 0.64f, 0.33f };
        simpleProf_.greenPrimary = { 0.30f, 0.60f };
        simpleProf_.bluePrimary  = { 0.15f, 0.06f };
        simpleProf_.whitePointXZ = { 0.3127f, 0.3290f };
        simpleProf_.gamma        = D2D1_GAMMA1_G22;
    }
    ~WbD2D1ColorContextProxy() {
        if (wrappedFactory_) wrappedFactory_->Release();
        if (cc_) cc_->Release();
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER; *ppv = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(ID2D1Resource) ||
            riid == __uuidof(ID2D1ColorContext) || riid == __uuidof(ID2D1ColorContext1)) {
            *ppv = static_cast<ID2D1ColorContext1*>(this); AddRef(); return S_OK;
        }
        return cc_ ? cc_->QueryInterface(riid, ppv) : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref_; if (r == 0) delete this; return r; }
    void STDMETHODCALLTYPE GetFactory(ID2D1Factory** f) const override {
        if (!f) return;
        if (wrappedFactory_) { wrappedFactory_->AddRef(); *f = wrappedFactory_; return; }
        if (cc_) cc_->GetFactory(f); else *f = nullptr;
    }
    D2D1_COLOR_SPACE STDMETHODCALLTYPE GetColorSpace() const override { return cc_ ? cc_->GetColorSpace() : D2D1_COLOR_SPACE_SRGB; }
    UINT32 STDMETHODCALLTYPE GetProfileSize() const override { return cc_ ? cc_->GetProfileSize() : 0; }
    HRESULT STDMETHODCALLTYPE GetProfile(BYTE* p, UINT32 sz) const override { return cc_ ? cc_->GetProfile(p, sz) : E_NOTIMPL; }
    D2D1_COLOR_CONTEXT_TYPE STDMETHODCALLTYPE GetColorContextType() const override { return ccType_; }
    DXGI_COLOR_SPACE_TYPE STDMETHODCALLTYPE GetDXGIColorSpace() const override { return dxgiSpace_; }
    HRESULT STDMETHODCALLTYPE GetSimpleColorProfile(D2D1_SIMPLE_COLOR_PROFILE* sp) const override {
        if (!sp) return E_POINTER;
        *sp = simpleProf_;
        return S_OK;
    }
};

class WbD2D1DeviceContextProxy final : public ID2D1DeviceContext6 {
    std::atomic<ULONG> ref_{1};
    ID2D1RenderTarget*   rt_  = nullptr;
    ID2D1DeviceContext*  dc0_ = nullptr;
    ID2D1DeviceContext1* dc1_ = nullptr;
    ID2D1DeviceContext2* dc2_ = nullptr;
    ID2D1Factory*        wrappedFactory_ = nullptr;
    ID2D1Device*         wrappedDevice_  = nullptr;
public:
    WbD2D1DeviceContextProxy(ID2D1RenderTarget* base, ID2D1Factory* wFac = nullptr, ID2D1Device* wDev = nullptr)
        : rt_(base), wrappedFactory_(wFac), wrappedDevice_(wDev) {
        if (rt_) {
            rt_->AddRef();
            rt_->QueryInterface(__uuidof(ID2D1DeviceContext),  reinterpret_cast<void**>(&dc0_));
            rt_->QueryInterface(__uuidof(ID2D1DeviceContext1), reinterpret_cast<void**>(&dc1_));
            rt_->QueryInterface(__uuidof(ID2D1DeviceContext2), reinterpret_cast<void**>(&dc2_));
        }
        if (wrappedFactory_) wrappedFactory_->AddRef();
        if (wrappedDevice_)  wrappedDevice_->AddRef();
    }
    ~WbD2D1DeviceContextProxy() {
        if (wrappedDevice_)  wrappedDevice_->Release();
        if (wrappedFactory_) wrappedFactory_->Release();
        if (dc2_) dc2_->Release();
        if (dc1_) dc1_->Release();
        if (dc0_) dc0_->Release();
        if (rt_)  rt_->Release();
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER; *ppv = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(ID2D1Resource) ||
            riid == __uuidof(ID2D1RenderTarget) || riid == __uuidof(ID2D1DeviceContext) ||
            riid == __uuidof(ID2D1DeviceContext1) || riid == __uuidof(ID2D1DeviceContext2) ||
            riid == __uuidof(ID2D1DeviceContext3) || riid == __uuidof(ID2D1DeviceContext4) ||
            riid == __uuidof(ID2D1DeviceContext5) || riid == __uuidof(ID2D1DeviceContext6)) {
            *ppv = static_cast<ID2D1DeviceContext6*>(this); AddRef(); return S_OK;
        }
        HRESULT hr = rt_ ? rt_->QueryInterface(riid, ppv) : E_NOINTERFACE;
        if (FAILED(hr) && GetEnvironmentVariableW(L"WINBRIDGE_TRACE", nullptr, 0) > 0) {
            char msg[160];
            wsprintfA(msg, "[WB-D2D-DC-QI-MISS] {%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}\r\n",
                      (unsigned)riid.Data1, (unsigned)riid.Data2, (unsigned)riid.Data3,
                      riid.Data4[0], riid.Data4[1], riid.Data4[2], riid.Data4[3],
                      riid.Data4[4], riid.Data4[5], riid.Data4[6], riid.Data4[7]);
            DWORD bw = 0;
            WriteFile(GetStdHandle(STD_ERROR_HANDLE), msg, lstrlenA(msg), &bw, nullptr);
        }
        return hr;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref_; if (r == 0) delete this; return r; }
    /* ID2D1Resource */
    void STDMETHODCALLTYPE GetFactory(ID2D1Factory **factory) const override {
        if (!factory) return;
        if (wrappedFactory_) { wrappedFactory_->AddRef(); *factory = wrappedFactory_; return; }
        if (rt_) rt_->GetFactory(factory);
    }
    /* ID2D1RenderTarget */
    HRESULT STDMETHODCALLTYPE CreateBitmap(D2D1_SIZE_U size, CONST void *srcData, UINT32 pitch, CONST D2D1_BITMAP_PROPERTIES *bitmapProperties, ID2D1Bitmap **bitmap) override { return rt_ ? rt_->CreateBitmap(size, srcData, pitch, bitmapProperties, bitmap) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateBitmapFromWicBitmap(IWICBitmapSource *wicBitmapSource, CONST D2D1_BITMAP_PROPERTIES *bitmapProperties, ID2D1Bitmap **bitmap) override { return rt_ ? rt_->CreateBitmapFromWicBitmap(wicBitmapSource, bitmapProperties, bitmap) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateSharedBitmap(REFIID riid, void *data, CONST D2D1_BITMAP_PROPERTIES *bitmapProperties, ID2D1Bitmap **bitmap) override { return rt_ ? rt_->CreateSharedBitmap(riid, data, bitmapProperties, bitmap) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateBitmapBrush(ID2D1Bitmap *bitmap, CONST D2D1_BITMAP_BRUSH_PROPERTIES *bitmapBrushProperties, CONST D2D1_BRUSH_PROPERTIES *brushProperties, ID2D1BitmapBrush **bitmapBrush) override { return rt_ ? rt_->CreateBitmapBrush(bitmap, bitmapBrushProperties, brushProperties, bitmapBrush) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateSolidColorBrush(CONST D2D1_COLOR_F *color, CONST D2D1_BRUSH_PROPERTIES *brushProperties, ID2D1SolidColorBrush **solidColorBrush) override { return rt_ ? rt_->CreateSolidColorBrush(color, brushProperties, solidColorBrush) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateGradientStopCollection(CONST D2D1_GRADIENT_STOP *gradientStops, UINT32 gradientStopsCount, D2D1_GAMMA colorInterpolationGamma, D2D1_EXTEND_MODE extendMode, ID2D1GradientStopCollection **gradientStopCollection) override { return rt_ ? rt_->CreateGradientStopCollection(gradientStops, gradientStopsCount, colorInterpolationGamma, extendMode, gradientStopCollection) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateLinearGradientBrush(CONST D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES *linearGradientBrushProperties, CONST D2D1_BRUSH_PROPERTIES *brushProperties, ID2D1GradientStopCollection *gradientStopCollection, ID2D1LinearGradientBrush **linearGradientBrush) override { return rt_ ? rt_->CreateLinearGradientBrush(linearGradientBrushProperties, brushProperties, gradientStopCollection, linearGradientBrush) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateRadialGradientBrush(CONST D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES *radialGradientBrushProperties, CONST D2D1_BRUSH_PROPERTIES *brushProperties, ID2D1GradientStopCollection *gradientStopCollection, ID2D1RadialGradientBrush **radialGradientBrush) override { return rt_ ? rt_->CreateRadialGradientBrush(radialGradientBrushProperties, brushProperties, gradientStopCollection, radialGradientBrush) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateCompatibleRenderTarget(CONST D2D1_SIZE_F *desiredSize, CONST D2D1_SIZE_U *desiredPixelSize, CONST D2D1_PIXEL_FORMAT *desiredFormat, D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS options, ID2D1BitmapRenderTarget **bitmapRenderTarget) override { return rt_ ? rt_->CreateCompatibleRenderTarget(desiredSize, desiredPixelSize, desiredFormat, options, bitmapRenderTarget) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateLayer(CONST D2D1_SIZE_F *size, ID2D1Layer **layer) override { return rt_ ? rt_->CreateLayer(size, layer) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateMesh(ID2D1Mesh **mesh) override { return rt_ ? rt_->CreateMesh(mesh) : E_NOTIMPL; }
    void STDMETHODCALLTYPE DrawLine(D2D1_POINT_2F point0, D2D1_POINT_2F point1, ID2D1Brush *brush, FLOAT strokeWidth , ID2D1StrokeStyle *strokeStyle) override { if (rt_) rt_->DrawLine(point0, point1, brush, strokeWidth, strokeStyle); }
    void STDMETHODCALLTYPE DrawRectangle(CONST D2D1_RECT_F *rect, ID2D1Brush *brush, FLOAT strokeWidth , ID2D1StrokeStyle *strokeStyle) override { if (rt_) rt_->DrawRectangle(rect, brush, strokeWidth, strokeStyle); }
    void STDMETHODCALLTYPE FillRectangle(CONST D2D1_RECT_F *rect, ID2D1Brush *brush) override { if (rt_) rt_->FillRectangle(rect, brush); }
    void STDMETHODCALLTYPE DrawRoundedRectangle(CONST D2D1_ROUNDED_RECT *roundedRect, ID2D1Brush *brush, FLOAT strokeWidth , ID2D1StrokeStyle *strokeStyle) override { if (rt_) rt_->DrawRoundedRectangle(roundedRect, brush, strokeWidth, strokeStyle); }
    void STDMETHODCALLTYPE FillRoundedRectangle(CONST D2D1_ROUNDED_RECT *roundedRect, ID2D1Brush *brush) override { if (rt_) rt_->FillRoundedRectangle(roundedRect, brush); }
    void STDMETHODCALLTYPE DrawEllipse(CONST D2D1_ELLIPSE *ellipse, ID2D1Brush *brush, FLOAT strokeWidth , ID2D1StrokeStyle *strokeStyle) override { if (rt_) rt_->DrawEllipse(ellipse, brush, strokeWidth, strokeStyle); }
    void STDMETHODCALLTYPE FillEllipse(CONST D2D1_ELLIPSE *ellipse, ID2D1Brush *brush) override { if (rt_) rt_->FillEllipse(ellipse, brush); }
    void STDMETHODCALLTYPE DrawGeometry(ID2D1Geometry *geometry, ID2D1Brush *brush, FLOAT strokeWidth , ID2D1StrokeStyle *strokeStyle) override { if (rt_) rt_->DrawGeometry(geometry, brush, strokeWidth, strokeStyle); }
    void STDMETHODCALLTYPE FillGeometry(ID2D1Geometry *geometry, ID2D1Brush *brush, ID2D1Brush *opacityBrush) override { if (rt_) rt_->FillGeometry(geometry, brush, opacityBrush); }
    void STDMETHODCALLTYPE FillMesh(ID2D1Mesh *mesh, ID2D1Brush *brush) override { if (rt_) rt_->FillMesh(mesh, brush); }
    void STDMETHODCALLTYPE FillOpacityMask(ID2D1Bitmap *opacityMask, ID2D1Brush *brush, D2D1_OPACITY_MASK_CONTENT content, CONST D2D1_RECT_F *destinationRectangle , CONST D2D1_RECT_F *sourceRectangle) override { if (rt_) rt_->FillOpacityMask(opacityMask, brush, content, destinationRectangle, sourceRectangle); }
    void STDMETHODCALLTYPE DrawBitmap(ID2D1Bitmap *bitmap, CONST D2D1_RECT_F *destinationRectangle , FLOAT opacity , D2D1_BITMAP_INTERPOLATION_MODE interpolationMode , CONST D2D1_RECT_F *sourceRectangle) override { if (rt_) rt_->DrawBitmap(bitmap, destinationRectangle, opacity, interpolationMode, sourceRectangle); }
    void STDMETHODCALLTYPE DrawText(CONST WCHAR *string, UINT32 stringLength, IDWriteTextFormat *textFormat, CONST D2D1_RECT_F *layoutRect, ID2D1Brush *defaultFillBrush, D2D1_DRAW_TEXT_OPTIONS options , DWRITE_MEASURING_MODE measuringMode) override { if (rt_) rt_->DrawText(string, stringLength, textFormat, layoutRect, defaultFillBrush, options, measuringMode); }
    void STDMETHODCALLTYPE DrawTextLayout(D2D1_POINT_2F origin, IDWriteTextLayout *textLayout, ID2D1Brush *defaultFillBrush, D2D1_DRAW_TEXT_OPTIONS options) override { if (rt_) rt_->DrawTextLayout(origin, textLayout, defaultFillBrush, options); }
    void STDMETHODCALLTYPE DrawGlyphRun(D2D1_POINT_2F baselineOrigin, CONST DWRITE_GLYPH_RUN *glyphRun, ID2D1Brush *foregroundBrush, DWRITE_MEASURING_MODE measuringMode) override { if (rt_) rt_->DrawGlyphRun(baselineOrigin, glyphRun, foregroundBrush, measuringMode); }
    void STDMETHODCALLTYPE SetTransform(CONST D2D1_MATRIX_3X2_F *transform) override { if (rt_) rt_->SetTransform(transform); }
    void STDMETHODCALLTYPE GetTransform(D2D1_MATRIX_3X2_F *transform) const override { if (rt_) rt_->GetTransform(transform); }
    void STDMETHODCALLTYPE SetAntialiasMode(D2D1_ANTIALIAS_MODE antialiasMode) override { if (rt_) rt_->SetAntialiasMode(antialiasMode); }
    D2D1_ANTIALIAS_MODE STDMETHODCALLTYPE GetAntialiasMode() const override { return rt_ ? rt_->GetAntialiasMode() : D2D1_ANTIALIAS_MODE_PER_PRIMITIVE; }
    void STDMETHODCALLTYPE SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE textAntialiasMode) override { if (rt_) rt_->SetTextAntialiasMode(textAntialiasMode); }
    D2D1_TEXT_ANTIALIAS_MODE STDMETHODCALLTYPE GetTextAntialiasMode() const override { return rt_ ? rt_->GetTextAntialiasMode() : D2D1_TEXT_ANTIALIAS_MODE_DEFAULT; }
    void STDMETHODCALLTYPE SetTextRenderingParams(IDWriteRenderingParams *textRenderingParams) override { if (rt_) rt_->SetTextRenderingParams(textRenderingParams); }
    void STDMETHODCALLTYPE GetTextRenderingParams(IDWriteRenderingParams **textRenderingParams) const override { if (rt_) rt_->GetTextRenderingParams(textRenderingParams); }
    void STDMETHODCALLTYPE SetTags(D2D1_TAG tag1, D2D1_TAG tag2) override { if (rt_) rt_->SetTags(tag1, tag2); }
    void STDMETHODCALLTYPE GetTags(D2D1_TAG *tag1 , D2D1_TAG *tag2) const override { if (rt_) rt_->GetTags(tag1, tag2); }
    void STDMETHODCALLTYPE PushLayer(CONST D2D1_LAYER_PARAMETERS *layerParameters, ID2D1Layer *layer) override { if (rt_) rt_->PushLayer(layerParameters, layer); }
    void STDMETHODCALLTYPE PopLayer() override { if (rt_) rt_->PopLayer(); }
    HRESULT STDMETHODCALLTYPE Flush(D2D1_TAG *tag1 , D2D1_TAG *tag2) override { return rt_ ? rt_->Flush(tag1, tag2) : E_NOTIMPL; }
    void STDMETHODCALLTYPE SaveDrawingState(ID2D1DrawingStateBlock *drawingStateBlock) const override { if (rt_) rt_->SaveDrawingState(drawingStateBlock); }
    void STDMETHODCALLTYPE RestoreDrawingState(ID2D1DrawingStateBlock *drawingStateBlock) override { if (rt_) rt_->RestoreDrawingState(drawingStateBlock); }
    void STDMETHODCALLTYPE PushAxisAlignedClip(CONST D2D1_RECT_F *clipRect, D2D1_ANTIALIAS_MODE antialiasMode) override { if (rt_) rt_->PushAxisAlignedClip(clipRect, antialiasMode); }
    void STDMETHODCALLTYPE PopAxisAlignedClip() override { if (rt_) rt_->PopAxisAlignedClip(); }
    void STDMETHODCALLTYPE Clear(CONST D2D1_COLOR_F *clearColor) override { if (rt_) rt_->Clear(clearColor); }
    void STDMETHODCALLTYPE BeginDraw() override { if (rt_) rt_->BeginDraw(); }
    HRESULT STDMETHODCALLTYPE EndDraw(D2D1_TAG *tag1 , D2D1_TAG *tag2) override { return rt_ ? rt_->EndDraw(tag1, tag2) : E_NOTIMPL; }
    D2D1_PIXEL_FORMAT STDMETHODCALLTYPE GetPixelFormat() const override { return rt_ ? rt_->GetPixelFormat() : D2D1::PixelFormat(); }
    void STDMETHODCALLTYPE SetDpi(FLOAT dpiX, FLOAT dpiY) override { if (rt_) rt_->SetDpi(dpiX, dpiY); }
    void STDMETHODCALLTYPE GetDpi(FLOAT *dpiX, FLOAT *dpiY) const override { if (rt_) rt_->GetDpi(dpiX, dpiY); }
    D2D1_SIZE_F STDMETHODCALLTYPE GetSize() const override { return rt_ ? rt_->GetSize() : D2D1::SizeF(); }
    D2D1_SIZE_U STDMETHODCALLTYPE GetPixelSize() const override { return rt_ ? rt_->GetPixelSize() : D2D1::SizeU(); }
    UINT32 STDMETHODCALLTYPE GetMaximumBitmapSize() const override { return rt_ ? rt_->GetMaximumBitmapSize() : 0; }
    BOOL STDMETHODCALLTYPE IsSupported(CONST D2D1_RENDER_TARGET_PROPERTIES *renderTargetProperties) const override { return rt_ ? rt_->IsSupported(renderTargetProperties) : FALSE; }
    /* ID2D1DeviceContext */
    HRESULT STDMETHODCALLTYPE CreateBitmap(D2D1_SIZE_U size, CONST void *sourceData, UINT32 pitch, CONST D2D1_BITMAP_PROPERTIES1 *bitmapProperties, ID2D1Bitmap1 **bitmap) override { return dc0_ ? dc0_->CreateBitmap(size, sourceData, pitch, bitmapProperties, bitmap) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateBitmapFromWicBitmap(IWICBitmapSource *wicBitmapSource, CONST D2D1_BITMAP_PROPERTIES1 *bitmapProperties, ID2D1Bitmap1 **bitmap) override { return dc0_ ? dc0_->CreateBitmapFromWicBitmap(wicBitmapSource, bitmapProperties, bitmap) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateColorContext(D2D1_COLOR_SPACE space, CONST BYTE *profile, UINT32 profileSize, ID2D1ColorContext **colorContext) override {
        if (!colorContext) return E_POINTER; *colorContext = nullptr;
        ID2D1ColorContext* raw = nullptr;
        HRESULT hr = dc0_ ? dc0_->CreateColorContext(space, profile, profileSize, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) {
            DXGI_COLOR_SPACE_TYPE dxs = (space == D2D1_COLOR_SPACE_SCRGB)
                ? DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709 : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
            auto* p = new WbD2D1ColorContextProxy(raw, wrappedFactory_, D2D1_COLOR_CONTEXT_TYPE_ICC, dxs);
            raw->Release(); *colorContext = p;
        }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE CreateColorContextFromFilename(PCWSTR filename, ID2D1ColorContext **colorContext) override {
        if (!colorContext) return E_POINTER; *colorContext = nullptr;
        ID2D1ColorContext* raw = nullptr;
        HRESULT hr = dc0_ ? dc0_->CreateColorContextFromFilename(filename, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) {
            auto* p = new WbD2D1ColorContextProxy(raw, wrappedFactory_);
            raw->Release(); *colorContext = p;
        }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE CreateColorContextFromWicColorContext(IWICColorContext *wicColorContext, ID2D1ColorContext **colorContext) override {
        if (!colorContext) return E_POINTER; *colorContext = nullptr;
        ID2D1ColorContext* raw = nullptr;
        HRESULT hr = dc0_ ? dc0_->CreateColorContextFromWicColorContext(wicColorContext, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) {
            auto* p = new WbD2D1ColorContextProxy(raw, wrappedFactory_);
            raw->Release(); *colorContext = p;
        }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE CreateBitmapFromDxgiSurface(IDXGISurface *surface, CONST D2D1_BITMAP_PROPERTIES1 *bitmapProperties, ID2D1Bitmap1 **bitmap) override { return dc0_ ? dc0_->CreateBitmapFromDxgiSurface(surface, bitmapProperties, bitmap) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateEffect(REFCLSID effectId, ID2D1Effect **effect) override { return dc0_ ? dc0_->CreateEffect(effectId, effect) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateGradientStopCollection(CONST D2D1_GRADIENT_STOP *straightAlphaGradientStops, UINT32 straightAlphaGradientStopsCount, D2D1_COLOR_SPACE preInterpolationSpace, D2D1_COLOR_SPACE postInterpolationSpace, D2D1_BUFFER_PRECISION bufferPrecision, D2D1_EXTEND_MODE extendMode, D2D1_COLOR_INTERPOLATION_MODE colorInterpolationMode, ID2D1GradientStopCollection1 **gradientStopCollection1) override { return dc0_ ? dc0_->CreateGradientStopCollection(straightAlphaGradientStops, straightAlphaGradientStopsCount, preInterpolationSpace, postInterpolationSpace, bufferPrecision, extendMode, colorInterpolationMode, gradientStopCollection1) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateImageBrush(ID2D1Image *image, CONST D2D1_IMAGE_BRUSH_PROPERTIES *imageBrushProperties, CONST D2D1_BRUSH_PROPERTIES *brushProperties, ID2D1ImageBrush **imageBrush) override { return dc0_ ? dc0_->CreateImageBrush(image, imageBrushProperties, brushProperties, imageBrush) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateBitmapBrush(ID2D1Bitmap *bitmap, CONST D2D1_BITMAP_BRUSH_PROPERTIES1 *bitmapBrushProperties, CONST D2D1_BRUSH_PROPERTIES *brushProperties, ID2D1BitmapBrush1 **bitmapBrush) override { return dc0_ ? dc0_->CreateBitmapBrush(bitmap, bitmapBrushProperties, brushProperties, bitmapBrush) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateCommandList(ID2D1CommandList **commandList) override { return dc0_ ? dc0_->CreateCommandList(commandList) : E_NOTIMPL; }
    BOOL STDMETHODCALLTYPE IsDxgiFormatSupported(DXGI_FORMAT format) const override { return dc0_ ? dc0_->IsDxgiFormatSupported(format) : FALSE; }
    BOOL STDMETHODCALLTYPE IsBufferPrecisionSupported(D2D1_BUFFER_PRECISION bufferPrecision) const override { return dc0_ ? dc0_->IsBufferPrecisionSupported(bufferPrecision) : FALSE; }
    HRESULT STDMETHODCALLTYPE GetImageLocalBounds(ID2D1Image *image, D2D1_RECT_F *localBounds) const override { return dc0_ ? dc0_->GetImageLocalBounds(image, localBounds) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetImageWorldBounds(ID2D1Image *image, D2D1_RECT_F *worldBounds) const override { return dc0_ ? dc0_->GetImageWorldBounds(image, worldBounds) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetGlyphRunWorldBounds(D2D1_POINT_2F baselineOrigin, CONST DWRITE_GLYPH_RUN *glyphRun, DWRITE_MEASURING_MODE measuringMode, D2D1_RECT_F *bounds) const override { return dc0_ ? dc0_->GetGlyphRunWorldBounds(baselineOrigin, glyphRun, measuringMode, bounds) : E_NOTIMPL; }
    void STDMETHODCALLTYPE GetDevice(ID2D1Device **device) const override {
        if (!device) return;
        *device = nullptr;
        if (wrappedDevice_) { wrappedDevice_->AddRef(); *device = wrappedDevice_; return; }
        if (dc0_) {
            ID2D1Device* rawDev = nullptr;
            dc0_->GetDevice(&rawDev);
            if (rawDev) {
                *device = WbWrapD2D1Device(rawDev, wrappedFactory_);
                rawDev->Release();
            }
        }
    }
    void STDMETHODCALLTYPE SetTarget(ID2D1Image *image) override { if (dc0_) dc0_->SetTarget(image); }
    void STDMETHODCALLTYPE GetTarget(ID2D1Image **image) const override { if (dc0_) dc0_->GetTarget(image); }
    void STDMETHODCALLTYPE SetRenderingControls(CONST D2D1_RENDERING_CONTROLS *renderingControls) override { if (dc0_) dc0_->SetRenderingControls(renderingControls); }
    void STDMETHODCALLTYPE GetRenderingControls(D2D1_RENDERING_CONTROLS *renderingControls) const override { if (dc0_) dc0_->GetRenderingControls(renderingControls); }
    void STDMETHODCALLTYPE SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND primitiveBlend) override { if (dc0_) dc0_->SetPrimitiveBlend(primitiveBlend); }
    D2D1_PRIMITIVE_BLEND STDMETHODCALLTYPE GetPrimitiveBlend() const override { return dc0_ ? dc0_->GetPrimitiveBlend() : D2D1_PRIMITIVE_BLEND_SOURCE_OVER; }
    void STDMETHODCALLTYPE SetUnitMode(D2D1_UNIT_MODE unitMode) override { if (dc0_) dc0_->SetUnitMode(unitMode); }
    D2D1_UNIT_MODE STDMETHODCALLTYPE GetUnitMode() const override { return dc0_ ? dc0_->GetUnitMode() : D2D1_UNIT_MODE_DIPS; }
    void STDMETHODCALLTYPE DrawGlyphRun(D2D1_POINT_2F baselineOrigin, CONST DWRITE_GLYPH_RUN *glyphRun, CONST DWRITE_GLYPH_RUN_DESCRIPTION *glyphRunDescription, ID2D1Brush *foregroundBrush, DWRITE_MEASURING_MODE measuringMode) override { if (dc0_) dc0_->DrawGlyphRun(baselineOrigin, glyphRun, glyphRunDescription, foregroundBrush, measuringMode); }
    void STDMETHODCALLTYPE DrawImage(ID2D1Image *image, CONST D2D1_POINT_2F *targetOffset , CONST D2D1_RECT_F *imageRectangle , D2D1_INTERPOLATION_MODE interpolationMode , D2D1_COMPOSITE_MODE compositeMode) override { if (dc0_) dc0_->DrawImage(image, targetOffset, imageRectangle, interpolationMode, compositeMode); }
    void STDMETHODCALLTYPE DrawGdiMetafile(ID2D1GdiMetafile *gdiMetafile, CONST D2D1_POINT_2F *targetOffset) override { if (dc0_) dc0_->DrawGdiMetafile(gdiMetafile, targetOffset); }
    void STDMETHODCALLTYPE DrawBitmap(ID2D1Bitmap *bitmap, CONST D2D1_RECT_F *destinationRectangle, FLOAT opacity, D2D1_INTERPOLATION_MODE interpolationMode, CONST D2D1_RECT_F *sourceRectangle , CONST D2D1_MATRIX_4X4_F *perspectiveTransform) override { if (dc0_) dc0_->DrawBitmap(bitmap, destinationRectangle, opacity, interpolationMode, sourceRectangle, perspectiveTransform); }
    void STDMETHODCALLTYPE PushLayer(CONST D2D1_LAYER_PARAMETERS1 *layerParameters, ID2D1Layer *layer) override { if (dc0_) dc0_->PushLayer(layerParameters, layer); }
    HRESULT STDMETHODCALLTYPE InvalidateEffectInputRectangle(ID2D1Effect *effect, UINT32 input, CONST D2D1_RECT_F *inputRectangle) override { return dc0_ ? dc0_->InvalidateEffectInputRectangle(effect, input, inputRectangle) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetEffectInvalidRectangleCount(ID2D1Effect *effect, UINT32 *rectangleCount) override { return dc0_ ? dc0_->GetEffectInvalidRectangleCount(effect, rectangleCount) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetEffectInvalidRectangles(ID2D1Effect *effect, D2D1_RECT_F *rectangles, UINT32 rectanglesCount) override { return dc0_ ? dc0_->GetEffectInvalidRectangles(effect, rectangles, rectanglesCount) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetEffectRequiredInputRectangles(ID2D1Effect *renderEffect, CONST D2D1_RECT_F *renderImageRectangle, CONST D2D1_EFFECT_INPUT_DESCRIPTION *inputDescriptions, D2D1_RECT_F *requiredInputRects, UINT32 inputCount) override { return dc0_ ? dc0_->GetEffectRequiredInputRectangles(renderEffect, renderImageRectangle, inputDescriptions, requiredInputRects, inputCount) : E_NOTIMPL; }
    void STDMETHODCALLTYPE FillOpacityMask(ID2D1Bitmap *opacityMask, ID2D1Brush *brush, CONST D2D1_RECT_F *destinationRectangle , CONST D2D1_RECT_F *sourceRectangle) override { if (dc0_) dc0_->FillOpacityMask(opacityMask, brush, destinationRectangle, sourceRectangle); }
    /* ID2D1DeviceContext1 */
    HRESULT STDMETHODCALLTYPE CreateFilledGeometryRealization(ID2D1Geometry *geometry, FLOAT flatteningTolerance, ID2D1GeometryRealization **geometryRealization) override { return dc1_ ? dc1_->CreateFilledGeometryRealization(geometry, flatteningTolerance, geometryRealization) : E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateStrokedGeometryRealization(ID2D1Geometry *geometry, FLOAT flatteningTolerance, FLOAT strokeWidth, ID2D1StrokeStyle *strokeStyle, ID2D1GeometryRealization **geometryRealization) override { return dc1_ ? dc1_->CreateStrokedGeometryRealization(geometry, flatteningTolerance, strokeWidth, strokeStyle, geometryRealization) : E_NOTIMPL; }
    void STDMETHODCALLTYPE DrawGeometryRealization(ID2D1GeometryRealization *geometryRealization, ID2D1Brush *brush) override { if (dc1_) dc1_->DrawGeometryRealization(geometryRealization, brush); }
    /* ID2D1DeviceContext2 */
    HRESULT STDMETHODCALLTYPE CreateInk(CONST D2D1_INK_POINT *startPoint, ID2D1Ink **ink) override { (void)startPoint; (void)ink; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateInkStyle(CONST D2D1_INK_STYLE_PROPERTIES *inkStyleProperties, ID2D1InkStyle **inkStyle) override { (void)inkStyleProperties; (void)inkStyle; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateGradientMesh(CONST D2D1_GRADIENT_MESH_PATCH *patches, UINT32 patchesCount, ID2D1GradientMesh **gradientMesh) override { (void)patches; (void)patchesCount; (void)gradientMesh; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateImageSourceFromWic(IWICBitmapSource *wicBitmapSource, D2D1_IMAGE_SOURCE_LOADING_OPTIONS loadingOptions, D2D1_ALPHA_MODE alphaMode, ID2D1ImageSourceFromWic **imageSource) override { (void)wicBitmapSource; (void)loadingOptions; (void)alphaMode; (void)imageSource; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateLookupTable3D(D2D1_BUFFER_PRECISION precision, CONST UINT32 *extents, CONST BYTE *data, UINT32 dataCount, CONST UINT32 *strides, ID2D1LookupTable3D **lookupTable) override { (void)precision; (void)extents; (void)data; (void)dataCount; (void)strides; (void)lookupTable; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateImageSourceFromDxgi(IDXGISurface **surfaces, UINT32 surfaceCount, DXGI_COLOR_SPACE_TYPE colorSpace, D2D1_IMAGE_SOURCE_FROM_DXGI_OPTIONS options, ID2D1ImageSource **imageSource) override { (void)surfaces; (void)surfaceCount; (void)colorSpace; (void)options; (void)imageSource; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetGradientMeshWorldBounds(ID2D1GradientMesh *gradientMesh, D2D1_RECT_F *pBounds) const override { (void)gradientMesh; (void)pBounds; return E_NOTIMPL; }
    void STDMETHODCALLTYPE DrawInk(ID2D1Ink *ink, ID2D1Brush *brush, ID2D1InkStyle *inkStyle) override { (void)ink; (void)brush; (void)inkStyle; }
    void STDMETHODCALLTYPE DrawGradientMesh(ID2D1GradientMesh *gradientMesh) override { (void)gradientMesh; }
    void STDMETHODCALLTYPE DrawGdiMetafile(ID2D1GdiMetafile *gdiMetafile, CONST D2D1_RECT_F *destinationRectangle, CONST D2D1_RECT_F *sourceRectangle) override { (void)gdiMetafile; (void)destinationRectangle; (void)sourceRectangle; }
    HRESULT STDMETHODCALLTYPE CreateTransformedImageSource(ID2D1ImageSource *imageSource, CONST D2D1_TRANSFORMED_IMAGE_SOURCE_PROPERTIES *properties, ID2D1TransformedImageSource **transformedImageSource) override { (void)imageSource; (void)properties; (void)transformedImageSource; return E_NOTIMPL; }
    /* ID2D1DeviceContext3 */
    HRESULT STDMETHODCALLTYPE CreateSpriteBatch(ID2D1SpriteBatch **spriteBatch) override { (void)spriteBatch; return E_NOTIMPL; }
    void STDMETHODCALLTYPE DrawSpriteBatch(ID2D1SpriteBatch *spriteBatch, UINT32 startIndex, UINT32 spriteCount, ID2D1Bitmap *bitmap, D2D1_BITMAP_INTERPOLATION_MODE interpolationMode , D2D1_SPRITE_OPTIONS spriteOptions) override { (void)spriteBatch; (void)startIndex; (void)spriteCount; (void)bitmap; (void)interpolationMode; (void)spriteOptions; }
    /* ID2D1DeviceContext4 */
    HRESULT STDMETHODCALLTYPE CreateSvgGlyphStyle(ID2D1SvgGlyphStyle **svgGlyphStyle) override { (void)svgGlyphStyle; return E_NOTIMPL; }
    void STDMETHODCALLTYPE DrawText(CONST WCHAR *string, UINT32 stringLength, IDWriteTextFormat *textFormat, CONST D2D1_RECT_F *layoutRect, ID2D1Brush *defaultFillBrush, ID2D1SvgGlyphStyle *svgGlyphStyle, UINT32 colorPaletteIndex , D2D1_DRAW_TEXT_OPTIONS options , DWRITE_MEASURING_MODE measuringMode) override { (void)string; (void)stringLength; (void)textFormat; (void)layoutRect; (void)defaultFillBrush; (void)svgGlyphStyle; (void)colorPaletteIndex; (void)options; (void)measuringMode; }
    void STDMETHODCALLTYPE DrawTextLayout(D2D1_POINT_2F origin, IDWriteTextLayout *textLayout, ID2D1Brush *defaultFillBrush, ID2D1SvgGlyphStyle *svgGlyphStyle, UINT32 colorPaletteIndex , D2D1_DRAW_TEXT_OPTIONS options) override { (void)origin; (void)textLayout; (void)defaultFillBrush; (void)svgGlyphStyle; (void)colorPaletteIndex; (void)options; }
    void STDMETHODCALLTYPE DrawColorBitmapGlyphRun(DWRITE_GLYPH_IMAGE_FORMATS glyphImageFormat, D2D1_POINT_2F baselineOrigin, CONST DWRITE_GLYPH_RUN *glyphRun, DWRITE_MEASURING_MODE measuringMode , D2D1_COLOR_BITMAP_GLYPH_SNAP_OPTION bitmapSnapOption) override { (void)glyphImageFormat; (void)baselineOrigin; (void)glyphRun; (void)measuringMode; (void)bitmapSnapOption; }
    void STDMETHODCALLTYPE DrawSvgGlyphRun(D2D1_POINT_2F baselineOrigin, CONST DWRITE_GLYPH_RUN *glyphRun, ID2D1Brush *defaultFillBrush , ID2D1SvgGlyphStyle *svgGlyphStyle , UINT32 colorPaletteIndex , DWRITE_MEASURING_MODE measuringMode) override { (void)baselineOrigin; (void)glyphRun; (void)defaultFillBrush; (void)svgGlyphStyle; (void)colorPaletteIndex; (void)measuringMode; }
    HRESULT STDMETHODCALLTYPE GetColorBitmapGlyphImage(DWRITE_GLYPH_IMAGE_FORMATS glyphImageFormat, D2D1_POINT_2F glyphOrigin, IDWriteFontFace *fontFace, FLOAT fontEmSize, UINT16 glyphIndex, BOOL isSideways, CONST D2D1_MATRIX_3X2_F *worldTransform, FLOAT dpiX, FLOAT dpiY, D2D1_MATRIX_3X2_F *glyphTransform, ID2D1Image **glyphImage) override { (void)glyphImageFormat; (void)glyphOrigin; (void)fontFace; (void)fontEmSize; (void)glyphIndex; (void)isSideways; (void)worldTransform; (void)dpiX; (void)dpiY; (void)glyphTransform; (void)glyphImage; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetSvgGlyphImage(D2D1_POINT_2F glyphOrigin, IDWriteFontFace *fontFace, FLOAT fontEmSize, UINT16 glyphIndex, BOOL isSideways, CONST D2D1_MATRIX_3X2_F *worldTransform, ID2D1Brush *defaultFillBrush, ID2D1SvgGlyphStyle *svgGlyphStyle, UINT32 colorPaletteIndex, D2D1_MATRIX_3X2_F *glyphTransform, ID2D1CommandList **glyphImage) override { (void)glyphOrigin; (void)fontFace; (void)fontEmSize; (void)glyphIndex; (void)isSideways; (void)worldTransform; (void)defaultFillBrush; (void)svgGlyphStyle; (void)colorPaletteIndex; (void)glyphTransform; (void)glyphImage; return E_NOTIMPL; }
    /* ID2D1DeviceContext5 */
    HRESULT STDMETHODCALLTYPE CreateSvgDocument(IStream *inputXmlStream, D2D1_SIZE_F viewportSize, ID2D1SvgDocument **svgDocument) override { (void)inputXmlStream; (void)viewportSize; (void)svgDocument; return E_NOTIMPL; }
    void STDMETHODCALLTYPE DrawSvgDocument(ID2D1SvgDocument *svgDocument) override { (void)svgDocument; }
    HRESULT STDMETHODCALLTYPE CreateColorContextFromDxgiColorSpace(DXGI_COLOR_SPACE_TYPE colorSpace, ID2D1ColorContext1 **colorContext) override {
        if (!colorContext) return E_POINTER; *colorContext = nullptr;
        ID2D1ColorContext* raw = nullptr;
        D2D1_COLOR_SPACE cs = (colorSpace == DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709) ? D2D1_COLOR_SPACE_SCRGB : D2D1_COLOR_SPACE_SRGB;
        if (dc0_) dc0_->CreateColorContext(cs, nullptr, 0, &raw);
        auto* p = new WbD2D1ColorContextProxy(raw, wrappedFactory_, D2D1_COLOR_CONTEXT_TYPE_DXGI, colorSpace);
        if (raw) raw->Release();
        *colorContext = p;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateColorContextFromSimpleColorProfile(CONST D2D1_SIMPLE_COLOR_PROFILE *simpleProfile, ID2D1ColorContext1 **colorContext) override {
        (void)simpleProfile;
        if (!colorContext) return E_POINTER; *colorContext = nullptr;
        ID2D1ColorContext* raw = nullptr;
        if (dc0_) dc0_->CreateColorContext(D2D1_COLOR_SPACE_SRGB, nullptr, 0, &raw);
        auto* p = new WbD2D1ColorContextProxy(raw, wrappedFactory_, D2D1_COLOR_CONTEXT_TYPE_SIMPLE, DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709);
        if (raw) raw->Release();
        *colorContext = p;
        return S_OK;
    }
    /* ID2D1DeviceContext6 */
    void STDMETHODCALLTYPE BlendImage(ID2D1Image *image, D2D1_BLEND_MODE blendMode, CONST D2D1_POINT_2F *targetOffset , CONST D2D1_RECT_F *imageRectangle , D2D1_INTERPOLATION_MODE interpolationMode) override { (void)image; (void)blendMode; (void)targetOffset; (void)imageRectangle; (void)interpolationMode; }
};

class WbD2D1DeviceProxy final : public ID2D1Device6 {
    std::atomic<ULONG> ref_{1};
    ID2D1Device*  d0_ = nullptr;
    ID2D1Device1* d1_ = nullptr;
    IDXGIDevice*  dxgi_ = nullptr;
    ID2D1Factory* wrappedFactory_ = nullptr;
    UINT64        maxColorGlyphMem_ = 4ULL * 1024ULL * 1024ULL;
public:
    WbD2D1DeviceProxy(ID2D1Device* base, IDXGIDevice* dxgi, ID2D1Factory* wFac = nullptr)
        : d0_(base), dxgi_(dxgi), wrappedFactory_(wFac) {
        if (d0_) {
            d0_->AddRef();
            d0_->QueryInterface(__uuidof(ID2D1Device1), reinterpret_cast<void**>(&d1_));
        }
        if (dxgi_) dxgi_->AddRef();
        if (wrappedFactory_) wrappedFactory_->AddRef();
    }
    ~WbD2D1DeviceProxy() {
        if (wrappedFactory_) wrappedFactory_->Release();
        if (dxgi_) dxgi_->Release();
        if (d1_) d1_->Release();
        if (d0_) d0_->Release();
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER; *ppv = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(ID2D1Resource) ||
            riid == __uuidof(ID2D1Device)  || riid == __uuidof(ID2D1Device1) ||
            riid == __uuidof(ID2D1Device2) || riid == __uuidof(ID2D1Device3) ||
            riid == __uuidof(ID2D1Device4) || riid == __uuidof(ID2D1Device5) ||
            riid == __uuidof(ID2D1Device6)) {
            *ppv = static_cast<ID2D1Device6*>(this); AddRef(); return S_OK;
        }
        return d0_ ? d0_->QueryInterface(riid, ppv) : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref_; if (r == 0) delete this; return r; }
    /* ID2D1Resource */
    void STDMETHODCALLTYPE GetFactory(ID2D1Factory** factory) const override {
        if (!factory) return;
        if (wrappedFactory_) { wrappedFactory_->AddRef(); *factory = wrappedFactory_; return; }
        if (d0_) d0_->GetFactory(factory);
    }
    /* ID2D1Device */
    HRESULT STDMETHODCALLTYPE CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS options, ID2D1DeviceContext** dc) override {
        if (!dc) return E_POINTER; *dc = nullptr;
        ID2D1DeviceContext* raw = nullptr;
        HRESULT hr = d0_ ? d0_->CreateDeviceContext(options, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) { auto* p = new WbD2D1DeviceContextProxy(raw, wrappedFactory_, this); raw->Release(); *dc = p; }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE CreatePrintControl(IWICImagingFactory* wic, IPrintDocumentPackageTarget* tgt, const D2D1_PRINT_CONTROL_PROPERTIES* props, ID2D1PrintControl** out) override { return d0_ ? d0_->CreatePrintControl(wic, tgt, props, out) : E_NOTIMPL; }
    void STDMETHODCALLTYPE SetMaximumTextureMemory(UINT64 maxBytes) override { if (d0_) d0_->SetMaximumTextureMemory(maxBytes); }
    UINT64 STDMETHODCALLTYPE GetMaximumTextureMemory() const override { return d0_ ? d0_->GetMaximumTextureMemory() : 0; }
    void STDMETHODCALLTYPE ClearResources(UINT32 msec) override { if (d0_) d0_->ClearResources(msec); }
    /* ID2D1Device1 */
    D2D1_RENDERING_PRIORITY STDMETHODCALLTYPE GetRenderingPriority() override { return d1_ ? d1_->GetRenderingPriority() : D2D1_RENDERING_PRIORITY_NORMAL; }
    void STDMETHODCALLTYPE SetRenderingPriority(D2D1_RENDERING_PRIORITY p) override { if (d1_) d1_->SetRenderingPriority(p); }
    HRESULT STDMETHODCALLTYPE CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS options, ID2D1DeviceContext1** dc) override {
        if (!dc) return E_POINTER; *dc = nullptr;
        ID2D1DeviceContext* raw = nullptr;
        HRESULT hr = d0_ ? d0_->CreateDeviceContext(options, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) { auto* p = new WbD2D1DeviceContextProxy(raw, wrappedFactory_, this); raw->Release(); *dc = p; }
        return hr;
    }
    /* ID2D1Device2 */
    HRESULT STDMETHODCALLTYPE CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS options, ID2D1DeviceContext2** dc) override {
        if (!dc) return E_POINTER; *dc = nullptr;
        ID2D1DeviceContext* raw = nullptr;
        HRESULT hr = d0_ ? d0_->CreateDeviceContext(options, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) { auto* p = new WbD2D1DeviceContextProxy(raw, wrappedFactory_, this); raw->Release(); *dc = p; }
        return hr;
    }
    void STDMETHODCALLTYPE FlushDeviceContexts(ID2D1Bitmap* b) override { (void)b; }
    HRESULT STDMETHODCALLTYPE GetDxgiDevice(IDXGIDevice** out) override {
        if (!out) return E_POINTER; *out = dxgi_;
        if (dxgi_) { dxgi_->AddRef(); return S_OK; }
        return E_NOINTERFACE;
    }
    /* ID2D1Device3 */
    HRESULT STDMETHODCALLTYPE CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS options, ID2D1DeviceContext3** dc) override {
        if (!dc) return E_POINTER; *dc = nullptr;
        ID2D1DeviceContext* raw = nullptr;
        HRESULT hr = d0_ ? d0_->CreateDeviceContext(options, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) { auto* p = new WbD2D1DeviceContextProxy(raw, wrappedFactory_, this); raw->Release(); *dc = p; }
        return hr;
    }
    /* ID2D1Device4 */
    HRESULT STDMETHODCALLTYPE CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS options, ID2D1DeviceContext4** dc) override {
        if (!dc) return E_POINTER; *dc = nullptr;
        ID2D1DeviceContext* raw = nullptr;
        HRESULT hr = d0_ ? d0_->CreateDeviceContext(options, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) { auto* p = new WbD2D1DeviceContextProxy(raw, wrappedFactory_, this); raw->Release(); *dc = p; }
        return hr;
    }
    void STDMETHODCALLTYPE SetMaximumColorGlyphCacheMemory(UINT64 m) override { maxColorGlyphMem_ = m; }
    UINT64 STDMETHODCALLTYPE GetMaximumColorGlyphCacheMemory() const override { return maxColorGlyphMem_; }
    /* ID2D1Device5 */
    HRESULT STDMETHODCALLTYPE CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS options, ID2D1DeviceContext5** dc) override {
        if (!dc) return E_POINTER; *dc = nullptr;
        ID2D1DeviceContext* raw = nullptr;
        HRESULT hr = d0_ ? d0_->CreateDeviceContext(options, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) { auto* p = new WbD2D1DeviceContextProxy(raw, wrappedFactory_, this); raw->Release(); *dc = p; }
        return hr;
    }
    /* ID2D1Device6 */
    HRESULT STDMETHODCALLTYPE CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS options, ID2D1DeviceContext6** dc) override {
        if (!dc) return E_POINTER; *dc = nullptr;
        ID2D1DeviceContext* raw = nullptr;
        HRESULT hr = d0_ ? d0_->CreateDeviceContext(options, &raw) : E_NOTIMPL;
        if (SUCCEEDED(hr) && raw) { auto* p = new WbD2D1DeviceContextProxy(raw, wrappedFactory_, this); raw->Release(); *dc = p; }
        return hr;
    }
};

static inline ID2D1Device* WbWrapD2D1Device(ID2D1Device* raw, ID2D1Factory* wFac) {
    return raw ? static_cast<ID2D1Device*>(new WbD2D1DeviceProxy(raw, nullptr, wFac)) : nullptr;
}
