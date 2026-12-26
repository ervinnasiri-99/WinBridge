/*
 * WinBridge Manager — Bottles / Libadwaita Architecture + WinBridge Design System v1.0
 * Author: Ervin (2026) | License: MIT
 *
 * Pure native C++20 + double-buffered GDI+ desktop manager (< 450 KB, zero WebView2/Electron).
 * Layout grammar: GNOME Libadwaita / Bottles (52px headerbar, 2-tab centered switcher,
 * centered 640px single-column grouped cards, drill-down sub-pages, floating create sheet,
 * zero sidebar, zero bottom player bar).
 * Visual system: Deep Anthracite + Electric Teal (#14B8A6) + Luminous Emerald (#10B981).
 */

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include "winbridge/wb_common.h"
#include "winbridge/wb_certs.h"
#include "winbridge/wb_appdb.h"
#include "winbridge/wb_i18n.h"
#include "winbridge/wb_design_tokens.h"
#include "pe_scanner/wb_pe_scanner.h"
#include "common/wb_config_store.h"
#include "common/wb_autobridge.h"

#pragma comment(linker,"\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

using namespace Gdiplus;
namespace DS = WinBridgeDS::Colors;
namespace DL = WinBridgeDS::Layout;

/* ============================================================================
 * Navigation Pages & Actions
 * ============================================================================ */
enum PageId {
    PAGE_PROFILES = 0,
    PAGE_LIBRARY,
    PAGE_DETAIL,
    PAGE_SETTINGS,
    PAGE_SHIMS,
    PAGE_SCANNER,
    PAGE_SYSTEM
};

enum ActionId {
    ACT_NONE = 0,
    ACT_WIN_MIN,
    ACT_WIN_MAX,
    ACT_WIN_CLOSE,
    ACT_HEADER_PLUS,
    ACT_HEADER_BACK,
    ACT_SWITCH_TAB,       /* param: 0=Profiles, 1=Library */
    ACT_TOGGLE_SEARCH,
    ACT_CLEAR_SEARCH,
    ACT_TOGGLE_MENU,
    ACT_MENU_LANG,
    ACT_MENU_SCANNER,
    ACT_MENU_SYSTEM,
    ACT_MENU_SETUP,
    ACT_MENU_ABOUT,

    ACT_OPEN_DETAIL,      /* param: index in items */
    ACT_QUICK_RUN,        /* param: index in items */
    ACT_GOTO_PAGE,        /* param: PageId */

    ACT_DETAIL_RUN,
    ACT_DETAIL_BROWSE_EXE,
    ACT_DETAIL_OPEN_DIR,
    ACT_DETAIL_PATCH_DLLS,
    ACT_DETAIL_DELETE,
    ACT_DETAIL_SCAN,

    ACT_SET_TARGET_OS,    /* param: 0=Win10, 1=Win11 */
    ACT_TOGGLE_IFEO,
    ACT_TOGGLE_FLAG,      /* param: flag bit */
    ACT_SAVE_PROFILE,

    ACT_SCAN_BROWSE,
    ACT_SCAN_FILTER,      /* param: 0=All, 1=Shimmed, 2=Missing */
    ACT_SYS_SYNC_CERTS,
    ACT_SYS_REFRESH,
    ACT_SYS_OPEN_SETUP,
    ACT_SYS_TOGGLE_AUTOBRIDGE,

    /* Create Profile Modal Sheet */
    ACT_MODAL_CANCEL,
    ACT_MODAL_CREATE,
    ACT_MODAL_BROWSE_EXE,
    ACT_MODAL_ENV,        /* param: 0=App, 1=Browser, 2=Gaming */
    ACT_MODAL_OS,         /* param: 0=Win10, 1=Win11 */
    ACT_MODAL_IFEO,
    ACT_ABOUT_CLOSE
};

struct HitZone {
    RectF rect;
    int   action = ACT_NONE;
    int   param  = 0;
};

struct DisplayApp {
    bool         isUserProfile = false;
    std::wstring name;
    std::wstring path;
    std::wstring notes;
    uint32_t     targetOs = WB_TARGET_WIN10_22H2;
    uint32_t     flags    = WB_FLAGS_DEFAULT;
    bool         useIfeo  = false;
    Color        badgeColor = DS::BrandTeal;
    std::wstring glyph;
    HICON        hIcon = nullptr;
};

struct CreateDraft {
    std::wstring exePath;
    std::wstring name;
    int          envPreset = 0;  /* 0=Application, 1=Browser, 2=Gaming */
    uint32_t     targetOs  = WB_TARGET_WIN10_22H2;
    bool         useIfeo   = false;
};

struct MgrState {
    HWND     hwnd         = nullptr;
    WB_LANG  lang         = WB_LANG_TR;
    PageId   page         = PAGE_PROFILES;
    PageId   prevTopPage  = PAGE_PROFILES;
    PageId   backTarget   = PAGE_PROFILES;
    int      selectedIdx  = 0;

    bool     searchOpen   = false;
    std::wstring searchText;

    bool     menuOpen     = false;
    bool     createOpen   = false;
    bool     aboutOpen    = false;
    CreateDraft draft;

    int      scrollY      = 0;
    int      maxScrollY   = 0;
    int      scanFilter   = 0; /* 0=All, 1=Shim, 2=Missing */

    int      hoverIdx     = -1;
    POINT    mousePos     = { -1, -1 };

    std::wstring toastText;
    bool         toastError = false;
    DWORD        toastUntil = 0;

    uint32_t     hostOs     = WB_HOST_WIN10_PLUS;
    uint32_t     deltaMask  = 0;
    int          drvLoaded  = 0;
    WB_CERT_AUDIT certAudit = {};
    std::vector<WB_LOG_ENTRY> logs;

    std::vector<DisplayApp> items;
    winbridge::PeScanReport lastScan;
    bool                    hasScan = false;

    std::vector<HitZone> zones;
};

static MgrState g_S;

static const wchar_t* const kForwarders[31] = {
    L"win32u.dll",
    L"dxcore.dll",
    L"d3d12.dll",
    L"d3d12core.dll",
    L"CoreMessaging.dll",
    L"CoreUIComponents.dll",
    L"WinTypes.dll",
    L"twinapi.appcore.dll",
    L"kernel.appcore.dll",
    L"webauthn.dll",
    L"icu.dll",
    L"icuuc.dll",
    L"icuin.dll",
    L"xaudio2_9.dll",
    L"amsi.dll",
    L"wldp.dll",
    L"edputil.dll",
    L"api-ms-win-core-realtime-l1-1-1.dll",
    L"api-ms-win-core-version-l1-1-1.dll",
    L"api-ms-win-core-libraryloader-l1-2-1.dll",
    L"api-ms-win-core-heap-l2-1-0.dll",
    L"api-ms-win-core-kernel32-legacy-ansi-l1-1-0.dll",
    L"api-ms-win-security-systemfunctions-l1-1-0.dll",
    L"api-ms-win-ntuser-sysparams-l1-1-0.dll",
    L"api-ms-win-core-file-l1-2-2.dll",
    L"conpty.dll",
    L"xaudio2_9redist.dll",
    L"xinput1_4.dll",
    L"XInputUap.dll",
    L"GameInput.dll",
    L"dstorage.dll"
};

/* ============================================================================
 * Utilities & Localization Helper
 * ============================================================================ */
static bool IsTr() { return g_S.lang == WB_LANG_TR; }
static const wchar_t* T(const wchar_t* tr, const wchar_t* en) { return IsTr() ? tr : en; }

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
    return w;
}

static std::wstring ToLower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

static std::wstring GetOwnDir() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p(buf);
    size_t pos = p.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? L"." : p.substr(0, pos);
}

static bool FileExistsW(const std::wstring& p) {
    if (p.empty()) return false;
    DWORD attr = GetFileAttributesW(p.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

static void ShowToast(const std::wstring& msg, bool isErr = false) {
    g_S.toastText  = msg;
    g_S.toastError = isErr;
    g_S.toastUntil = GetTickCount() + 4200;
    if (g_S.hwnd) {
        SetTimer(g_S.hwnd, 77, 4300, nullptr);
        InvalidateRect(g_S.hwnd, nullptr, FALSE);
    }
}

static Color PickBadgeColor(size_t idx) {
    static const Color kPal[] = {
        Color(255,  20, 184, 166), /* Electric Teal */
        Color(255,  16, 185, 129), /* Emerald */
        Color(255,  56, 189, 248), /* Aero Sky */
        Color(255,  99, 102, 241), /* Indigo */
        Color(255, 245, 158,  11), /* Amber */
        Color(255, 236,  72, 153), /* Rose */
        Color(255, 139,  92, 246), /* Violet */
        Color(255, 249, 115,  22)  /* Orange */
    };
    return kPal[idx % (sizeof(kPal) / sizeof(kPal[0]))];
}

static std::wstring MakeGlyph(const std::wstring& name) {
    if (name.empty()) return L"WB";
    std::wstring out;
    out.push_back((wchar_t)towupper(name[0]));
    if (name.size() > 1 && name[1] != L'.') out.push_back((wchar_t)towupper(name[1]));
    return out;
}

static void ClearIcons() {
    for (auto& it : g_S.items) {
        if (it.hIcon) { DestroyIcon(it.hIcon); it.hIcon = nullptr; }
    }
}

static void RefreshDiagnostics() {
    WbInitialize();
    g_S.hostOs    = WbGetHostOs();
    g_S.deltaMask = WbGetActiveDeltaMask();
    g_S.drvLoaded = WbIsKernelDriverAvailable();
    WbInspectRootCaStore(&g_S.certAudit);

    WB_LOG_ENTRY entries[32] = {};
    uint32_t n = WbReadLogRing(entries, 32);
    g_S.logs.assign(entries, entries + n);
}

static void RefreshItems() {
    ClearIcons();
    g_S.items.clear();

    auto profiles = winbridge::ListAppProfiles();
    size_t cIdx = 0;
    for (const auto& p : profiles) {
        DisplayApp d;
        d.isUserProfile = true;
        d.name          = p.exe_name;
        d.path          = p.exe_path;
        d.targetOs      = p.target_os;
        d.flags         = p.flags;
        d.useIfeo       = p.use_ifeo;
        d.badgeColor    = PickBadgeColor(cIdx++);
        d.glyph         = MakeGlyph(p.exe_name);
        d.notes         = p.use_ifeo ? T(L"IFEO Kalıcı Enjeksiyon", L"IFEO Permanent Injection")
                                     : T(L"Taşınabilir Profil", L"Portable Profile");
        if (FileExistsW(p.exe_path)) {
            SHFILEINFOW sfi = {};
            if (SHGetFileInfoW(p.exe_path.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON))
                d.hIcon = sfi.hIcon;
        }
        g_S.items.push_back(std::move(d));
    }

    for (size_t i = 0; i < WB_APPDB_COUNT; ++i) {
        const auto& r = g_WbAppDb[i];
        bool dup = false;
        for (const auto& ex : g_S.items) {
            if (_wcsicmp(ex.name.c_str(), r.exe_name) == 0) { dup = true; break; }
        }
        if (dup) continue;
        DisplayApp d;
        d.isUserProfile = false;
        d.name          = r.exe_name;
        d.notes         = r.notes;
        d.targetOs      = r.target_os;
        d.flags         = r.flags;
        d.useIfeo       = false;
        d.badgeColor    = PickBadgeColor(cIdx++);
        d.glyph         = MakeGlyph(r.exe_name);
        g_S.items.push_back(std::move(d));
    }

    if (g_S.selectedIdx >= (int)g_S.items.size()) g_S.selectedIdx = 0;
}

static bool BrowseForExe(HWND hwnd, std::wstring& outPath, const wchar_t* filter = L"Executables (*.exe)\0*.exe\0All Files (*.*)\0*.*\0") {
    wchar_t fileBuf[MAX_PATH] = {};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = hwnd;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile   = fileBuf;
    ofn.nMaxFile    = MAX_PATH;
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&ofn)) return false;
    outPath = fileBuf;
    return true;
}

static int CountEnabledShims(uint32_t flags) {
    int c = 0;
    const uint32_t bits[] = {
        WB_FLAG_CALLER_AWARE_SPOOF, WB_FLAG_DPI_PMV2, WB_FLAG_WINRT_BRIDGE,
        WB_FLAG_TLS13_BRIDGE, WB_FLAG_DX12_FALLBACK, WB_FLAG_PROPAGATE_CHILDREN
    };
    for (auto b : bits) if (flags & b) ++c;
    return c;
}

static int CountInstalledForwarders() {
    std::wstring dir = GetOwnDir() + L"\\win10_shims\\";
    int n = 0;
    for (int i = 0; i < 31; ++i) {
        if (FileExistsW(dir + kForwarders[i])) ++n;
    }
    return n;
}

static void LaunchViaRunner(const DisplayApp& app) {
    std::wstring target = app.path;
    if (target.empty()) {
        if (!BrowseForExe(g_S.hwnd, target)) return;
    }
    std::wstring runner = GetOwnDir() + L"\\winbridge-run.exe";
    std::wstring args = (app.targetOs == WB_TARGET_WIN11_24H2 ? L"--os=win11 \"" : L"--os=win10 \"") + target + L"\"";
    HINSTANCE res = ShellExecuteW(g_S.hwnd, L"open", runner.c_str(), args.c_str(), nullptr, SW_SHOWNORMAL);
    if ((INT_PTR)res <= 32) {
        ShowToast(T(L"winbridge-run.exe başlatılamadı.", L"Failed to launch winbridge-run.exe."), true);
    } else {
        ShowToast(std::wstring(T(L"Başlatıldı: ", L"Launched: ")) + winbridge::ExtractBaseName(target));
    }
}

static void RunPatchDlls(const DisplayApp& app) {
    std::wstring target = app.path;
    if (target.empty()) {
        if (!BrowseForExe(g_S.hwnd, target)) return;
    }
    std::wstring dir = target;
    size_t pos = dir.find_last_of(L"\\/");
    if (pos != std::wstring::npos) dir = dir.substr(0, pos);

    std::wstring cli = GetOwnDir() + L"\\winbridge-cli.exe";
    std::wstring args = L"patch-dlls \"" + dir + L"\"";
    HINSTANCE res = ShellExecuteW(g_S.hwnd, L"open", cli.c_str(), args.c_str(), nullptr, SW_HIDE);
    if ((INT_PTR)res <= 32) {
        ShowToast(T(L"winbridge-cli.exe çalıştırılamadı.", L"Failed to run winbridge-cli.exe."), true);
    } else {
        ShowToast(std::wstring(T(L"DLL yaması uygulandı (.wb_bak yedekli): ", L"DLL patch applied (.wb_bak saved): ")) + app.name);
    }
}

static void NavigateTo(PageId next, PageId backTo) {
    g_S.menuOpen = false;
    g_S.backTarget = backTo;
    g_S.page = next;
    g_S.scrollY = 0;
    if (next == PAGE_PROFILES || next == PAGE_LIBRARY) {
        g_S.prevTopPage = next;
    }
    InvalidateRect(g_S.hwnd, nullptr, FALSE);
}

/* ============================================================================
 * Drawing Primitives (Libadwaita + WinBridge Design System)
 * ============================================================================ */
static int AddHit(const RectF& r, int action, int param = 0) {
    int idx = (int)g_S.zones.size();
    g_S.zones.push_back({ r, action, param });
    return idx;
}

static bool IsHovered(int hitIdx) {
    return hitIdx >= 0 && hitIdx == g_S.hoverIdx;
}

static void FillRound(Graphics& g, const RectF& r, float rad, const Color& fill) {
    GraphicsPath p;
    WinBridgeDS::AddRoundedRectPath(p, r, rad);
    SolidBrush br(fill);
    g.FillPath(&br, &p);
}

static void StrokeRound(Graphics& g, const RectF& r, float rad, const Color& stroke, float w = 1.0f) {
    GraphicsPath p;
    WinBridgeDS::AddRoundedRectPath(p, r, rad);
    Pen pen(stroke, w);
    g.DrawPath(&pen, &p);
}

static void DrawCardBox(Graphics& g, const RectF& r, float rad = DL::CardRadius) {
    FillRound(g, r, rad, DS::CardSurface);
    StrokeRound(g, r, rad, DS::BorderSubtle, 1.0f);
}

static void DrawTextStr(Graphics& g, const std::wstring& txt, const RectF& r,
                        const Font& f, const Color& col,
                        StringAlignment hAlign = StringAlignmentNear,
                        StringAlignment vAlign = StringAlignmentCenter,
                        bool ellipsis = true) {
    StringFormat sf;
    sf.SetAlignment(hAlign);
    sf.SetLineAlignment(vAlign);
    sf.SetFormatFlags(StringFormatFlagsNoWrap);
    if (ellipsis) sf.SetTrimming(StringTrimmingEllipsisCharacter);
    SolidBrush br(col);
    g.DrawString(txt.c_str(), -1, &f, r, &sf, &br);
}

static void DrawPillTag(Graphics& g, const std::wstring& txt, float x, float y, float h,
                        const Font& f, const Color& bg, const Color& fg, float* outW = nullptr) {
    RectF bb;
    g.MeasureString(txt.c_str(), -1, &f, PointF(0, 0), &bb);
    float w = bb.Width + 16.0f;
    if (w < 46.0f) w = 46.0f;
    RectF r(x, y, w, h);
    FillRound(g, r, h * 0.5f, bg);
    DrawTextStr(g, txt, r, f, fg, StringAlignmentCenter, StringAlignmentCenter, false);
    if (outW) *outW = w;
}

static void DrawChevronRight(Graphics& g, float cx, float cy, const Color& col) {
    Pen p(col, 1.8f);
    p.SetStartCap(LineCapRound);
    p.SetEndCap(LineCapRound);
    p.SetLineJoin(LineJoinRound);
    PointF pts[3] = { {cx - 2.5f, cy - 5.0f}, {cx + 2.5f, cy}, {cx - 2.5f, cy + 5.0f} };
    g.DrawLines(&p, pts, 3);
}

static void DrawChevronLeft(Graphics& g, float cx, float cy, const Color& col) {
    Pen p(col, 1.9f);
    p.SetStartCap(LineCapRound);
    p.SetEndCap(LineCapRound);
    p.SetLineJoin(LineJoinRound);
    PointF pts[3] = { {cx + 2.5f, cy - 5.0f}, {cx - 2.5f, cy}, {cx + 2.5f, cy + 5.0f} };
    g.DrawLines(&p, pts, 3);
}

static void DrawPlayGlyph(Graphics& g, float cx, float cy, float sz, const Color& col) {
    PointF tri[3] = {
        { cx - sz * 0.36f, cy - sz * 0.50f },
        { cx + sz * 0.54f, cy },
        { cx - sz * 0.36f, cy + sz * 0.50f }
    };
    SolidBrush br(col);
    g.FillPolygon(&br, tri, 3);
}

static void DrawFolderIcon(Graphics& g, float cx, float cy, const Color& col) {
    Pen p(col, 1.5f);
    p.SetLineJoin(LineJoinRound);
    PointF pts[6] = {
        { cx - 7.5f, cy - 5.5f },
        { cx - 2.0f, cy - 5.5f },
        { cx - 0.2f, cy - 3.2f },
        { cx + 7.5f, cy - 3.2f },
        { cx + 7.5f, cy + 5.5f },
        { cx - 7.5f, cy + 5.5f }
    };
    g.DrawPolygon(&p, pts, 6);
}

static void DrawTrashIcon(Graphics& g, float cx, float cy, const Color& col) {
    Pen p(col, 1.5f);
    p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
    p.SetLineJoin(LineJoinRound);
    g.DrawLine(&p, cx - 6.5f, cy - 4.2f, cx + 6.5f, cy - 4.2f);
    g.DrawLine(&p, cx - 2.5f, cy - 6.5f, cx + 2.5f, cy - 6.5f);
    PointF body[4] = {
        { cx - 5.0f, cy - 4.2f },
        { cx - 4.0f, cy + 6.0f },
        { cx + 4.0f, cy + 6.0f },
        { cx + 5.0f, cy - 4.2f }
    };
    g.DrawLines(&p, body, 4);
    g.DrawLine(&p, cx - 1.6f, cy - 1.2f, cx - 1.4f, cy + 3.4f);
    g.DrawLine(&p, cx + 1.6f, cy - 1.2f, cx + 1.4f, cy + 3.4f);
}

static void DrawAdwSwitch(Graphics& g, const RectF& r, bool on, bool hov) {
    Color track = on ? (hov ? DS::BrandTealHover : DS::BrandTeal)
                     : (hov ? Color(255, 80, 88, 102) : DS::SwitchOffTrack);
    FillRound(g, r, r.Height * 0.5f, track);
    float knobD = r.Height - 6.0f;
    float kx = on ? (r.X + r.Width - knobD - 3.0f) : (r.X + 3.0f);
    SolidBrush kb(DS::SwitchKnob);
    g.FillEllipse(&kb, kx, r.Y + 3.0f, knobD, knobD);
}

static void DrawAppBadge(Graphics& g, const DisplayApp& app, const RectF& r, const Font& fGlyph) {
    if (app.hIcon) {
        FillRound(g, r, r.Width * 0.24f, Color(255, 29, 32, 38));
        StrokeRound(g, r, r.Width * 0.24f, DS::BorderSubtle, 1.0f);
        HDC hdc = g.GetHDC();
        int pad = (int)(r.Width * 0.16f);
        DrawIconEx(hdc, (int)r.X + pad, (int)r.Y + pad, app.hIcon,
                   (int)r.Width - pad * 2, (int)r.Height - pad * 2, 0, nullptr, DI_NORMAL);
        g.ReleaseHDC(hdc);
    } else {
        LinearGradientBrush br(PointF(r.X, r.Y), PointF(r.X + r.Width, r.Y + r.Height),
                               app.badgeColor, Color(255, 22, 26, 34));
        GraphicsPath p;
        WinBridgeDS::AddRoundedRectPath(p, r, r.Width * 0.24f);
        g.FillPath(&br, &p);
        StrokeRound(g, r, r.Width * 0.24f, Color(45, 255, 255, 255), 1.0f);
        DrawTextStr(g, app.glyph, r, fGlyph, Color(255, 255, 255, 255),
                    StringAlignmentCenter, StringAlignmentCenter, false);
    }
}

/* ============================================================================
 * Headerbar Renderer (Bottles Exact Anatomy, 52px)
 * ============================================================================ */
static void PaintHeaderBar(Graphics& g, int W, const Font& fBold, const Font& fTab) {
    RectF hdr(0, 0, (float)W, DL::HeaderHeight);
    SolidBrush hBr(DS::HeaderBg);
    g.FillRectangle(&hBr, hdr);

    Pen divPen(DS::HeaderDivider, 1.0f);
    g.DrawLine(&divPen, 0.0f, DL::HeaderHeight - 0.5f, (float)W, DL::HeaderHeight - 0.5f);

    bool isTop = (g_S.page == PAGE_PROFILES || g_S.page == PAGE_LIBRARY);

    /* Left Controls: [+] + Logo on Top-Level, OR [< Back] pill on Drill-Down */
    if (isTop) {
        RectF plusR(14.0f, 10.0f, 32.0f, 32.0f);
        int hPlus = AddHit(plusR, ACT_HEADER_PLUS);
        FillRound(g, plusR, 8.0f, IsHovered(hPlus) ? DS::HeaderBtnHov : DS::HeaderBtnBg);
        Pen pp(DS::TextPrimary, 2.0f);
        pp.SetStartCap(LineCapRound); pp.SetEndCap(LineCapRound);
        float cx = plusR.X + 16.0f, cy = plusR.Y + 16.0f;
        g.DrawLine(&pp, cx - 5.5f, cy, cx + 5.5f, cy);
        g.DrawLine(&pp, cx, cy - 5.5f, cx, cy + 5.5f);

        /* Subtle WinBridge Logo Mark next to [+] */
        RectF logoR(54.0f, 12.0f, 28.0f, 28.0f);
        WinBridgeDS::DrawWinBridgeLogo(g, logoR);
        AddHit(logoR, ACT_MENU_ABOUT);
    } else {
        RectF backR(14.0f, 10.0f, 84.0f, 32.0f);
        int hBack = AddHit(backR, ACT_HEADER_BACK);
        FillRound(g, backR, 8.0f, IsHovered(hBack) ? DS::HeaderBtnHov : DS::HeaderBtnBg);
        DrawChevronLeft(g, backR.X + 18.0f, backR.Y + 16.0f, DS::TextPrimary);
        DrawTextStr(g, T(L"Geri", L"Back"), RectF(backR.X + 26.0f, backR.Y, backR.Width - 32.0f, backR.Height),
                    fTab, DS::TextPrimary, StringAlignmentCenter, StringAlignmentCenter, false);
    }

    /* Center: Exact Bottles 2-Tab View Switcher OR Bold Page Title */
    if (isTop) {
        float swW = 248.0f, swH = 34.0f;
        float swX = ((float)W - swW) * 0.5f;
        float swY = (DL::HeaderHeight - swH) * 0.5f;
        RectF track(swX, swY, swW, swH);
        FillRound(g, track, 10.0f, DS::SwitcherTrack);
        StrokeRound(g, track, 10.0f, DS::BorderSubtle, 1.0f);

        const wchar_t* tabs[2] = { T(L"Profiller", L"Profiles"), T(L"Kütüphane", L"Library") };
        float segW = (swW - 6.0f) * 0.5f;
        for (int i = 0; i < 2; ++i) {
            RectF seg(swX + 3.0f + i * segW, swY + 3.0f, segW, swH - 6.0f);
            int hit = AddHit(seg, ACT_SWITCH_TAB, i);
            bool active = (i == 0 && g_S.page == PAGE_PROFILES) || (i == 1 && g_S.page == PAGE_LIBRARY);
            if (active) {
                FillRound(g, seg, 7.5f, DS::SwitcherActive);
                StrokeRound(g, seg, 7.5f, Color(28, 255, 255, 255), 1.0f);
            } else if (IsHovered(hit)) {
                FillRound(g, seg, 7.5f, Color(20, 255, 255, 255));
            }
            /* Subtle accent dot on active tab */
            if (active) {
                SolidBrush dot(DS::BrandTeal);
                g.FillEllipse(&dot, seg.X + 14.0f, seg.Y + seg.Height * 0.5f - 3.0f, 6.0f, 6.0f);
            }
            DrawTextStr(g, tabs[i], RectF(seg.X + (active ? 10.0f : 0.0f), seg.Y, seg.Width - (active ? 8.0f : 0.0f), seg.Height),
                        fTab, active ? DS::TextPrimary : DS::TextSecondary,
                        StringAlignmentCenter, StringAlignmentCenter, false);
        }
    } else {
        std::wstring title = L"WinBridge";
        if (g_S.page == PAGE_DETAIL && g_S.selectedIdx < (int)g_S.items.size())
            title = g_S.items[g_S.selectedIdx].name;
        else if (g_S.page == PAGE_SETTINGS) title = T(L"Profil Ayarları", L"Profile Settings");
        else if (g_S.page == PAGE_SHIMS)    title = T(L"Shim'ler ve Forwarder'lar", L"Shims & Forwarders");
        else if (g_S.page == PAGE_SCANNER)  title = T(L"PE Bağımlılık Tarayıcı", L"PE Dependency Scanner");
        else if (g_S.page == PAGE_SYSTEM)   title = T(L"Sistem, Sürücü & 2026 Sertifikaları", L"System, Driver & 2026 Certs");

        DrawTextStr(g, title, RectF(120.0f, 0.0f, (float)W - 260.0f, DL::HeaderHeight),
                    fBold, DS::TextPrimary, StringAlignmentCenter, StringAlignmentCenter);
    }

    /* Right Controls: [Search] [≡ Menu] | [−] [□] [×] */
    float rx = (float)W - 14.0f;

    /* Close circle */
    rx -= 28.0f;
    RectF rClose(rx, 12.0f, 28.0f, 28.0f);
    int hClose = AddHit(rClose, ACT_WIN_CLOSE);
    FillRound(g, rClose, 14.0f, IsHovered(hClose) ? DS::CloseRed : DS::HeaderBtnBg);
    Pen xPen(DS::TextPrimary, 1.5f);
    g.DrawLine(&xPen, rClose.X + 10.0f, rClose.Y + 10.0f, rClose.X + 18.0f, rClose.Y + 18.0f);
    g.DrawLine(&xPen, rClose.X + 18.0f, rClose.Y + 10.0f, rClose.X + 10.0f, rClose.Y + 18.0f);

    /* Maximize circle */
    rx -= 34.0f;
    RectF rMax(rx, 12.0f, 28.0f, 28.0f);
    int hMax = AddHit(rMax, ACT_WIN_MAX);
    FillRound(g, rMax, 14.0f, IsHovered(hMax) ? DS::HeaderBtnHov : Color(0, 0, 0, 0));
    Pen mPen(DS::TextSecondary, 1.4f);
    g.DrawRectangle(&mPen, rMax.X + 10.0f, rMax.Y + 10.0f, 8.0f, 8.0f);

    /* Minimize circle */
    rx -= 32.0f;
    RectF rMin(rx, 12.0f, 28.0f, 28.0f);
    int hMin = AddHit(rMin, ACT_WIN_MIN);
    FillRound(g, rMin, 14.0f, IsHovered(hMin) ? DS::HeaderBtnHov : Color(0, 0, 0, 0));
    g.DrawLine(&mPen, rMin.X + 9.5f, rMin.Y + 15.0f, rMin.X + 18.5f, rMin.Y + 15.0f);

    /* Subtle divider */
    rx -= 10.0f;
    g.DrawLine(&divPen, rx, 15.0f, rx, 37.0f);

    /* Hamburger ≡ menu */
    rx -= 38.0f;
    RectF rMenu(rx, 10.0f, 32.0f, 32.0f);
    int hMenu = AddHit(rMenu, ACT_TOGGLE_MENU);
    FillRound(g, rMenu, 8.0f, (g_S.menuOpen || IsHovered(hMenu)) ? DS::HeaderBtnHov : Color(0, 0, 0, 0));
    Pen hamPen(DS::TextPrimary, 1.6f);
    hamPen.SetStartCap(LineCapRound); hamPen.SetEndCap(LineCapRound);
    for (int i = -1; i <= 1; ++i) {
        float ly = rMenu.Y + 16.0f + i * 4.5f;
        g.DrawLine(&hamPen, rMenu.X + 9.5f, ly, rMenu.X + 22.5f, ly);
    }

    /* Search icon on Top-Level views */
    if (isTop) {
        rx -= 36.0f;
        RectF rSrch(rx, 10.0f, 32.0f, 32.0f);
        int hSrch = AddHit(rSrch, ACT_TOGGLE_SEARCH);
        FillRound(g, rSrch, 8.0f, g_S.searchOpen ? DS::PillTealBg : (IsHovered(hSrch) ? DS::HeaderBtnHov : Color(0, 0, 0, 0)));
        Pen sPen(g_S.searchOpen ? DS::BrandTeal : DS::TextPrimary, 1.6f);
        g.DrawEllipse(&sPen, rSrch.X + 9.5f, rSrch.Y + 9.5f, 10.0f, 10.0f);
        g.DrawLine(&sPen, rSrch.X + 18.0f, rSrch.Y + 18.0f, rSrch.X + 22.5f, rSrch.Y + 22.5f);
    }
}

/* ============================================================================
 * Helper: Centered Column Geometry
 * ============================================================================ */
static void GetColBounds(int W, float& colX, float& colW) {
    colW = (float)W - DL::ColumnPadX * 2.0f;
    if (colW > DL::ColumnMaxW) colW = DL::ColumnMaxW;
    colX = ((float)W - colW) * 0.5f;
}

/* ============================================================================
 * Page 1: PROFILES (Bottles Main Screen — Stacked Grouped Cards)
 * ============================================================================ */
static float PaintProfilesPage(Graphics& g, float colX, float colW, float y,
                               const Font& fSec, const Font& fRow, const Font& fSub, const Font& fTiny) {
    /* Optional Search Bar */
    if (g_S.searchOpen) {
        RectF sb(colX, y, colW, 38.0f);
        FillRound(g, sb, 10.0f, DS::InputWell);
        StrokeRound(g, sb, 10.0f, DS::BrandTeal, 1.2f);
        std::wstring disp = g_S.searchText.empty()
            ? T(L"Profil veya uygulama ara... (yazmaya başla)", L"Search profiles or apps... (start typing)")
            : g_S.searchText + L"|";
        DrawTextStr(g, disp, RectF(sb.X + 14.0f, sb.Y, sb.Width - 48.0f, sb.Height),
                    fSub, g_S.searchText.empty() ? DS::TextMuted : DS::TextPrimary);
        if (!g_S.searchText.empty()) {
            RectF clr(sb.X + sb.Width - 32.0f, sb.Y + 7.0f, 24.0f, 24.0f);
            int hc = AddHit(clr, ACT_CLEAR_SEARCH);
            FillRound(g, clr, 12.0f, IsHovered(hc) ? DS::HeaderBtnHov : DS::HeaderBtnBg);
            DrawTextStr(g, L"×", clr, fSub, DS::TextPrimary, StringAlignmentCenter, StringAlignmentCenter, false);
        }
        y += 52.0f;
    }

    std::wstring needle = ToLower(g_S.searchText);
    std::vector<int> userIdx, presetIdx;
    for (int i = 0; i < (int)g_S.items.size(); ++i) {
        if (!needle.empty()) {
            std::wstring nm = ToLower(g_S.items[i].name);
            std::wstring nt = ToLower(g_S.items[i].notes);
            if (nm.find(needle) == std::wstring::npos && nt.find(needle) == std::wstring::npos) continue;
        }
        if (g_S.items[i].isUserProfile) userIdx.push_back(i);
        else presetIdx.push_back(i);
    }

    /* Section 1: User Profiles */
    DrawTextStr(g, T(L"Profillerim", L"Your Profiles"), RectF(colX + 4.0f, y, colW, 22.0f), fSec, DS::TextSecondary);
    y += 28.0f;

    if (userIdx.empty()) {
        RectF emptyC(colX, y, colW, 92.0f);
        DrawCardBox(g, emptyC);
        DrawTextStr(g, T(L"Henüz kayıtlı uygulama profilin yok", L"No custom app profiles yet"),
                    RectF(colX + 20.0f, y + 18.0f, colW - 190.0f, 24.0f), fRow, DS::TextPrimary);
        DrawTextStr(g, T(L"Sol üstteki + butonundan bir Win10/11 uygulaması ekle veya aşağıdaki hazır şablonları kullan.",
                         L"Click + in the top-left to add a Win10/11 executable, or pick a curated preset below."),
                    RectF(colX + 20.0f, y + 44.0f, colW - 200.0f, 34.0f), fSub, DS::TextMuted);
        RectF addBtn(colX + colW - 156.0f, y + 28.0f, 136.0f, 36.0f);
        int hAdd = AddHit(addBtn, ACT_HEADER_PLUS);
        FillRound(g, addBtn, 18.0f, IsHovered(hAdd) ? DS::BrandTealHover : DS::BrandTeal);
        DrawTextStr(g, T(L"+ Yeni Profil", L"+ New Profile"), addBtn, fRow, DS::TextOnAccent,
                    StringAlignmentCenter, StringAlignmentCenter, false);
        y += 112.0f;
    } else {
        float rowH = 62.0f;
        RectF grp(colX, y, colW, rowH * (float)userIdx.size());
        DrawCardBox(g, grp);
        Pen divPen(DS::RowDivider, 1.0f);

        for (size_t k = 0; k < userIdx.size(); ++k) {
            int idx = userIdx[k];
            const auto& app = g_S.items[idx];
            RectF rr(colX, y + k * rowH, colW, rowH);
            int hRow = AddHit(RectF(rr.X, rr.Y, rr.Width - 62.0f, rr.Height), ACT_OPEN_DETAIL, idx);
            if (IsHovered(hRow)) FillRound(g, RectF(rr.X + 2, rr.Y + 2, rr.Width - 4, rr.Height - 4), 10.0f, DS::CardHover);
            if (k > 0) g.DrawLine(&divPen, colX + 16.0f, rr.Y, colX + colW - 16.0f, rr.Y);

            DrawAppBadge(g, app, RectF(rr.X + 14.0f, rr.Y + 12.0f, 38.0f, 38.0f), fSec);
            DrawTextStr(g, app.name, RectF(rr.X + 64.0f, rr.Y + 11.0f, rr.Width - 265.0f, 22.0f), fRow, DS::TextPrimary);

            std::wstring sub = (app.targetOs == WB_TARGET_WIN11_24H2 ? L"Win11 24H2" : L"Win10 22H2");
            sub += L" • ";
            sub += std::to_wstring(CountEnabledShims(app.flags)) + L" Shim";
            sub += app.useIfeo ? T(L" • IFEO", L" • IFEO") : T(L" • Taşınabilir", L" • Portable");
            DrawTextStr(g, sub, RectF(rr.X + 64.0f, rr.Y + 34.0f, rr.Width - 265.0f, 18.0f), fSub, DS::TextSecondary);

            /* Status Pill */
            DrawPillTag(g, app.useIfeo ? L"IFEO" : T(L"Hazır", L"Ready"),
                        rr.X + rr.Width - 144.0f, rr.Y + 19.0f, 24.0f, fTiny,
                        app.useIfeo ? DS::PillEmeraldBg : DS::PillTealBg,
                        app.useIfeo ? DS::BrandEmerald : DS::BrandTeal);

            /* Quick Run Circle */
            RectF runBtn(rr.X + rr.Width - 78.0f, rr.Y + 15.0f, 32.0f, 32.0f);
            int hRun = AddHit(runBtn, ACT_QUICK_RUN, idx);
            FillRound(g, runBtn, 16.0f, IsHovered(hRun) ? DS::BrandTeal : DS::HeaderBtnBg);
            DrawPlayGlyph(g, runBtn.X + 16.5f, runBtn.Y + 16.0f, 9.0f, IsHovered(hRun) ? DS::TextOnAccent : DS::TextPrimary);

            /* Right Chevron */
            DrawChevronRight(g, rr.X + rr.Width - 24.0f, rr.Y + 31.0f, DS::TextMuted);
        }
        y += grp.Height + DL::SectionGap;
    }

    /* Section 2: Curated WinBridge Presets (AppDB) */
    if (!presetIdx.empty()) {
        DrawTextStr(g, T(L"Doğrulanmış Uygulama Şablonları (AppDB)", L"Verified App Presets (AppDB)"),
                    RectF(colX + 4.0f, y, colW, 22.0f), fSec, DS::TextSecondary);
        y += 28.0f;

        float rowH = 58.0f;
        int showN = (int)presetIdx.size();
        RectF grp(colX, y, colW, rowH * (float)showN);
        DrawCardBox(g, grp);
        Pen divPen(DS::RowDivider, 1.0f);

        for (int k = 0; k < showN; ++k) {
            int idx = presetIdx[k];
            const auto& app = g_S.items[idx];
            RectF rr(colX, y + k * rowH, colW, rowH);
            int hRow = AddHit(rr, ACT_OPEN_DETAIL, idx);
            if (IsHovered(hRow)) FillRound(g, RectF(rr.X + 2, rr.Y + 2, rr.Width - 4, rr.Height - 4), 10.0f, DS::CardHover);
            if (k > 0) g.DrawLine(&divPen, colX + 16.0f, rr.Y, colX + colW - 16.0f, rr.Y);

            DrawAppBadge(g, app, RectF(rr.X + 14.0f, rr.Y + 11.0f, 36.0f, 36.0f), fSec);
            DrawTextStr(g, app.name, RectF(rr.X + 62.0f, rr.Y + 9.0f, rr.Width - 210.0f, 22.0f), fRow, DS::TextPrimary);
            DrawTextStr(g, app.notes, RectF(rr.X + 62.0f, rr.Y + 31.0f, rr.Width - 210.0f, 18.0f), fSub, DS::TextSecondary);

            DrawPillTag(g, app.targetOs == WB_TARGET_WIN11_24H2 ? L"Win11" : L"Win10",
                        rr.X + rr.Width - 114.0f, rr.Y + 17.0f, 24.0f, fTiny,
                        app.targetOs == WB_TARGET_WIN11_24H2 ? DS::PillSkyBg : DS::PillTealBg,
                        app.targetOs == WB_TARGET_WIN11_24H2 ? DS::BrandSky : DS::BrandTeal);
            DrawChevronRight(g, rr.X + rr.Width - 24.0f, rr.Y + 29.0f, DS::TextMuted);
        }
        y += grp.Height + DL::SectionGap;
    }

    /* Section 3: System & Tools Quick Drill-Downs */
    DrawTextStr(g, T(L"Araçlar ve Sistem", L"Tools & System"), RectF(colX + 4.0f, y, colW, 22.0f), fSec, DS::TextSecondary);
    y += 28.0f;

    RectF sysCard(colX, y, colW, 116.0f);
    DrawCardBox(g, sysCard);
    Pen divPen(DS::RowDivider, 1.0f);

    /* Row A: PE Scanner */
    RectF rScan(colX, y, colW, 58.0f);
    int hSc = AddHit(rScan, ACT_GOTO_PAGE, PAGE_SCANNER);
    if (IsHovered(hSc)) FillRound(g, RectF(rScan.X + 2, rScan.Y + 2, rScan.Width - 4, rScan.Height - 4), 10.0f, DS::CardHover);
    DrawTextStr(g, T(L"PE Bağımlılık Tarayıcı", L"PE Dependency Scanner"),
                RectF(colX + 18.0f, y + 10.0f, colW - 150.0f, 21.0f), fRow, DS::TextPrimary);
    DrawTextStr(g, T(L"Herhangi bir .exe / .dll içindeki eksik Win10/11 API'lerini anında analiz et",
                     L"Analyze missing Win10/11 imports inside any .exe or .dll"),
                RectF(colX + 18.0f, y + 32.0f, colW - 150.0f, 18.0f), fSub, DS::TextSecondary);
    DrawChevronRight(g, colX + colW - 24.0f, y + 29.0f, DS::TextMuted);

    /* Row B: System & Certs */
    g.DrawLine(&divPen, colX + 16.0f, y + 58.0f, colX + colW - 16.0f, y + 58.0f);
    RectF rSys(colX, y + 58.0f, colW, 58.0f);
    int hSy = AddHit(rSys, ACT_GOTO_PAGE, PAGE_SYSTEM);
    if (IsHovered(hSy)) FillRound(g, RectF(rSys.X + 2, rSys.Y + 2, rSys.Width - 4, rSys.Height - 4), 10.0f, DS::CardHover);
    DrawTextStr(g, T(L"Sistem, Sürücü ve 2026 Sertifikaları", L"System, Driver & 2026 Certificates"),
                RectF(colX + 18.0f, y + 68.0f, colW - 200.0f, 21.0f), fRow, DS::TextPrimary);
    std::wstring hostStr = (g_S.hostOs == WB_HOST_WIN7_SP1) ? L"Win7 SP1"
                         : (g_S.hostOs == WB_HOST_WIN81)    ? L"Win8.1 Pro" : L"Win10/11";
    std::wstring sysSub = hostStr + L" • " + std::to_wstring(CountInstalledForwarders()) + L"/31 Forwarder • 891 ApiSets • "
                        + (g_S.drvLoaded ? T(L"Sürücü Aktif", L"Driver Active") : T(L"User-Mode", L"User-Mode"));
    DrawTextStr(g, sysSub, RectF(colX + 18.0f, y + 90.0f, colW - 200.0f, 18.0f), fSub, DS::TextSecondary);
    DrawPillTag(g, L"v" WINBRIDGE_VERSION_STR_W, colX + colW - 108.0f, y + 75.0f, 24.0f, fTiny, DS::PillEmeraldBg, DS::BrandEmerald);
    DrawChevronRight(g, colX + colW - 24.0f, y + 87.0f, DS::TextMuted);

    return y + 140.0f;
}

/* ============================================================================
 * Page 2: LIBRARY (Bottles Library — Direct Launch Cards)
 * ============================================================================ */
static float PaintLibraryPage(Graphics& g, float colX, float colW, float y,
                              const Font& fSec, const Font& fRow, const Font& fSub, const Font& fTiny) {
    DrawTextStr(g, T(L"Hızlı Başlatma Kütüphanesi", L"Quick Launch Library"),
                RectF(colX + 4.0f, y, colW, 22.0f), fSec, DS::TextSecondary);
    y += 28.0f;

    std::wstring needle = ToLower(g_S.searchText);
    std::vector<int> runnable;
    for (int i = 0; i < (int)g_S.items.size(); ++i) {
        if (!g_S.items[i].isUserProfile) continue;
        if (!needle.empty() && ToLower(g_S.items[i].name).find(needle) == std::wstring::npos) continue;
        runnable.push_back(i);
    }

    if (runnable.empty()) {
        RectF c(colX, y, colW, 176.0f);
        DrawCardBox(g, c);
        WinBridgeDS::DrawWinBridgeLogo(g, RectF(colX + colW * 0.5f - 26.0f, y + 20.0f, 52.0f, 52.0f));
        DrawTextStr(g, T(L"Kütüphane Boş", L"Your Library is Empty"),
                    RectF(colX + 20.0f, y + 82.0f, colW - 40.0f, 24.0f), fRow, DS::TextPrimary, StringAlignmentCenter);
        DrawTextStr(g, T(L"Eklediğin her Windows 10/11 uygulaması burada tek tıkla başlatılabilir olarak görünür.",
                         L"Every Windows 10/11 app you add appears here for instant one-click launching."),
                    RectF(colX + 36.0f, y + 108.0f, colW - 72.0f, 20.0f), fSub, DS::TextSecondary, StringAlignmentCenter);
        RectF btn(colX + colW * 0.5f - 84.0f, y + 132.0f, 168.0f, 34.0f);
        int hb = AddHit(btn, ACT_HEADER_PLUS);
        FillRound(g, btn, 17.0f, IsHovered(hb) ? DS::BrandTealHover : DS::BrandTeal);
        DrawTextStr(g, T(L"+ Uygulama Ekle", L"+ Add Application"), btn, fRow, DS::TextOnAccent,
                    StringAlignmentCenter, StringAlignmentCenter, false);
        return y + 204.0f;
    }

    float rowH = 68.0f;
    RectF card(colX, y, colW, rowH * (float)runnable.size());
    DrawCardBox(g, card);
    Pen divPen(DS::RowDivider, 1.0f);

    for (size_t k = 0; k < runnable.size(); ++k) {
        int idx = runnable[k];
        const auto& app = g_S.items[idx];
        RectF rr(colX, y + k * rowH, colW, rowH);
        int hRow = AddHit(RectF(rr.X, rr.Y, rr.Width - 130.0f, rr.Height), ACT_OPEN_DETAIL, idx);
        if (IsHovered(hRow)) FillRound(g, RectF(rr.X + 2, rr.Y + 2, rr.Width - 4, rr.Height - 4), 10.0f, DS::CardHover);
        if (k > 0) g.DrawLine(&divPen, colX + 16.0f, rr.Y, colX + colW - 16.0f, rr.Y);

        DrawAppBadge(g, app, RectF(rr.X + 14.0f, rr.Y + 14.0f, 40.0f, 40.0f), fSec);
        DrawTextStr(g, app.name, RectF(rr.X + 66.0f, rr.Y + 13.0f, rr.Width - 210.0f, 22.0f), fRow, DS::TextPrimary);
        DrawTextStr(g, app.path.empty() ? app.notes : app.path,
                    RectF(rr.X + 66.0f, rr.Y + 37.0f, rr.Width - 210.0f, 18.0f), fTiny, DS::TextMuted);

        RectF playPill(rr.X + rr.Width - 116.0f, rr.Y + 17.0f, 100.0f, 34.0f);
        int hp = AddHit(playPill, ACT_QUICK_RUN, idx);
        FillRound(g, playPill, 17.0f, IsHovered(hp) ? DS::BrandTealHover : DS::BrandTeal);
        DrawPlayGlyph(g, playPill.X + 22.0f, playPill.Y + 17.0f, 9.0f, DS::TextOnAccent);
        DrawTextStr(g, T(L"Başlat", L"Launch"), RectF(playPill.X + 26.0f, playPill.Y, playPill.Width - 30.0f, playPill.Height),
                    fRow, DS::TextOnAccent, StringAlignmentCenter, StringAlignmentCenter, false);
    }
    return y + card.Height + 30.0f;
}

/* ============================================================================
 * Page 3: PROFILE DETAIL (EXACT Bottles Detail Screen!)
 * ============================================================================ */
static float PaintDetailPage(Graphics& g, float colX, float colW, float y,
                             const Font& fHero, const Font& fSec, const Font& fRow, const Font& fSub, const Font& fTiny) {
    if (g_S.items.empty()) return y;
    const auto& app = g_S.items[g_S.selectedIdx];

    /* 1. Centered Bottles Hero Header */
    DrawAppBadge(g, app, RectF(colX + colW * 0.5f - 30.0f, y, 60.0f, 60.0f), fHero);
    y += 70.0f;

    DrawTextStr(g, app.name, RectF(colX, y, colW, 34.0f), fHero, DS::TextPrimary, StringAlignmentCenter);
    y += 34.0f;

    std::wstring meta = (app.targetOs == WB_TARGET_WIN11_24H2 ? L"Win11 24H2 (26100)" : L"Win10 22H2 (19045)");
    meta += L"  •  " + std::to_wstring(CountEnabledShims(app.flags)) + L"/6 Shim  •  ";
    meta += std::to_wstring(CountInstalledForwarders()) + L" Forwarder";
    if (app.useIfeo) meta += L"  •  IFEO";
    DrawTextStr(g, meta, RectF(colX, y, colW, 22.0f), fSub, DS::TextSecondary, StringAlignmentCenter);
    y += 32.0f;

    /* Big Centered Electric Teal Primary Pill: [ ▶ Run Executable... ] + circular icons */
    float primaryW = 216.0f, btnH = 40.0f;
    float totalRowW = primaryW + 10.0f + 40.0f + 8.0f + 40.0f;
    float bx = colX + (colW - totalRowW) * 0.5f;

    RectF rRun(bx, y, primaryW, btnH);
    int hRun = AddHit(rRun, ACT_DETAIL_RUN);
    FillRound(g, rRun, 20.0f, IsHovered(hRun) ? DS::BrandTealHover : DS::BrandTeal);
    DrawPlayGlyph(g, rRun.X + 26.0f, rRun.Y + 20.0f, 10.0f, DS::TextOnAccent);
    DrawTextStr(g, T(L"Uygulamayı Çalıştır...", L"Run Executable..."),
                RectF(rRun.X + 34.0f, rRun.Y, rRun.Width - 42.0f, rRun.Height),
                fRow, DS::TextOnAccent, StringAlignmentCenter, StringAlignmentCenter, false);

    /* Circular Folder button (crisp vector icon — zero emoji font dependency on Win7/8.1) */
    RectF rDir(bx + primaryW + 10.0f, y, 40.0f, 40.0f);
    int hDir = AddHit(rDir, ACT_DETAIL_OPEN_DIR);
    FillRound(g, rDir, 20.0f, IsHovered(hDir) ? DS::CardHover : DS::CardSurface);
    StrokeRound(g, rDir, 20.0f, DS::BorderSubtle, 1.0f);
    DrawFolderIcon(g, rDir.X + 20.0f, rDir.Y + 20.5f, DS::TextPrimary);

    /* Circular Delete / Remove button (crisp vector trash icon) */
    RectF rDel(bx + primaryW + 58.0f, y, 40.0f, 40.0f);
    int hDel = AddHit(rDel, ACT_DETAIL_DELETE);
    FillRound(g, rDel, 20.0f, IsHovered(hDel) ? DS::PillDangerBg : DS::CardSurface);
    StrokeRound(g, rDel, 20.0f, IsHovered(hDel) ? DS::Danger : DS::BorderSubtle, 1.0f);
    DrawTrashIcon(g, rDel.X + 20.0f, rDel.Y + 20.5f, IsHovered(hDel) ? DS::Danger : DS::TextSecondary);

    y += 62.0f;

    /* 2. Programs Card (Exact Bottles Layout) */
    DrawTextStr(g, T(L"Program", L"Programs"), RectF(colX + 4.0f, y, colW, 22.0f), fSec, DS::TextSecondary);
    y += 26.0f;

    RectF progCard(colX, y, colW, 108.0f);
    DrawCardBox(g, progCard);
    Pen divPen(DS::RowDivider, 1.0f);

    /* Top row: Executable path + Patch DLLs button */
    DrawTextStr(g, app.name, RectF(colX + 18.0f, y + 11.0f, colW - 180.0f, 20.0f), fRow, DS::TextPrimary);
    DrawTextStr(g, app.path.empty() ? T(L"Henüz .exe bağlanmadı — aşağıdan seç", L"No .exe bound yet — browse below") : app.path,
                RectF(colX + 18.0f, y + 32.0f, colW - 180.0f, 18.0f), fTiny, DS::TextMuted);

    RectF patchBtn(colX + colW - 122.0f, y + 15.0f, 106.0f, 30.0f);
    int hPatch = AddHit(patchBtn, ACT_DETAIL_PATCH_DLLS);
    FillRound(g, patchBtn, 8.0f, IsHovered(hPatch) ? DS::HeaderBtnHov : DS::HeaderBtnBg);
    DrawTextStr(g, T(L"DLL Yama", L"Patch DLLs"), patchBtn, fTiny, DS::BrandTeal,
                StringAlignmentCenter, StringAlignmentCenter, false);

    /* Bottom Split Row (Exact Bottles "+ Add Shortcuts..." | "Scan PE") */
    g.DrawLine(&divPen, colX, y + 60.0f, colX + colW, y + 60.0f);
    float halfW = colW * 0.5f;
    g.DrawLine(&divPen, colX + halfW, y + 60.0f, colX + halfW, y + 108.0f);

    RectF splitL(colX, y + 60.0f, halfW, 48.0f);
    int hSL = AddHit(splitL, ACT_DETAIL_BROWSE_EXE);
    if (IsHovered(hSL)) FillRound(g, RectF(splitL.X + 2, splitL.Y + 2, splitL.Width - 4, splitL.Height - 4), 8.0f, DS::CardHover);
    DrawTextStr(g, T(L"+ Çalıştırılabilir Seç...", L"+ Bind Executable..."), splitL, fSub, DS::TextPrimary,
                StringAlignmentCenter, StringAlignmentCenter, false);

    RectF splitR(colX + halfW, y + 60.0f, halfW, 48.0f);
    int hSR = AddHit(splitR, ACT_DETAIL_SCAN);
    if (IsHovered(hSR)) FillRound(g, RectF(splitR.X + 2, splitR.Y + 2, splitR.Width - 4, splitR.Height - 4), 8.0f, DS::CardHover);
    DrawTextStr(g, T(L"PE Bağımlılıklarını Tara", L"Scan PE Imports"), splitR, fSub, DS::BrandTeal,
                StringAlignmentCenter, StringAlignmentCenter, false);

    y += 130.0f;

    /* 3. Options Card (Exact Bottles Drill-Down ActionRows) */
    DrawTextStr(g, T(L"Seçenekler", L"Options"), RectF(colX + 4.0f, y, colW, 22.0f), fSec, DS::TextSecondary);
    y += 26.0f;

    struct OptRow { const wchar_t* title; const wchar_t* sub; PageId target; const wchar_t* badge; };
    OptRow opts[4] = {
        { T(L"Ayarlar", L"Settings"),
          T(L"Hedef Windows sürümü, IFEO enjeksiyonu, Qt6 GDI & .NET NLS", L"Target Windows version, IFEO injection, Qt6 GDI & .NET NLS"),
          PAGE_SETTINGS, app.targetOs == WB_TARGET_WIN11_24H2 ? L"Win11" : L"Win10" },
        { T(L"Shim'ler ve Forwarder'lar", L"Shims & Forwarders"),
          T(L"7 modüler Win10/11 çeviri modülü, 891 ApiSet ve 31 Win10 DLL", L"7 modular Win10/11 shims, 891 ApiSets & 31 Win10 DLLs"),
          PAGE_SHIMS, L"7 + 31" },
        { T(L"PE Bağımlılık Tarayıcı", L"PE Dependency Scanner"),
          T(L"Eksik Win10/11 dışa aktarımlarını ve Win7/8.1 skorunu gör", L"Inspect missing Win10/11 exports and Win7/8.1 score"),
          PAGE_SCANNER, nullptr },
        { T(L"Sistem, Sürücü ve 2026 Sertifikaları", L"System, Driver & 2026 Certs"),
          T(L"winbridge.sys kernel sürücüsü, TLS 1.3 kök sertifikaları ve .wblog", L"winbridge.sys kernel driver, TLS 1.3 root CAs & .wblog"),
          PAGE_SYSTEM, nullptr }
    };

    float optH = 58.0f;
    RectF optCard(colX, y, colW, optH * 4.0f);
    DrawCardBox(g, optCard);
    for (int i = 0; i < 4; ++i) {
        RectF rr(colX, y + i * optH, colW, optH);
        int hr = AddHit(rr, ACT_GOTO_PAGE, opts[i].target);
        if (IsHovered(hr)) FillRound(g, RectF(rr.X + 2, rr.Y + 2, rr.Width - 4, rr.Height - 4), 10.0f, DS::CardHover);
        if (i > 0) g.DrawLine(&divPen, colX + 16.0f, rr.Y, colX + colW - 16.0f, rr.Y);

        DrawTextStr(g, opts[i].title, RectF(rr.X + 18.0f, rr.Y + 10.0f, rr.Width - 130.0f, 21.0f), fRow, DS::TextPrimary);
        DrawTextStr(g, opts[i].sub,   RectF(rr.X + 18.0f, rr.Y + 32.0f, rr.Width - 130.0f, 18.0f), fSub, DS::TextSecondary);
        if (opts[i].badge) {
            DrawPillTag(g, opts[i].badge, rr.X + rr.Width - 108.0f, rr.Y + 17.0f, 24.0f, fTiny, DS::PillTealBg, DS::BrandTeal);
        }
        DrawChevronRight(g, rr.X + rr.Width - 24.0f, rr.Y + 29.0f, DS::TextMuted);
    }

    return y + optCard.Height + 34.0f;
}

/* ============================================================================
 * Page 4: SETTINGS (Drill-Down Preferences Group)
 * ============================================================================ */
static float PaintSettingsPage(Graphics& g, float colX, float colW, float y,
                               const Font& fSec, const Font& fRow, const Font& fSub, const Font& fTiny) {
    if (g_S.items.empty()) return y;
    const auto& app = g_S.items[g_S.selectedIdx];

    DrawTextStr(g, T(L"Uyumluluk Ortamı", L"Compatibility Environment"), RectF(colX + 4.0f, y, colW, 22.0f), fSec, DS::TextSecondary);
    y += 26.0f;

    RectF card1(colX, y, colW, 134.0f);
    DrawCardBox(g, card1);
    Pen divPen(DS::RowDivider, 1.0f);

    /* Row 1: Target OS segmented selector */
    DrawTextStr(g, T(L"Hedef Windows Sürümü", L"Target Windows Version"),
                RectF(colX + 18.0f, y + 12.0f, 230.0f, 22.0f), fRow, DS::TextPrimary);
    DrawTextStr(g, T(L"PEB, KUSER_SHARED_DATA ve RtlGetVersion taklidi", L"Spoofed PEB, KUSER_SHARED_DATA & RtlGetVersion"),
                RectF(colX + 18.0f, y + 34.0f, 290.0f, 18.0f), fSub, DS::TextSecondary);

    RectF os10(colX + colW - 236.0f, y + 17.0f, 108.0f, 32.0f);
    RectF os11(colX + colW - 122.0f, y + 17.0f, 108.0f, 32.0f);
    int h10 = AddHit(os10, ACT_SET_TARGET_OS, 0);
    int h11 = AddHit(os11, ACT_SET_TARGET_OS, 1);
    bool is11 = (app.targetOs == WB_TARGET_WIN11_24H2);
    FillRound(g, os10, 8.0f, !is11 ? DS::BrandTeal : (IsHovered(h10) ? DS::HeaderBtnHov : DS::HeaderBtnBg));
    FillRound(g, os11, 8.0f,  is11 ? DS::BrandTeal : (IsHovered(h11) ? DS::HeaderBtnHov : DS::HeaderBtnBg));
    DrawTextStr(g, L"Win10 22H2", os10, fTiny, !is11 ? DS::TextOnAccent : DS::TextPrimary, StringAlignmentCenter, StringAlignmentCenter, false);
    DrawTextStr(g, L"Win11 24H2", os11, fTiny,  is11 ? DS::TextOnAccent : DS::TextPrimary, StringAlignmentCenter, StringAlignmentCenter, false);

    /* Row 2: IFEO toggle */
    g.DrawLine(&divPen, colX + 16.0f, y + 66.0f, colX + colW - 16.0f, y + 66.0f);
    DrawTextStr(g, T(L"IFEO Kalıcı Otomatik Enjeksiyon", L"IFEO Permanent Auto-Injection"),
                RectF(colX + 18.0f, y + 78.0f, colW - 110.0f, 22.0f), fRow, DS::TextPrimary);
    DrawTextStr(g, T(L"Uygulama her açıldığında WinBridge otomatik devreye girer (Yönetici izni gerekir)",
                     L"Automatically activate WinBridge whenever this app launches (Admin required)"),
                RectF(colX + 18.0f, y + 100.0f, colW - 110.0f, 18.0f), fSub, DS::TextSecondary);
    RectF swIfeo(colX + colW - 64.0f, y + 87.0f, 46.0f, 26.0f);
    int hIfeo = AddHit(swIfeo, ACT_TOGGLE_IFEO);
    DrawAdwSwitch(g, swIfeo, app.useIfeo, IsHovered(hIfeo));

    y += 156.0f;

    /* Card 2: Automatic Runtime Enhancements */
    DrawTextStr(g, T(L"Otomatik Motor İyileştirmeleri (v1.7.0)", L"Automatic Engine Fixes (v1.7.0)"),
                RectF(colX + 4.0f, y, colW, 22.0f), fSec, DS::TextSecondary);
    y += 26.0f;

    const wchar_t* fixes[3][2] = {
        { T(L"Qt 6.x GDI Font Motoru (Tofu Koruması)", L"Qt 6.x GDI Font Engine (Anti-Tofu)"),
          T(L"QT_QPA_PLATFORM=windows:fontengine=gdi otomatik enjekte edilir (OBS 33, qBittorrent)",
            L"Automatically injects QT_QPA_PLATFORM=windows:fontengine=gdi for crisp glyphs") },
        { T(L".NET 6–10 Yerel NLS Küreselleştirme", L".NET 6–10 Native NLS Globalization"),
          T(L"DOTNET_SYSTEM_GLOBALIZATION_USENLS=1 + __cpuid SSE4.2/AVX2 raporlaması",
            L"DOTNET_SYSTEM_GLOBALIZATION_USENLS=1 + real __cpuid SSE4.2/AVX2 reporting") },
        { T(L"Chromium / Electron SBOX & GPU Koruması", L"Chromium / Electron SBOX & GPU Guard"),
          T(L"UpdateProcThreadAttribute filtresi + NtQueryVirtualMemory güvenli export tarayıcı",
            L"UpdateProcThreadAttribute filter + NtQueryVirtualMemory readable export guard") }
    };
    RectF card2(colX, y, colW, 174.0f);
    DrawCardBox(g, card2);
    for (int i = 0; i < 3; ++i) {
        float ry = y + i * 58.0f;
        if (i > 0) g.DrawLine(&divPen, colX + 16.0f, ry, colX + colW - 16.0f, ry);
        DrawTextStr(g, fixes[i][0], RectF(colX + 18.0f, ry + 10.0f, colW - 110.0f, 20.0f), fRow, DS::TextPrimary);
        DrawTextStr(g, fixes[i][1], RectF(colX + 18.0f, ry + 32.0f, colW - 110.0f, 18.0f), fSub, DS::TextSecondary);
        DrawPillTag(g, T(L"Aktif", L"Active"), colX + colW - 82.0f, ry + 17.0f, 24.0f, fTiny, DS::PillEmeraldBg, DS::BrandEmerald);
    }
    y += 196.0f;

    /* Save CTA */
    RectF saveBtn(colX + colW - 196.0f, y, 196.0f, 38.0f);
    int hSave = AddHit(saveBtn, ACT_SAVE_PROFILE);
    FillRound(g, saveBtn, 19.0f, IsHovered(hSave) ? DS::BrandTealHover : DS::BrandTeal);
    DrawTextStr(g, T(L"Değişiklikleri Kaydet", L"Save Changes"), saveBtn, fRow, DS::TextOnAccent,
                StringAlignmentCenter, StringAlignmentCenter, false);

    return y + 60.0f;
}

/* ============================================================================
 * Page 5: SHIMS & FORWARDERS (6 Modular Shims + 12 API-Set Forwarders)
 * ============================================================================ */
static float PaintShimsPage(Graphics& g, float colX, float colW, float y,
                            const Font& fSec, const Font& fRow, const Font& fSub, const Font& fTiny) {
    if (g_S.items.empty()) return y;
    const auto& app = g_S.items[g_S.selectedIdx];

    DrawTextStr(g, T(L"6 Modüler Çeviri Shim'i", L"6 Modular Translation Shims"),
                RectF(colX + 4.0f, y, colW, 22.0f), fSec, DS::TextSecondary);
    y += 26.0f;

    struct ShimDef { uint32_t bit; const wchar_t* name; const wchar_t* desc; };
    ShimDef shims[6] = {
        { WB_FLAG_CALLER_AWARE_SPOOF, L"wb_loader — Caller-Aware Version Spoof", T(L"Win10 22H2 / Win11 24H2 PEB & RtlGetVersion (System32 muaf)", L"Win10 22H2 / Win11 24H2 PEB & RtlGetVersion (System32 exempt)") },
        { WB_FLAG_PROPAGATE_CHILDREN, L"wb_kernel — Child Propagation & API-Set", T(L"WaitOnAddress, ICU, AppPolicy, __cpuid & alt süreç aktarımı", L"WaitOnAddress, ICU, AppPolicy, __cpuid & child process hook") },
        { WB_FLAG_DPI_PMV2,           L"wb_user — Per-Monitor DPI v2 & UI",      T(L"GetDpiForWindow, GetSystemMetricsForDpi, Dark Titlebar", L"GetDpiForWindow, GetSystemMetricsForDpi, Dark Titlebar") },
        { WB_FLAG_WINRT_BRIDGE,       L"wb_com_winrt — COM & WinRT Bridge",      T(L"RoGetActivationFactory, CoreMessaging, DispatcherQueue", L"RoGetActivationFactory, CoreMessaging, DispatcherQueue") },
        { WB_FLAG_TLS13_BRIDGE,       L"wb_crypto_net — Crypto & TLS 1.3",       T(L"BCrypt Hash, WebAuthN, WinHTTP TLS 1.3, 2026 Kök CA", L"BCrypt Hash, WebAuthN, WinHTTP TLS 1.3, 2026 Root CAs") },
        { WB_FLAG_DX12_FALLBACK,      L"wb_dx — DXGI / D3D12 / XAudio 2.9",      T(L"DXCore, D3D12, DXGIDeclareAdapterRemovalSupport, XAudio2.9", L"DXCore, D3D12, DXGIDeclareAdapterRemovalSupport, XAudio2.9") }
    };

    float rowH = 58.0f;
    RectF card(colX, y, colW, rowH * 6.0f);
    DrawCardBox(g, card);
    Pen divPen(DS::RowDivider, 1.0f);

    for (int i = 0; i < 6; ++i) {
        float ry = y + i * rowH;
        if (i > 0) g.DrawLine(&divPen, colX + 16.0f, ry, colX + colW - 16.0f, ry);
        DrawTextStr(g, shims[i].name, RectF(colX + 18.0f, ry + 10.0f, colW - 100.0f, 20.0f), fRow, DS::TextPrimary);
        DrawTextStr(g, shims[i].desc, RectF(colX + 18.0f, ry + 32.0f, colW - 100.0f, 18.0f), fSub, DS::TextSecondary);
        RectF sw(colX + colW - 64.0f, ry + 16.0f, 46.0f, 26.0f);
        int hs = AddHit(sw, ACT_TOGGLE_FLAG, (int)shims[i].bit);
        DrawAdwSwitch(g, sw, (app.flags & shims[i].bit) != 0, IsHovered(hs));
    }
    y += card.Height + 16.0f;

    RectF saveBtn(colX + colW - 180.0f, y, 180.0f, 36.0f);
    int hSave = AddHit(saveBtn, ACT_SAVE_PROFILE);
    FillRound(g, saveBtn, 18.0f, IsHovered(hSave) ? DS::BrandTealHover : DS::BrandTeal);
    DrawTextStr(g, T(L"Shim Ayarlarını Kaydet", L"Save Shim Settings"), saveBtn, fSub, DS::TextOnAccent,
                StringAlignmentCenter, StringAlignmentCenter, false);
    y += 56.0f;

    /* 31 Win10 Standalone Forwarder DLLs */
    DrawTextStr(g, T(L"31 Win10 Bağımsız Forwarder + 891 Bellek-İçi ApiSet", L"31 Win10 Standalone Forwarders + 891 In-Memory ApiSets"),
                RectF(colX + 4.0f, y, colW, 22.0f), fSec, DS::TextSecondary);
    y += 26.0f;

    std::wstring fwdDir = GetOwnDir() + L"\\win10_shims\\";
    float fRowH = 40.0f;
    RectF fCard(colX, y, colW, fRowH * 31.0f);
    DrawCardBox(g, fCard);
    for (int i = 0; i < 31; ++i) {
        float ry = y + i * fRowH;
        if (i > 0) g.DrawLine(&divPen, colX + 16.0f, ry, colX + colW - 16.0f, ry);
        bool ok = FileExistsW(fwdDir + kForwarders[i]);
        DrawTextStr(g, kForwarders[i], RectF(colX + 18.0f, ry, colW - 110.0f, fRowH), fSub, DS::TextPrimary);
        DrawPillTag(g, ok ? T(L"Hazır", L"Ready") : T(L"Eksik", L"Missing"),
                    colX + colW - 84.0f, ry + 8.0f, 24.0f, fTiny,
                    ok ? DS::PillEmeraldBg : DS::PillWarnBg,
                    ok ? DS::BrandEmerald : DS::Warning);
    }

    return y + fCard.Height + 34.0f;
}

/* ============================================================================
 * Page 6: PE DEPENDENCY SCANNER
 * ============================================================================ */
static float PaintScannerPage(Graphics& g, float colX, float colW, float y,
                              const Font& /*fSec*/, const Font& fRow, const Font& fSub, const Font& fTiny, const Font& fMono) {
    /* Top Action Card */
    RectF topC(colX, y, colW, 74.0f);
    DrawCardBox(g, topC);
    std::wstring scanFile = g_S.hasScan ? winbridge::ExtractBaseName(g_S.lastScan.file_path)
                                        : T(L"Taramak için bir .exe veya .dll seç", L"Pick an .exe or .dll to scan");
    DrawTextStr(g, scanFile, RectF(colX + 18.0f, y + 14.0f, colW - 170.0f, 22.0f), fRow, DS::TextPrimary);
    DrawTextStr(g, g_S.hasScan ? g_S.lastScan.file_path : T(L"Statik PE32 / PE32+ import analizi", L"Static PE32 / PE32+ import table analysis"),
                RectF(colX + 18.0f, y + 38.0f, colW - 170.0f, 18.0f), fTiny, DS::TextMuted);

    RectF brw(colX + colW - 140.0f, y + 19.0f, 124.0f, 36.0f);
    int hBrw = AddHit(brw, ACT_SCAN_BROWSE);
    FillRound(g, brw, 18.0f, IsHovered(hBrw) ? DS::BrandTealHover : DS::BrandTeal);
    DrawTextStr(g, T(L"Dosya Seç...", L"Browse PE..."), brw, fSub, DS::TextOnAccent,
                StringAlignmentCenter, StringAlignmentCenter, false);
    y += 94.0f;

    if (!g_S.hasScan || !g_S.lastScan.valid) {
        return y + 20.0f;
    }

    const auto& r = g_S.lastScan;

    /* Compatibility Score Bars Card */
    RectF scoreC(colX, y, colW, 134.0f);
    DrawCardBox(g, scoreC);

    auto drawBar = [&](const std::wstring& label, double pct, float by, const Color& col) {
        wchar_t pbuf[32]; swprintf_s(pbuf, L"%.1f%%", pct);
        DrawTextStr(g, label, RectF(colX + 18.0f, by, 200.0f, 20.0f), fSub, DS::TextPrimary);
        DrawTextStr(g, pbuf,  RectF(colX + colW - 88.0f, by, 70.0f, 20.0f), fRow, col, StringAlignmentFar);
        RectF track(colX + 18.0f, by + 24.0f, colW - 36.0f, 8.0f);
        FillRound(g, track, 4.0f, DS::InputWell);
        float fw = (float)(track.Width * std::clamp(pct, 0.0, 100.0) / 100.0);
        if (fw > 4.0f) FillRound(g, RectF(track.X, track.Y, fw, track.Height), 4.0f, col);
    };

    drawBar(T(L"Windows 8.1 Uyumluluk Skoru", L"Windows 8.1 Compatibility Score"),
            r.win81_score_pct, y + 14.0f, r.win81_score_pct >= 95.0 ? DS::BrandEmerald : DS::Warning);
    drawBar(T(L"Windows 7 SP1 Uyumluluk Skoru", L"Windows 7 SP1 Compatibility Score"),
            r.win7_score_pct, y + 60.0f, r.win7_score_pct >= 95.0 ? DS::BrandTeal : DS::Warning);

    wchar_t statLine[160];
    swprintf_s(statLine, L"%s  •  Subsystem %u.%u  •  %zu Total  •  %zu Shim  •  %zu %s",
               r.is_64bit ? L"PE32+ (x64)" : L"PE32 (x86)",
               r.subsystem_major, r.subsystem_minor,
               r.total_imports, r.emulated_both_count + r.delta_win7_count,
               r.missing_count, T(L"Eksik", L"Missing"));
    DrawTextStr(g, statLine, RectF(colX + 18.0f, y + 104.0f, colW - 36.0f, 20.0f), fTiny, DS::TextSecondary);
    y += 154.0f;

    /* Filter Chips */
    const wchar_t* flt[3] = { T(L"Tümü", L"All"), T(L"WinBridge Shim", L"Shimmed"), T(L"Eksik API", L"Missing") };
    float fx = colX;
    for (int i = 0; i < 3; ++i) {
        RectF chip(fx, y, 118.0f, 30.0f);
        int hc = AddHit(chip, ACT_SCAN_FILTER, i);
        bool on = (g_S.scanFilter == i);
        FillRound(g, chip, 15.0f, on ? DS::BrandTeal : (IsHovered(hc) ? DS::CardHover : DS::CardSurface));
        DrawTextStr(g, flt[i], chip, fTiny, on ? DS::TextOnAccent : DS::TextPrimary, StringAlignmentCenter, StringAlignmentCenter, false);
        fx += 126.0f;
    }
    y += 42.0f;

    /* Import List Card (capped to 80 visible rows for snappy rendering) */
    std::vector<const winbridge::ScannedImport*> filtered;
    for (const auto& imp : r.imports) {
        if (g_S.scanFilter == 1 && imp.status != winbridge::ImportStatus::EmulatedBoth && imp.status != winbridge::ImportStatus::Win81NativeShim7) continue;
        if (g_S.scanFilter == 2 && imp.status != winbridge::ImportStatus::Missing) continue;
        filtered.push_back(&imp);
        if (filtered.size() >= 80) break;
    }

    if (filtered.empty()) {
        RectF ec(colX, y, colW, 56.0f);
        DrawCardBox(g, ec);
        DrawTextStr(g, T(L"Bu filtrede API bulunamadı — temiz!", L"No imports in this filter — clean!"),
                    ec, fSub, DS::BrandEmerald, StringAlignmentCenter, StringAlignmentCenter, false);
        return y + 76.0f;
    }

    float rH = 38.0f;
    RectF listC(colX, y, colW, rH * (float)filtered.size());
    DrawCardBox(g, listC);
    Pen divPen(DS::RowDivider, 1.0f);
    for (size_t i = 0; i < filtered.size(); ++i) {
        const auto* imp = filtered[i];
        float ry = y + i * rH;
        if (i > 0) g.DrawLine(&divPen, colX + 14.0f, ry, colX + colW - 14.0f, ry);

        std::wstring label = Utf8ToWide(imp->dll_name + " ! " + imp->func_name);
        DrawTextStr(g, label, RectF(colX + 16.0f, ry, colW - 134.0f, rH), fMono, DS::TextPrimary);

        const wchar_t* tag = L"Native";
        Color pbg = DS::PillNeutralBg, pfg = DS::TextSecondary;
        if (imp->status == winbridge::ImportStatus::EmulatedBoth) {
            tag = L"WinBridge"; pbg = DS::PillTealBg; pfg = DS::BrandTeal;
        } else if (imp->status == winbridge::ImportStatus::Win81NativeShim7) {
            tag = L"OS-Delta";  pbg = DS::PillSkyBg; pfg = DS::BrandSky;
        } else if (imp->status == winbridge::ImportStatus::Missing) {
            tag = T(L"Eksik", L"Missing"); pbg = DS::PillDangerBg; pfg = DS::Danger;
        }
        DrawPillTag(g, tag, colX + colW - 102.0f, ry + 7.0f, 24.0f, fTiny, pbg, pfg);
    }

    return y + listC.Height + 34.0f;
}

/* ============================================================================
 * Page 7: SYSTEM, DRIVER & 2026 CERTIFICATES
 * ============================================================================ */
static float PaintSystemPage(Graphics& g, float colX, float colW, float y,
                             const Font& fSec, const Font& fRow, const Font& fSub, const Font& fTiny, const Font& fMono) {
    DrawTextStr(g, T(L"Ortam ve Bileşen Durumu", L"Environment & Component Status"),
                RectF(colX + 4.0f, y, colW, 22.0f), fSec, DS::TextSecondary);
    y += 26.0f;

    std::wstring hostStr = (g_S.hostOs == WB_HOST_WIN7_SP1) ? L"Windows 7 SP1 (NT 6.1.7601)"
                         : (g_S.hostOs == WB_HOST_WIN81)    ? L"Windows 8.1 (NT 6.3.9600)"
                                                            : L"Windows 10 / 11 (NT 10.0)";
    uint32_t caPresent = (g_S.certAudit.has_isrg_root_x1 ? 1u : 0u)
                       + (g_S.certAudit.has_digicert_root_g2 ? 1u : 0u)
                       + (g_S.certAudit.has_gts_root_r1 ? 1u : 0u)
                       + (g_S.certAudit.has_globalsign_r46 ? 1u : 0u);
    std::wstring certStr = std::to_wstring(caPresent) + L" / 4 "
                         + T(L"modern 2026 kök CA aktif", L"modern 2026 root CAs present")
                         + L" (" + std::to_wstring(g_S.certAudit.total_root_certs) + L" total)";

    wchar_t localApp[MAX_PATH] = {};
    GetEnvironmentVariableW(L"LOCALAPPDATA", localApp, MAX_PATH);
    std::wstring rtArch = (sizeof(void*) == 8) ? L"x64" : L"x86";
    bool hasDxvk  = (GetFileAttributesW((std::wstring(localApp) + L"\\WinBridge\\runtimes\\dxvk\\" + rtArch + L"\\d3d11.dll").c_str()) != INVALID_FILE_ATTRIBUTES);
    bool hasVkd3d = (GetFileAttributesW((std::wstring(localApp) + L"\\WinBridge\\runtimes\\vkd3d-proton\\" + rtArch + L"\\d3d12.dll").c_str()) != INVALID_FILE_ATTRIBUTES);
    std::wstring gpuStr = std::wstring(L"DXGI 1.7 / D2D 1.3 Proxy • DXVK: ")
                        + (hasDxvk ? T(L"Hazır", L"Ready") : T(L"Kurulabilir", L"Available"))
                        + L" • vkd3d-proton: "
                        + (hasVkd3d ? T(L"Hazır", L"Ready") : T(L"Kurulabilir", L"Available"));

    auto ab = winbridge::QueryAutoBridgeStatus();
    std::wstring abStr = std::wstring(ab.enabled ? T(L"Aktif — ", L"Enabled — ") : T(L"Kapalı — ", L"Off — "))
                       + std::to_wstring(ab.managed_ifeo_cnt)
                       + T(L" uygulama otomatik açılır • Guard: ", L" auto-bridged apps • Guard: ")
                       + (ab.guard_running ? T(L"Çalışıyor", L"Running") : T(L"Durdu", L"Stopped"));

    RectF c1(colX, y, colW, 336.0f);
    DrawCardBox(g, c1);
    Pen divPen(DS::RowDivider, 1.0f);

    struct SysRow { const wchar_t* k; std::wstring v; const wchar_t* pill; Color pbg; Color pfg; };
    SysRow rows[6] = {
        { T(L"Auto-Bridge (Sıfır Ayar Otomatik Algılama)", L"Auto-Bridge (Zero-Config Auto-Intercept)"), abStr,
          ab.enabled ? T(L"Aktif", L"Armed") : T(L"Kapalı", L"Off"),
          ab.enabled ? DS::PillEmeraldBg : DS::PillWarnBg,
          ab.enabled ? DS::BrandEmerald  : DS::Warning },
        { T(L"Ana İşletim Sistemi", L"Host Operating System"), hostStr,
          (sizeof(void*) == 8) ? L"x64" : L"x86", DS::PillSkyBg, DS::BrandSky },
        { T(L"Kernel Sürücüsü (winbridge.sys)", L"Kernel Driver (winbridge.sys)"),
          g_S.drvLoaded ? T(L"Yüklü ve PatchGuard-güvenli", L"Loaded & PatchGuard-safe")
                        : T(L"Opsiyonel — User-Mode tam aktif", L"Optional — Full User-Mode active"),
          g_S.drvLoaded ? T(L"Aktif", L"Active") : L"User-Mode",
          g_S.drvLoaded ? DS::PillEmeraldBg : DS::PillTealBg,
          g_S.drvLoaded ? DS::BrandEmerald  : DS::BrandTeal },
        { T(L"Proton / DXVK GPU Katmanı", L"Proton / DXVK GPU Stack"), gpuStr,
          (hasDxvk || hasVkd3d) ? L"Vulkan" : L"DXGI 1.6",
          (hasDxvk || hasVkd3d) ? DS::PillEmeraldBg : DS::PillSkyBg,
          (hasDxvk || hasVkd3d) ? DS::BrandEmerald  : DS::BrandSky },
        { T(L"2026 Kök Sertifikaları (TLS 1.3)", L"2026 Root Certificates (TLS 1.3)"), certStr,
          caPresent == 4 ? T(L"Güncel", L"Up to date") : T(L"Eşitle", L"Sync"),
          caPresent == 4 ? DS::PillEmeraldBg : DS::PillWarnBg,
          caPresent == 4 ? DS::BrandEmerald  : DS::Warning },
        { T(L"Kurulu Forwarder & Sürüm", L"Installed Forwarders & Version"),
          std::to_wstring(CountInstalledForwarders()) + L"/31 Win10 DLL + 891 ApiSet • MIT License (Ervin)",
          L"v" WINBRIDGE_VERSION_STR_W, DS::PillTealBg, DS::BrandTeal }
    };

    for (int i = 0; i < 6; ++i) {
        float ry = y + i * 56.0f;
        if (i > 0) g.DrawLine(&divPen, colX + 16.0f, ry, colX + colW - 16.0f, ry);
        DrawTextStr(g, rows[i].k, RectF(colX + 18.0f, ry + 9.0f, colW - 140.0f, 20.0f), fRow, DS::TextPrimary);
        DrawTextStr(g, rows[i].v, RectF(colX + 18.0f, ry + 30.0f, colW - 140.0f, 18.0f), fSub, DS::TextSecondary);
        DrawPillTag(g, rows[i].pill, colX + colW - 108.0f, ry + 16.0f, 24.0f, fTiny, rows[i].pbg, rows[i].pfg);
    }
    y += 356.0f;

    /* Quick Actions Row (Auto-Bridge 1-Click + Certs + Setup) */
    float bw = (colW - 20.0f) / 3.0f;
    RectF bAb(colX, y, bw, 38.0f);
    RectF bCert(colX + bw + 10.0f, y, bw, 38.0f);
    RectF bSetup(colX + (bw + 10.0f) * 2.0f, y, bw, 38.0f);

    int hAb = AddHit(bAb, ACT_SYS_TOGGLE_AUTOBRIDGE);
    int hC  = AddHit(bCert, ACT_SYS_SYNC_CERTS);
    int hS  = AddHit(bSetup, ACT_SYS_OPEN_SETUP);

    FillRound(g, bAb, 10.0f, ab.enabled ? (IsHovered(hAb) ? DS::CardHover : DS::CardSurface)
                                        : (IsHovered(hAb) ? DS::BrandTealHover : DS::BrandTeal));
    if (ab.enabled) StrokeRound(g, bAb, 10.0f, DS::BrandEmerald, 1.0f);
    DrawTextStr(g, ab.enabled ? T(L"Auto-Bridge Kapat", L"Disable Auto-Bridge")
                              : T(L"Auto-Bridge Etkinleştir", L"Enable Auto-Bridge"),
                bAb, fTiny, ab.enabled ? DS::BrandEmerald : DS::TextOnAccent, StringAlignmentCenter, StringAlignmentCenter, false);

    FillRound(g, bCert, 10.0f, IsHovered(hC) ? DS::CardHover : DS::CardSurface);
    StrokeRound(g, bCert, 10.0f, DS::BorderSubtle, 1.0f);
    DrawTextStr(g, T(L"2026 Sertifikalarını Eşitle", L"Sync 2026 Root CAs"), bCert, fTiny, DS::TextPrimary, StringAlignmentCenter, StringAlignmentCenter, false);

    FillRound(g, bSetup, 10.0f, IsHovered(hS) ? DS::CardHover : DS::CardSurface);
    StrokeRound(g, bSetup, 10.0f, DS::BorderSubtle, 1.0f);
    DrawTextStr(g, T(L"Kurulum Sihirbazı", L"Setup Wizard"), bSetup, fTiny, DS::TextPrimary, StringAlignmentCenter, StringAlignmentCenter, false);
    y += 58.0f;

    /* .wblog Diagnostics Well */
    DrawTextStr(g, T(L"Canlı .wblog Tanılama Kayıtları", L"Live .wblog Diagnostics Ring"),
                RectF(colX + 4.0f, y, colW, 22.0f), fSec, DS::TextSecondary);
    y += 26.0f;

    RectF well(colX, y, colW, 180.0f);
    FillRound(g, well, 12.0f, DS::InputWell);
    StrokeRound(g, well, 12.0f, DS::BorderSubtle, 1.0f);

    if (g_S.logs.empty()) {
        DrawTextStr(g, T(L"[winbridge] Çekirdek sağlıklı — henüz eksik API kaydı yok.",
                         L"[winbridge] Core healthy — no missing API events recorded yet."),
                    RectF(well.X + 16.0f, well.Y + 14.0f, well.Width - 32.0f, 22.0f), fMono, DS::TextMuted);
    } else {
        float ly = well.Y + 12.0f;
        int show = std::min((int)g_S.logs.size(), 8);
        for (int i = 0; i < show; ++i) {
            const auto& e = g_S.logs[g_S.logs.size() - 1 - i];
            std::wstring line = L"[#" + std::to_wstring(e.seq) + L"] ["
                              + Utf8ToWide(e.category) + L"] " + Utf8ToWide(e.message);
            Color lc = (e.level >= WB_LOG_ERROR) ? DS::Danger : (e.level == WB_LOG_WARN ? DS::Warning : DS::TextSecondary);
            DrawTextStr(g, line, RectF(well.X + 14.0f, ly, well.Width - 28.0f, 19.0f), fMono, lc);
            ly += 20.0f;
        }
    }

    return y + 206.0f;
}

/* ============================================================================
 * Overlays: Overflow Menu (≡), Create New Profile Modal Sheet, About Modal, Toast
 * ============================================================================ */
static void PaintOverflowMenu(Graphics& g, int W, const Font& fSub, const Font& fTiny) {
    if (!g_S.menuOpen) return;
    float mw = 232.0f, mh = 214.0f;
    RectF r((float)W - mw - 118.0f, DL::HeaderHeight + 4.0f, mw, mh);
    FillRound(g, r, 12.0f, DS::ModalSheet);
    StrokeRound(g, r, 12.0f, DS::BorderStrong, 1.0f);

    struct MItem { const wchar_t* label; int act; const wchar_t* badge; };
    MItem items[5] = {
        { T(L"Dil / Language", L"Language / Dil"), ACT_MENU_LANG, IsTr() ? L"TR" : L"EN" },
        { T(L"PE Bağımlılık Tarayıcı", L"PE Dependency Scanner"), ACT_MENU_SCANNER, nullptr },
        { T(L"Sistem & 2026 Sertifikaları", L"System & 2026 Certs"), ACT_MENU_SYSTEM, nullptr },
        { T(L"Kurulum Sihirbazı", L"Setup Wizard"), ACT_MENU_SETUP, nullptr },
        { T(L"WinBridge Hakkında", L"About WinBridge"), ACT_MENU_ABOUT, L"v" WINBRIDGE_VERSION_STR_W }
    };

    Pen divPen(DS::RowDivider, 1.0f);
    for (int i = 0; i < 5; ++i) {
        RectF ir(r.X + 6.0f, r.Y + 6.0f + i * 40.0f, r.Width - 12.0f, 38.0f);
        int hit = AddHit(ir, items[i].act);
        if (IsHovered(hit)) FillRound(g, ir, 8.0f, DS::CardHover);
        if (i == 4) g.DrawLine(&divPen, r.X + 10.0f, ir.Y - 1.0f, r.X + r.Width - 10.0f, ir.Y - 1.0f);
        DrawTextStr(g, items[i].label, RectF(ir.X + 12.0f, ir.Y, ir.Width - 62.0f, ir.Height), fSub, DS::TextPrimary);
        if (items[i].badge) {
            DrawPillTag(g, items[i].badge, ir.X + ir.Width - 52.0f, ir.Y + 8.0f, 22.0f, fTiny, DS::PillTealBg, DS::BrandTeal);
        }
    }
}

static void PaintCreateModal(Graphics& g, int W, int H, const Font& fBold, const Font& fRow, const Font& fSub, const Font& fTiny) {
    if (!g_S.createOpen) return;

    /* Scrim backdrop */
    SolidBrush scrim(DS::ModalBackdrop);
    g.FillRectangle(&scrim, 0.0f, 0.0f, (float)W, (float)H);

    float mw = 486.0f, mh = 430.0f;
    float mx = ((float)W - mw) * 0.5f;
    float my = ((float)H - mh) * 0.5f;
    RectF sheet(mx, my, mw, mh);
    FillRound(g, sheet, 16.0f, DS::ModalSheet);
    StrokeRound(g, sheet, 16.0f, DS::BorderStrong, 1.0f);

    /* Exact Bottles Modal Header: [Cancel]  "Create New Profile"  [Create] */
    RectF bCancel(mx + 14.0f, my + 12.0f, 74.0f, 32.0f);
    int hCan = AddHit(bCancel, ACT_MODAL_CANCEL);
    FillRound(g, bCancel, 8.0f, IsHovered(hCan) ? DS::HeaderBtnHov : DS::HeaderBtnBg);
    DrawTextStr(g, T(L"İptal", L"Cancel"), bCancel, fSub, DS::TextPrimary, StringAlignmentCenter, StringAlignmentCenter, false);

    DrawTextStr(g, T(L"Yeni Profil Oluştur", L"Create New Profile"),
                RectF(mx + 96.0f, my + 12.0f, mw - 192.0f, 32.0f), fBold, DS::TextPrimary, StringAlignmentCenter);

    RectF bCreate(mx + mw - 94.0f, my + 12.0f, 80.0f, 32.0f);
    int hCre = AddHit(bCreate, ACT_MODAL_CREATE);
    FillRound(g, bCreate, 8.0f, IsHovered(hCre) ? DS::BrandTealHover : DS::BrandTeal);
    DrawTextStr(g, T(L"Oluştur", L"Create"), bCreate, fSub, DS::TextOnAccent, StringAlignmentCenter, StringAlignmentCenter, false);

    Pen divPen(DS::HeaderDivider, 1.0f);
    g.DrawLine(&divPen, mx, my + 56.0f, mx + mw, my + 56.0f);

    float cy = my + 72.0f;
    float ix = mx + 22.0f, iw = mw - 44.0f;

    /* Executable Picker Card */
    RectF exeC(ix, cy, iw, 58.0f);
    DrawCardBox(g, exeC, 10.0f);
    DrawTextStr(g, g_S.draft.name.empty() ? T(L"Uygulama (.exe) Seç", L"Select Application (.exe)") : g_S.draft.name,
                RectF(ix + 14.0f, cy + 10.0f, iw - 122.0f, 20.0f), fRow, DS::TextPrimary);
    DrawTextStr(g, g_S.draft.exePath.empty() ? T(L"Win10/11 çalıştırılabilir dosyasını göster", L"Choose any Win10/11 executable") : g_S.draft.exePath,
                RectF(ix + 14.0f, cy + 31.0f, iw - 122.0f, 18.0f), fTiny, DS::TextMuted);

    RectF bBrw(ix + iw - 98.0f, cy + 14.0f, 84.0f, 30.0f);
    int hBrw = AddHit(bBrw, ACT_MODAL_BROWSE_EXE);
    FillRound(g, bBrw, 8.0f, IsHovered(hBrw) ? DS::HeaderBtnHov : DS::HeaderBtnBg);
    DrawTextStr(g, T(L"Gözat...", L"Browse..."), bBrw, fTiny, DS::BrandTeal, StringAlignmentCenter, StringAlignmentCenter, false);
    cy += 76.0f;

    /* Environment Radio Card (Bottles Exact: Application / Browser / Gaming) */
    DrawTextStr(g, T(L"Ortam Şablonu", L"Environment"), RectF(ix + 2.0f, cy, iw, 20.0f), fTiny, DS::TextSecondary);
    cy += 24.0f;

    const wchar_t* envNames[3][2] = {
        { T(L"Uygulama", L"Application"), T(L"Standart Win10/11 masaüstü uygulamaları (Qt6, .NET, Rust)", L"Standard Win10/11 desktop apps (Qt6, .NET, Rust)") },
        { T(L"Tarayıcı / Electron", L"Browser / Electron"), T(L"Chrome 159, Edge, Brave, VS Code için SBOX & GPU koruması", L"SBOX & GPU guard tuned for Chrome, Edge, Brave, VS Code") },
        { T(L"Oyun", L"Gaming"), T(L"Steam, DXGI/D3D12, XAudio 2.9 ve yüksek DPI uyumu", L"Steam, DXGI/D3D12, XAudio 2.9 & high-DPI tuning") }
    };
    RectF envC(ix, cy, iw, 144.0f);
    DrawCardBox(g, envC, 10.0f);
    Pen rDiv(DS::RowDivider, 1.0f);
    for (int i = 0; i < 3; ++i) {
        RectF rr(ix, cy + i * 48.0f, iw, 48.0f);
        int he = AddHit(rr, ACT_MODAL_ENV, i);
        if (IsHovered(he)) FillRound(g, RectF(rr.X + 2, rr.Y + 2, rr.Width - 4, rr.Height - 4), 8.0f, DS::CardHover);
        if (i > 0) g.DrawLine(&rDiv, ix + 14.0f, rr.Y, ix + iw - 14.0f, rr.Y);

        /* Radio circle */
        bool sel = (g_S.draft.envPreset == i);
        Pen rp(sel ? DS::BrandTeal : DS::TextMuted, 1.8f);
        g.DrawEllipse(&rp, rr.X + 16.0f, rr.Y + 15.0f, 18.0f, 18.0f);
        if (sel) {
            SolidBrush rb(DS::BrandTeal);
            g.FillEllipse(&rb, rr.X + 20.5f, rr.Y + 19.5f, 9.0f, 9.0f);
        }
        DrawTextStr(g, envNames[i][0], RectF(rr.X + 44.0f, rr.Y + 6.0f, iw - 58.0f, 19.0f), fRow, DS::TextPrimary);
        DrawTextStr(g, envNames[i][1], RectF(rr.X + 44.0f, rr.Y + 25.0f, iw - 58.0f, 17.0f), fTiny, DS::TextSecondary);
    }
    cy += 160.0f;

    /* Bottom row: Target OS + IFEO Switch */
    RectF botC(ix, cy, iw, 52.0f);
    DrawCardBox(g, botC, 10.0f);

    RectF o10(ix + 12.0f, cy + 11.0f, 92.0f, 30.0f);
    RectF o11(ix + 110.0f, cy + 11.0f, 92.0f, 30.0f);
    int hm10 = AddHit(o10, ACT_MODAL_OS, 0);
    int hm11 = AddHit(o11, ACT_MODAL_OS, 1);
    bool is11 = (g_S.draft.targetOs == WB_TARGET_WIN11_24H2);
    FillRound(g, o10, 7.0f, !is11 ? DS::BrandTeal : (IsHovered(hm10) ? DS::HeaderBtnHov : DS::HeaderBtnBg));
    FillRound(g, o11, 7.0f,  is11 ? DS::BrandTeal : (IsHovered(hm11) ? DS::HeaderBtnHov : DS::HeaderBtnBg));
    DrawTextStr(g, L"Win10 22H2", o10, fTiny, !is11 ? DS::TextOnAccent : DS::TextPrimary, StringAlignmentCenter, StringAlignmentCenter, false);
    DrawTextStr(g, L"Win11 24H2", o11, fTiny,  is11 ? DS::TextOnAccent : DS::TextPrimary, StringAlignmentCenter, StringAlignmentCenter, false);

    DrawTextStr(g, L"IFEO", RectF(ix + iw - 108.0f, cy, 42.0f, 52.0f), fSub, DS::TextSecondary, StringAlignmentFar);
    RectF sw(ix + iw - 58.0f, cy + 13.0f, 44.0f, 26.0f);
    int hmi = AddHit(sw, ACT_MODAL_IFEO);
    DrawAdwSwitch(g, sw, g_S.draft.useIfeo, IsHovered(hmi));
}

static void PaintAboutModal(Graphics& g, int W, int H, const Font& fHero, const Font& fRow, const Font& fSub, const Font& fTiny) {
    if (!g_S.aboutOpen) return;
    SolidBrush scrim(DS::ModalBackdrop);
    g.FillRectangle(&scrim, 0.0f, 0.0f, (float)W, (float)H);

    float mw = 390.0f, mh = 310.0f;
    float mx = ((float)W - mw) * 0.5f, my = ((float)H - mh) * 0.5f;
    RectF card(mx, my, mw, mh);
    FillRound(g, card, 16.0f, DS::ModalSheet);
    StrokeRound(g, card, 16.0f, DS::BorderStrong, 1.0f);

    WinBridgeDS::DrawWinBridgeLogo(g, RectF(mx + mw * 0.5f - 36.0f, my + 28.0f, 72.0f, 72.0f));
    DrawTextStr(g, L"WinBridge", RectF(mx, my + 112.0f, mw, 32.0f), fHero, DS::TextPrimary, StringAlignmentCenter);
    DrawPillTag(g, L"v" WINBRIDGE_VERSION_STR_W L" • Aero-to-Modern", mx + mw * 0.5f - 84.0f, my + 148.0f, 24.0f, fTiny, DS::PillTealBg, DS::BrandTeal);
    DrawTextStr(g, T(L"Windows 7 SP1 ve 8.1 için Win10/11 Çeviri Katmanı", L"Windows 10/11 Translation Layer for Win7 SP1 & Win8.1"),
                RectF(mx + 20.0f, my + 184.0f, mw - 40.0f, 22.0f), fSub, DS::TextSecondary, StringAlignmentCenter);
    DrawTextStr(g, L"Created by Ervin • MIT License • Zero System32 Patching",
                RectF(mx + 20.0f, my + 208.0f, mw - 40.0f, 20.0f), fTiny, DS::TextMuted, StringAlignmentCenter);

    RectF bOk(mx + mw * 0.5f - 62.0f, my + 248.0f, 124.0f, 36.0f);
    int hOk = AddHit(bOk, ACT_ABOUT_CLOSE);
    FillRound(g, bOk, 18.0f, IsHovered(hOk) ? DS::BrandTealHover : DS::BrandTeal);
    DrawTextStr(g, T(L"Kapat", L"Close"), bOk, fRow, DS::TextOnAccent, StringAlignmentCenter, StringAlignmentCenter, false);
}

static void PaintToast(Graphics& g, int W, int H, const Font& fSub) {
    if (g_S.toastText.empty() || GetTickCount() > g_S.toastUntil) return;
    RectF bb;
    g.MeasureString(g_S.toastText.c_str(), -1, &fSub, PointF(0, 0), &bb);
    float tw = std::min((float)W - 48.0f, bb.Width + 46.0f);
    RectF tr(((float)W - tw) * 0.5f, (float)H - 54.0f, tw, 36.0f);
    FillRound(g, tr, 18.0f, DS::ModalSheet);
    StrokeRound(g, tr, 18.0f, g_S.toastError ? DS::Danger : DS::BrandTeal, 1.2f);
    SolidBrush dot(g_S.toastError ? DS::Danger : DS::BrandEmerald);
    g.FillEllipse(&dot, tr.X + 14.0f, tr.Y + 14.0f, 8.0f, 8.0f);
    DrawTextStr(g, g_S.toastText, RectF(tr.X + 28.0f, tr.Y, tr.Width - 40.0f, tr.Height), fSub, DS::TextPrimary);
}

/* ============================================================================
 * Master Double-Buffered Paint
 * ============================================================================ */
static void RenderWindow(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc; GetClientRect(hwnd, &rc);
    int W = rc.right - rc.left;
    int H = rc.bottom - rc.top;
    if (W <= 0 || H <= 0) { EndPaint(hwnd, &ps); return; }

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP hBmp = CreateCompatibleBitmap(hdc, W, H);
    HGDIOBJ oldBmp = SelectObject(memDC, hBmp);

    {
        Graphics g(memDC);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);

        g_S.zones.clear();

        /* Deep Anthracite Canvas */
        SolidBrush bgBr(DS::WindowBg);
        g.FillRectangle(&bgBr, 0, 0, W, H);

        FontFamily ff(L"Segoe UI");
        FontFamily ffMono(L"Consolas");
        Font fHero(&ff, 20.0f, FontStyleBold, UnitPoint);
        Font fBold(&ff, 11.0f, FontStyleBold, UnitPoint);
        Font fSec (&ff,  9.5f, FontStyleBold, UnitPoint);
        Font fRow (&ff, 10.0f, FontStyleBold, UnitPoint);
        Font fTab (&ff,  9.5f, FontStyleBold, UnitPoint);
        Font fSub (&ff,  9.0f, FontStyleRegular, UnitPoint);
        Font fTiny(&ff,  8.0f, FontStyleBold, UnitPoint);
        Font fMono(&ffMono, 8.5f, FontStyleRegular, UnitPoint);

        /* Scrollable Centered Column Content (clipped strictly below 52px headerbar) */
        g.SetClip(RectF(0.0f, DL::HeaderHeight, (float)W, (float)H - DL::HeaderHeight));
        float colX = 0, colW = 0;
        GetColBounds(W, colX, colW);
        float startY = DL::HeaderHeight + 24.0f - (float)g_S.scrollY;
        float endY = startY;

        switch (g_S.page) {
            case PAGE_PROFILES: endY = PaintProfilesPage(g, colX, colW, startY, fSec, fRow, fSub, fTiny); break;
            case PAGE_LIBRARY:  endY = PaintLibraryPage (g, colX, colW, startY, fSec, fRow, fSub, fTiny); break;
            case PAGE_DETAIL:   endY = PaintDetailPage  (g, colX, colW, startY, fHero, fSec, fRow, fSub, fTiny); break;
            case PAGE_SETTINGS: endY = PaintSettingsPage(g, colX, colW, startY, fSec, fRow, fSub, fTiny); break;
            case PAGE_SHIMS:    endY = PaintShimsPage   (g, colX, colW, startY, fSec, fRow, fSub, fTiny); break;
            case PAGE_SCANNER:  endY = PaintScannerPage (g, colX, colW, startY, fSec, fRow, fSub, fTiny, fMono); break;
            case PAGE_SYSTEM:   endY = PaintSystemPage  (g, colX, colW, startY, fSec, fRow, fSub, fTiny, fMono); break;
        }

        float contentH = (endY - startY) + 32.0f;
        float viewH    = (float)H - DL::HeaderHeight;
        g_S.maxScrollY = std::max(0, (int)(contentH - viewH));
        if (g_S.scrollY > g_S.maxScrollY) g_S.scrollY = g_S.maxScrollY;

        /* Subtle right-edge scrollbar indicator when scrollable */
        if (g_S.maxScrollY > 0) {
            float barH = std::max(36.0f, viewH * (viewH / contentH));
            float barY = DL::HeaderHeight + 6.0f + ((float)g_S.scrollY / (float)g_S.maxScrollY) * (viewH - barH - 12.0f);
            FillRound(g, RectF((float)W - 9.0f, barY, 4.5f, barH), 2.25f, Color(72, 255, 255, 255));
        }

        g.ResetClip();

        /* Top Headerbar (always crisp above scrolled content) */
        PaintHeaderBar(g, W, fBold, fTab);

        /* Overlays (highest hit-test priority — drawn last) */
        PaintOverflowMenu(g, W, fSub, fTiny);
        PaintCreateModal(g, W, H, fBold, fRow, fSub, fTiny);
        PaintAboutModal(g, W, H, fHero, fRow, fSub, fTiny);
        PaintToast(g, W, H, fSub);

        /* 1px Outer Specular Rim */
        Pen rim(DS::OuterRim, 1.0f);
        g.DrawRectangle(&rim, 0.5f, 0.5f, (float)W - 1.0f, (float)H - 1.0f);
    }

    BitBlt(hdc, 0, 0, W, H, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(hBmp);
    DeleteDC(memDC);
    EndPaint(hwnd, &ps);
}

/* ============================================================================
 * Action Dispatcher
 * ============================================================================ */
static void HandleAction(int action, int param) {
    switch (action) {
        case ACT_WIN_MIN:   ShowWindow(g_S.hwnd, SW_MINIMIZE); return;
        case ACT_WIN_MAX:   ShowWindow(g_S.hwnd, IsZoomed(g_S.hwnd) ? SW_RESTORE : SW_MAXIMIZE); return;
        case ACT_WIN_CLOSE: PostMessageW(g_S.hwnd, WM_CLOSE, 0, 0); return;

        case ACT_HEADER_PLUS:
            g_S.menuOpen = false;
            g_S.draft = CreateDraft{};
            g_S.createOpen = true;
            InvalidateRect(g_S.hwnd, nullptr, FALSE);
            return;

        case ACT_HEADER_BACK:
            if (g_S.page == PAGE_SETTINGS || g_S.page == PAGE_SHIMS) {
                NavigateTo(PAGE_DETAIL, g_S.prevTopPage);
            } else if ((g_S.page == PAGE_SCANNER || g_S.page == PAGE_SYSTEM) && g_S.backTarget == PAGE_DETAIL) {
                NavigateTo(PAGE_DETAIL, g_S.prevTopPage);
            } else {
                NavigateTo(g_S.prevTopPage, PAGE_PROFILES);
            }
            return;

        case ACT_SWITCH_TAB:
            NavigateTo(param == 1 ? PAGE_LIBRARY : PAGE_PROFILES, PAGE_PROFILES);
            return;

        case ACT_TOGGLE_SEARCH:
            g_S.searchOpen = !g_S.searchOpen;
            if (!g_S.searchOpen) g_S.searchText.clear();
            InvalidateRect(g_S.hwnd, nullptr, FALSE);
            return;

        case ACT_CLEAR_SEARCH:
            g_S.searchText.clear();
            InvalidateRect(g_S.hwnd, nullptr, FALSE);
            return;

        case ACT_TOGGLE_MENU:
            g_S.menuOpen = !g_S.menuOpen;
            InvalidateRect(g_S.hwnd, nullptr, FALSE);
            return;

        case ACT_MENU_LANG:
            g_S.lang = IsTr() ? WB_LANG_EN : WB_LANG_TR;
            g_S.menuOpen = false;
            RefreshItems();
            ShowToast(IsTr() ? L"Dil Türkçe olarak ayarlandı" : L"Language switched to English");
            return;

        case ACT_MENU_SCANNER: NavigateTo(PAGE_SCANNER, g_S.page); return;
        case ACT_MENU_SYSTEM:  RefreshDiagnostics(); NavigateTo(PAGE_SYSTEM, g_S.page); return;
        case ACT_MENU_SETUP:
        case ACT_SYS_OPEN_SETUP: {
            g_S.menuOpen = false;
            std::wstring setup = GetOwnDir() + L"\\WinBridgeSetup.exe";
            ShellExecuteW(g_S.hwnd, L"open", setup.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
        case ACT_MENU_ABOUT:
            g_S.menuOpen = false;
            g_S.aboutOpen = true;
            InvalidateRect(g_S.hwnd, nullptr, FALSE);
            return;
        case ACT_ABOUT_CLOSE:
            g_S.aboutOpen = false;
            InvalidateRect(g_S.hwnd, nullptr, FALSE);
            return;

        case ACT_OPEN_DETAIL:
            if (param >= 0 && param < (int)g_S.items.size()) {
                g_S.selectedIdx = param;
                NavigateTo(PAGE_DETAIL, g_S.prevTopPage);
            }
            return;

        case ACT_QUICK_RUN:
            if (param >= 0 && param < (int)g_S.items.size()) {
                LaunchViaRunner(g_S.items[param]);
            }
            return;

        case ACT_GOTO_PAGE: {
            PageId dst = (PageId)param;
            if (dst == PAGE_SYSTEM) RefreshDiagnostics();
            NavigateTo(dst, g_S.page);
            return;
        }

        case ACT_DETAIL_RUN:
            if (!g_S.items.empty()) LaunchViaRunner(g_S.items[g_S.selectedIdx]);
            return;

        case ACT_DETAIL_BROWSE_EXE:
            if (!g_S.items.empty()) {
                std::wstring p;
                if (BrowseForExe(g_S.hwnd, p)) {
                    auto& app = g_S.items[g_S.selectedIdx];
                    app.path = p;
                    app.name = winbridge::ExtractBaseName(p);
                    winbridge::AppProfile prof{ app.path, app.name, app.targetOs, app.flags, app.useIfeo };
                    std::wstring err;
                    winbridge::SaveAppProfile(prof, app.useIfeo, err);
                    RefreshItems();
                    ShowToast(std::wstring(T(L"Bağlandı: ", L"Bound: ")) + app.name);
                }
            }
            return;

        case ACT_DETAIL_OPEN_DIR:
            if (!g_S.items.empty()) {
                const auto& p = g_S.items[g_S.selectedIdx].path;
                if (p.empty()) {
                    ShowToast(T(L"Önce bir .exe dosyası bağla.", L"Bind an .exe file first."), true);
                } else {
                    std::wstring arg = L"/select,\"" + p + L"\"";
                    ShellExecuteW(g_S.hwnd, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
                }
            }
            return;

        case ACT_DETAIL_PATCH_DLLS:
            if (!g_S.items.empty()) RunPatchDlls(g_S.items[g_S.selectedIdx]);
            return;

        case ACT_DETAIL_DELETE:
            if (!g_S.items.empty()) {
                auto& app = g_S.items[g_S.selectedIdx];
                if (!app.isUserProfile) {
                    ShowToast(T(L"Yerleşik AppDB şablonları silinemez.", L"Built-in AppDB presets cannot be deleted."), true);
                    return;
                }
                std::wstring err;
                winbridge::RemoveAppProfile(app.name, err);
                RefreshItems();
                NavigateTo(PAGE_PROFILES, PAGE_PROFILES);
                ShowToast(T(L"Profil kaldırıldı.", L"Profile removed."));
            }
            return;

        case ACT_DETAIL_SCAN:
            if (!g_S.items.empty()) {
                std::wstring target = g_S.items[g_S.selectedIdx].path;
                if (target.empty() && !BrowseForExe(g_S.hwnd, target, L"PE Files (*.exe;*.dll)\0*.exe;*.dll\0All Files (*.*)\0*.*\0"))
                    return;
                g_S.lastScan = winbridge::ScanPeFile(target);
                g_S.hasScan  = g_S.lastScan.valid;
                g_S.scanFilter = 0;
                NavigateTo(PAGE_SCANNER, PAGE_DETAIL);
            }
            return;

        case ACT_SET_TARGET_OS:
            if (!g_S.items.empty()) {
                g_S.items[g_S.selectedIdx].targetOs = (param == 1) ? WB_TARGET_WIN11_24H2 : WB_TARGET_WIN10_22H2;
                InvalidateRect(g_S.hwnd, nullptr, FALSE);
            }
            return;

        case ACT_TOGGLE_IFEO:
            if (!g_S.items.empty()) {
                g_S.items[g_S.selectedIdx].useIfeo = !g_S.items[g_S.selectedIdx].useIfeo;
                InvalidateRect(g_S.hwnd, nullptr, FALSE);
            }
            return;

        case ACT_TOGGLE_FLAG:
            if (!g_S.items.empty()) {
                g_S.items[g_S.selectedIdx].flags ^= (uint32_t)param;
                InvalidateRect(g_S.hwnd, nullptr, FALSE);
            }
            return;

        case ACT_SAVE_PROFILE:
            if (!g_S.items.empty()) {
                auto& app = g_S.items[g_S.selectedIdx];
                winbridge::AppProfile prof{ app.path, app.name, app.targetOs, app.flags, app.useIfeo };
                std::wstring err;
                if (winbridge::SaveAppProfile(prof, app.useIfeo, err)) {
                    app.isUserProfile = true;
                    ShowToast(std::wstring(T(L"Profil kaydedildi: ", L"Profile saved: ")) + app.name);
                } else {
                    ShowToast(err.empty() ? T(L"Kaydetme hatası (IFEO için Yönetici gerekir).", L"Save failed (IFEO requires Admin).") : err, true);
                }
            }
            return;

        case ACT_SCAN_BROWSE: {
            std::wstring p;
            if (BrowseForExe(g_S.hwnd, p, L"PE Binaries (*.exe;*.dll)\0*.exe;*.dll\0All Files (*.*)\0*.*\0")) {
                g_S.lastScan = winbridge::ScanPeFile(p);
                g_S.hasScan  = g_S.lastScan.valid;
                g_S.scanFilter = 0;
                g_S.scrollY = 0;
                InvalidateRect(g_S.hwnd, nullptr, FALSE);
            }
            return;
        }
        case ACT_SCAN_FILTER:
            g_S.scanFilter = param;
            g_S.scrollY = 0;
            InvalidateRect(g_S.hwnd, nullptr, FALSE);
            return;

        case ACT_SYS_SYNC_CERTS: {
            int installed = 0, tlsOk = 0;
            if (WbSyncRootCaStore(&installed, &tlsOk)) {
                RefreshDiagnostics();
                ShowToast(std::to_wstring(installed) + T(L" kök sertifika senkronize edildi.", L" root certificates synchronized."));
            } else {
                ShowToast(T(L"Kök sertifika senkronizasyonu için Yönetici izni gerekir.", L"Administrator privilege required to sync root CAs."), true);
            }
            return;
        }
        case ACT_SYS_TOGGLE_AUTOBRIDGE: {
            auto st = winbridge::QueryAutoBridgeStatus();
            if (st.enabled) {
                uint32_t rem = winbridge::DisableAllAutoBridge();
                InvalidateRect(g_S.hwnd, nullptr, FALSE);
                ShowToast(std::wstring(T(L"Auto-Bridge kapatıldı (", L"Auto-Bridge disabled (")) + std::to_wstring(rem) + L" IFEO).");
            } else {
                std::wstring dir = GetOwnDir();
                uint32_t cat = winbridge::EnableBuiltInAutoBridgeCatalog(dir);
                if (cat == 0) {
                    ShowToast(T(L"Auto-Bridge için Yönetici olarak çalıştır.", L"Run as Administrator to enable Auto-Bridge."), true);
                } else {
                    uint32_t sc = winbridge::ScanStandardInstallDirsForAutoBridge(dir);
                    winbridge::SetAutoBridgeLogonGuard(dir, true);
                    winbridge::LaunchGuardProcess(dir);
                    InvalidateRect(g_S.hwnd, nullptr, FALSE);
                    ShowToast(std::wstring(T(L"Auto-Bridge aktif: ", L"Auto-Bridge armed: ")) + std::to_wstring(cat + sc) + T(L" uygulama hazır!", L" apps ready!"));
                }
            }
            return;
        }
        case ACT_SYS_REFRESH:
            RefreshDiagnostics();
            ShowToast(T(L"Sistem tanılaması yenilendi.", L"System diagnostics refreshed."));
            return;

        /* Create Profile Modal Sheet Actions */
        case ACT_MODAL_CANCEL:
            g_S.createOpen = false;
            InvalidateRect(g_S.hwnd, nullptr, FALSE);
            return;

        case ACT_MODAL_BROWSE_EXE: {
            std::wstring p;
            if (BrowseForExe(g_S.hwnd, p)) {
                g_S.draft.exePath = p;
                g_S.draft.name = winbridge::ExtractBaseName(p);
                InvalidateRect(g_S.hwnd, nullptr, FALSE);
            }
            return;
        }
        case ACT_MODAL_ENV:
            g_S.draft.envPreset = param;
            InvalidateRect(g_S.hwnd, nullptr, FALSE);
            return;
        case ACT_MODAL_OS:
            g_S.draft.targetOs = (param == 1) ? WB_TARGET_WIN11_24H2 : WB_TARGET_WIN10_22H2;
            InvalidateRect(g_S.hwnd, nullptr, FALSE);
            return;
        case ACT_MODAL_IFEO:
            g_S.draft.useIfeo = !g_S.draft.useIfeo;
            InvalidateRect(g_S.hwnd, nullptr, FALSE);
            return;
        case ACT_MODAL_CREATE: {
            if (g_S.draft.exePath.empty()) {
                std::wstring p;
                if (!BrowseForExe(g_S.hwnd, p)) return;
                g_S.draft.exePath = p;
                g_S.draft.name = winbridge::ExtractBaseName(p);
            }
            winbridge::AppProfile prof;
            prof.exe_path  = g_S.draft.exePath;
            prof.exe_name  = g_S.draft.name;
            prof.target_os = g_S.draft.targetOs;
            prof.flags     = WB_FLAGS_DEFAULT;
            prof.use_ifeo  = g_S.draft.useIfeo;
            std::wstring err;
            if (winbridge::SaveAppProfile(prof, prof.use_ifeo, err)) {
                g_S.createOpen = false;
                RefreshItems();
                for (int i = 0; i < (int)g_S.items.size(); ++i) {
                    if (_wcsicmp(g_S.items[i].name.c_str(), prof.exe_name.c_str()) == 0) {
                        g_S.selectedIdx = i;
                        break;
                    }
                }
                NavigateTo(PAGE_DETAIL, PAGE_PROFILES);
                ShowToast(std::wstring(T(L"Profil oluşturuldu: ", L"Profile created: ")) + prof.exe_name);
            } else {
                ShowToast(err.empty() ? T(L"Profil kaydedilemedi.", L"Could not save profile.") : err, true);
            }
            return;
        }
    }
}

/* ============================================================================
 * Hit-Test & Window Procedure
 * ============================================================================ */
static int HitTestPoint(int x, int y) {
    /* Reverse order so overlays & buttons inside rows always win */
    for (int i = (int)g_S.zones.size() - 1; i >= 0; --i) {
        const auto& r = g_S.zones[i].rect;
        if (x >= r.X && x <= r.X + r.Width && y >= r.Y && y <= r.Y + r.Height) {
            return i;
        }
    }
    return -1;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_NCCALCSIZE:
            if (wParam == TRUE) return 0;
            break;

        case WM_GETMINMAXINFO: {
            auto* mmi = (MINMAXINFO*)lParam;
            mmi->ptMinTrackSize.x = DL::WindowMinW;
            mmi->ptMinTrackSize.y = DL::WindowMinH;
            return 0;
        }

        case WM_NCHITTEST: {
            POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            ScreenToClient(hwnd, &pt);
            RECT rc; GetClientRect(hwnd, &rc);
            const int b = 6;
            if (!IsZoomed(hwnd)) {
                bool l = pt.x < b, r = pt.x >= rc.right - b, t = pt.y < b, bm = pt.y >= rc.bottom - b;
                if (t && l) return HTTOPLEFT;
                if (t && r) return HTTOPRIGHT;
                if (bm && l) return HTBOTTOMLEFT;
                if (bm && r) return HTBOTTOMRIGHT;
                if (l) return HTLEFT;
                if (r) return HTRIGHT;
                if (t) return HTTOP;
                if (bm) return HTBOTTOM;
            }
            if (!g_S.createOpen && !g_S.aboutOpen && pt.y < (int)DL::HeaderHeight && HitTestPoint(pt.x, pt.y) < 0) {
                return HTCAPTION;
            }
            return HTCLIENT;
        }

        case WM_MOUSEMOVE: {
            g_S.mousePos = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            int nh = HitTestPoint(g_S.mousePos.x, g_S.mousePos.y);
            if (nh != g_S.hoverIdx) {
                g_S.hoverIdx = nh;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            SetCursor(LoadCursorW(nullptr, nh >= 0 ? IDC_HAND : IDC_ARROW));
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);
            return 0;
        }

        case WM_MOUSELEAVE:
            if (g_S.hoverIdx != -1) {
                g_S.hoverIdx = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_LBUTTONUP: {
            int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
            int idx = HitTestPoint(x, y);
            if (idx >= 0) {
                auto z = g_S.zones[idx];
                HandleAction(z.action, z.param);
            } else if (g_S.menuOpen) {
                g_S.menuOpen = false;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            if (g_S.createOpen || g_S.aboutOpen) return 0;
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            g_S.scrollY = std::clamp(g_S.scrollY - (delta / 2), 0, g_S.maxScrollY);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_CHAR: {
            if (g_S.searchOpen && !g_S.createOpen && !g_S.aboutOpen) {
                wchar_t ch = (wchar_t)wParam;
                if (ch == 8) { /* Backspace */
                    if (!g_S.searchText.empty()) g_S.searchText.pop_back();
                } else if (ch == 27) { /* Escape */
                    g_S.searchOpen = false;
                    g_S.searchText.clear();
                } else if (ch >= 32 && g_S.searchText.size() < 48) {
                    g_S.searchText.push_back(ch);
                }
                g_S.scrollY = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                if (g_S.createOpen) { g_S.createOpen = false; InvalidateRect(hwnd, nullptr, FALSE); }
                else if (g_S.aboutOpen) { g_S.aboutOpen = false; InvalidateRect(hwnd, nullptr, FALSE); }
                else if (g_S.menuOpen)  { g_S.menuOpen = false; InvalidateRect(hwnd, nullptr, FALSE); }
                else if (g_S.page != PAGE_PROFILES && g_S.page != PAGE_LIBRARY) HandleAction(ACT_HEADER_BACK, 0);
                return 0;
            }
            break;

        case WM_TIMER:
            if (wParam == 77) {
                KillTimer(hwnd, 77);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
            RenderWindow(hwnd);
            return 0;

        case WM_DESTROY:
            ClearIcons();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void ApplyInitialCliArgs() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--page=library")       g_S.page = PAGE_LIBRARY;
        else if (a == L"--page=detail")   g_S.page = PAGE_DETAIL;
        else if (a == L"--page=settings") g_S.page = PAGE_SETTINGS;
        else if (a == L"--page=shims")    g_S.page = PAGE_SHIMS;
        else if (a == L"--page=scanner")  g_S.page = PAGE_SCANNER;
        else if (a == L"--page=system")   g_S.page = PAGE_SYSTEM;
        else if (a == L"--page=create")   g_S.createOpen = true;
        else if (a == L"--lang=en")       g_S.lang = WB_LANG_EN;
        else if (a == L"--lang=tr")       g_S.lang = WB_LANG_TR;
    }
    LocalFree(argv);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int nCmdShow) {
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    GdiplusStartupInput gsi;
    ULONG_PTR gdipToken = 0;
    GdiplusStartup(&gdipToken, &gsi, nullptr);

    LANGID uiLang = GetUserDefaultUILanguage();
    g_S.lang = (PRIMARYLANGID(uiLang) == LANG_TURKISH) ? WB_LANG_TR : WB_LANG_EN;
    RefreshDiagnostics();
    RefreshItems();
    ApplyInitialCliArgs();

    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hIcon         = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hIconSm       = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"WinBridgeManagerBottlesClass";
    RegisterClassExW(&wc);

    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    int x = (sw - DL::WindowDefaultW) / 2;
    int y = (sh - DL::WindowDefaultH) / 2;

    g_S.hwnd = CreateWindowExW(
        WS_EX_APPWINDOW,
        wc.lpszClassName,
        L"WinBridge Manager",
        WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU,
        x, y, DL::WindowDefaultW, DL::WindowDefaultH,
        nullptr, nullptr, hInst, nullptr);

    /* Subtle DWM drop shadow on Win7 Aero / Win8.1 / Win10 / Win11 */
    MARGINS m = { 1, 1, 1, 1 };
    DwmExtendFrameIntoClientArea(g_S.hwnd, &m);

    ShowWindow(g_S.hwnd, nCmdShow);
    UpdateWindow(g_S.hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    GdiplusShutdown(gdipToken);
    return (int)msg.wParam;
}
