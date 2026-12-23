/*
 * WinBridge Manager — Zero-Bloat Native Win32 GUI (WinBridgeMgr.exe)
 * Author: Ervin (2026) | License: MIT
 *
 * Built with pure Win32 Common Controls (zero Electron/WebView2/.NET overhead)
 * for smooth performance on low-end Windows 7 SP1 & Windows 8.1 PCs.
 * Supports live Turkish (TR) & English (EN) switching.
 */

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <sstream>

#include "winbridge/wb_common.h"
#include "winbridge/wb_certs.h"
#include "winbridge/wb_i18n.h"
#include "pe_scanner/wb_pe_scanner.h"
#include "common/wb_config_store.h"

#pragma comment(linker,"\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

enum {
    IDC_TAB_MAIN = 1001,
    IDC_BTN_LANG = 1002,
    IDC_LIST_APPS = 1101,
    IDC_BTN_ADD = 1102,
    IDC_BTN_REMOVE = 1103,
    IDC_BTN_LAUNCH = 1104,
    IDC_COMBO_OS = 1105,
    IDC_CHK_SPOOF = 1106,
    IDC_CHK_DPI = 1107,
    IDC_CHK_TLS = 1108,
    IDC_CHK_DX = 1109,
    IDC_CHK_WINRT = 1110,
    IDC_CHK_PROP = 1111,
    IDC_BTN_SCAN = 1201,
    IDC_EDIT_SCAN = 1202,
    IDC_EDIT_SYS = 1301,
    IDC_BTN_REFRESH_SYS = 1302,
    IDC_BTN_SYNC_CERTS = 1303,
    IDC_STATUS_BAR = 1401
};

struct AppUiState {
    WB_LANG lang = WB_LANG_TR;
    int activeTab = 0;
    HFONT hFont = nullptr;
    HFONT hFontMono = nullptr;
    HFONT hFontTitle = nullptr;

    HWND hMain = nullptr;
    HWND hTitle = nullptr;
    HWND hSubtitle = nullptr;
    HWND hBtnLang = nullptr;
    HWND hTab = nullptr;
    HWND hStatus = nullptr;

    /* Tab 0: Applications */
    HWND hListApps = nullptr;
    HWND hBtnAdd = nullptr;
    HWND hBtnRemove = nullptr;
    HWND hBtnLaunch = nullptr;
    HWND hLblOs = nullptr;
    HWND hComboOs = nullptr;
    HWND hChkSpoof = nullptr;
    HWND hChkDpi = nullptr;
    HWND hChkTls = nullptr;
    HWND hChkDx = nullptr;
    HWND hChkWinRt = nullptr;
    HWND hChkProp = nullptr;

    /* Tab 1: PE Scanner */
    HWND hBtnScan = nullptr;
    HWND hEditScan = nullptr;

    /* Tab 2: System, Driver & Certs */
    HWND hEditSys = nullptr;
    HWND hBtnRefreshSys = nullptr;
    HWND hBtnSyncCerts = nullptr;

    std::vector<winbridge::AppProfile> profiles;
};

static AppUiState g_Ui;

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
    return w;
}

static std::wstring NormalizeCrlf(const std::wstring& in) {
    std::wstring out;
    out.reserve(in.size() + 64);
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == L'\n' && (i == 0 || in[i - 1] != L'\r')) out.push_back(L'\r');
        out.push_back(in[i]);
    }
    return out;
}

static void RefreshProfilesList() {
    SendMessageW(g_Ui.hListApps, LB_RESETCONTENT, 0, 0);
    g_Ui.profiles = winbridge::ListAppProfiles();
    for (const auto& p : g_Ui.profiles) {
        std::wstring label = p.exe_name + L"  [" +
            (p.target_os == WB_TARGET_WIN11_24H2 ? L"Win11 24H2" : L"Win10 22H2") +
            L"]  —  " + p.exe_path;
        SendMessageW(g_Ui.hListApps, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    }
}

static void RefreshSystemDiagnostics() {
    WbInitialize();
    uint32_t host  = WbGetHostOs();
    uint32_t delta = WbGetActiveDeltaMask();
    int drv = WbIsKernelDriverAvailable();
    WB_CERT_AUDIT audit = {};
    WbInspectRootCaStore(&audit);

    bool tr = (g_Ui.lang == WB_LANG_TR);
    std::wostringstream os;
    os << L"WinBridge v" << WINBRIDGE_VERSION_STR_W << L" — "
       << (tr ? L"Ervin tarafından geliştirildi (MIT Lisansı)\r\n" : L"Created by Ervin (MIT License)\r\n")
       << L"============================================================\r\n"
       << (tr ? L"Algılanan İşletim Sistemi: " : L"Detected Host OS:          ");
    if (host == WB_HOST_WIN7_SP1)      os << L"Windows 7 SP1 (NT 6.1)\r\n";
    else if (host == WB_HOST_WIN81)    os << L"Windows 8.1 (NT 6.3)\r\n";
    else                               os << L"Windows 10/11 (NT 10.0+ Host/Test)\r\n";

    os << (tr ? L"Aktif OS-Delta Katmanı:    " : L"Active OS-Delta Layer:     ");
    if (delta == WB_DELTA_NONE) os << (tr ? L"Yok (Doğal NT 10.0+)\r\n" : L"None (Native NT 10.0+)\r\n");
    else {
        if (delta & WB_DELTA_NT61_TO_63)  os << L"[NT 6.1 -> 6.3] ";
        if (delta & WB_DELTA_NT63_TO_100) os << L"[NT 6.3 -> 10.0]";
        os << L"\r\n";
    }

    os << (tr ? L"Kernel Sürücüsü (Opsiyonel): " : L"Companion Kernel Driver:   ")
       << (drv ? (tr ? L"BAĞLI (winbridge.sys aktif)\r\n" : L"CONNECTED (winbridge.sys active)\r\n")
               : (tr ? L"Yüklü değil (Saf User-Mode aktif — Test Signing gerekmez)\r\n"
                     : L"Not loaded (Pure User-Mode active — no Test Signing needed)\r\n"));

    os << L"\r\n--- 2026 TLS & Root CA Audit ---\r\n";
    os << (tr ? L"Güvenilen Kök Sertifikalar: " : L"Trusted Root CAs Installed: ") << audit.total_root_certs << L"\r\n";
    os << L"  ISRG Root X1 (Let's Encrypt): " << (audit.has_isrg_root_x1 ? L"OK\r\n" : L"MISSING\r\n");
    os << L"  DigiCert Global Root G2:      " << (audit.has_digicert_root_g2 ? L"OK\r\n" : L"MISSING\r\n");
    os << L"  Google GTS Root R1:           " << (audit.has_gts_root_r1 ? L"OK\r\n" : L"MISSING\r\n");
    os << L"  Schannel TLS 1.2 Client:      " << (audit.tls12_schannel_enabled ? L"Enabled\r\n" : L"Disabled\r\n");
    os << L"  WinBridge TLS 1.3 Bridge:     " << (audit.tls13_capable ? L"Ready\r\n" : L"Unavailable\r\n");

    os << L"\r\n--- Live Loader Ring Buffer (.wblog) ---\r\n";
    WB_LOG_ENTRY entries[32] = {};
    uint32_t n = WbReadLogRing(entries, 32);
    for (uint32_t i = 0; i < n; ++i) {
        os << L"[" << entries[i].seq << L"] (" << Utf8ToWide(entries[i].category) << L") "
           << Utf8ToWide(entries[i].message) << L"\r\n";
    }

    SetWindowTextW(g_Ui.hEditSys, os.str().c_str());
}

static void UpdateTabVisibility() {
    int t = g_Ui.activeTab;
    int s0 = (t == 0) ? SW_SHOW : SW_HIDE;
    int s1 = (t == 1) ? SW_SHOW : SW_HIDE;
    int s2 = (t == 2) ? SW_SHOW : SW_HIDE;

    HWND tab0[] = { g_Ui.hListApps, g_Ui.hBtnAdd, g_Ui.hBtnRemove, g_Ui.hBtnLaunch,
                    g_Ui.hLblOs, g_Ui.hComboOs, g_Ui.hChkSpoof, g_Ui.hChkDpi,
                    g_Ui.hChkTls, g_Ui.hChkDx, g_Ui.hChkWinRt, g_Ui.hChkProp };
    for (HWND h : tab0) ShowWindow(h, s0);

    ShowWindow(g_Ui.hBtnScan, s1);
    ShowWindow(g_Ui.hEditScan, s1);

    ShowWindow(g_Ui.hEditSys, s2);
    ShowWindow(g_Ui.hBtnRefreshSys, s2);
    ShowWindow(g_Ui.hBtnSyncCerts, s2);

    if (t == 2) RefreshSystemDiagnostics();
}

static void ApplyLanguage() {
    WB_LANG l = g_Ui.lang;
    SetWindowTextW(g_Ui.hMain, WbGetString(l, WB_STR_APP_TITLE));
    SetWindowTextW(g_Ui.hTitle, WbGetString(l, WB_STR_APP_TITLE));
    SetWindowTextW(g_Ui.hSubtitle, WbGetString(l, WB_STR_SUBTITLE));
    SetWindowTextW(g_Ui.hBtnLang, WbGetString(l, WB_STR_BTN_LANG_TOGGLE));
    SetWindowTextW(g_Ui.hBtnAdd, WbGetString(l, WB_STR_BTN_ADD_APP));
    SetWindowTextW(g_Ui.hBtnRemove, WbGetString(l, WB_STR_BTN_REMOVE_APP));
    SetWindowTextW(g_Ui.hBtnLaunch, WbGetString(l, WB_STR_BTN_LAUNCH_PORTABLE));
    SetWindowTextW(g_Ui.hLblOs, WbGetString(l, WB_STR_LBL_TARGET_OS));
    SetWindowTextW(g_Ui.hChkSpoof, WbGetString(l, WB_STR_CHK_CALLER_SPOOF));
    SetWindowTextW(g_Ui.hChkDpi, WbGetString(l, WB_STR_CHK_DPI_PMV2));
    SetWindowTextW(g_Ui.hChkTls, WbGetString(l, WB_STR_CHK_TLS13));
    SetWindowTextW(g_Ui.hChkDx, WbGetString(l, WB_STR_CHK_DX12));
    SetWindowTextW(g_Ui.hChkWinRt, WbGetString(l, WB_STR_CHK_WINRT));
    SetWindowTextW(g_Ui.hChkProp, WbGetString(l, WB_STR_CHK_PROPAGATE));
    SetWindowTextW(g_Ui.hBtnScan, WbGetString(l, WB_STR_BTN_SCAN_FILE));
    SetWindowTextW(g_Ui.hBtnRefreshSys, WbGetString(l, WB_STR_BTN_REFRESH));
    SetWindowTextW(g_Ui.hBtnSyncCerts, WbGetString(l, WB_STR_BTN_SYNC_CERTS));
    SetWindowTextW(g_Ui.hStatus, WbGetString(l, WB_STR_STATUS_READY));

    TCITEMW tie = {};
    tie.mask = TCIF_TEXT;
    tie.pszText = const_cast<LPWSTR>(WbGetString(l, WB_STR_TAB_APPS));
    TabCtrl_SetItem(g_Ui.hTab, 0, &tie);
    tie.pszText = const_cast<LPWSTR>(WbGetString(l, WB_STR_TAB_SCANNER));
    TabCtrl_SetItem(g_Ui.hTab, 1, &tie);
    tie.pszText = const_cast<LPWSTR>(WbGetString(l, WB_STR_TAB_SYSTEM));
    TabCtrl_SetItem(g_Ui.hTab, 2, &tie);

    if (g_Ui.activeTab == 2) RefreshSystemDiagnostics();
}

static bool BrowseForExecutable(HWND owner, std::wstring& outPath, bool includeDlls) {
    wchar_t fileBuf[MAX_PATH] = {};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = owner;
    ofn.lpstrFilter = includeDlls
        ? L"Executables & DLLs (*.exe;*.dll)\0*.exe;*.dll\0All Files (*.*)\0*.*\0"
        : L"Applications (*.exe)\0*.exe\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile   = fileBuf;
    ofn.nMaxFile    = MAX_PATH;
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) {
        outPath = fileBuf;
        return true;
    }
    return false;
}

static uint32_t ReadUiFlags() {
    uint32_t f = WB_FLAG_ENABLED | WB_FLAG_SUBSYSTEM_BYPASS;
    if (SendMessageW(g_Ui.hChkSpoof, BM_GETCHECK, 0, 0) == BST_CHECKED) f |= WB_FLAG_CALLER_AWARE_SPOOF;
    if (SendMessageW(g_Ui.hChkDpi,   BM_GETCHECK, 0, 0) == BST_CHECKED) f |= WB_FLAG_DPI_PMV2;
    if (SendMessageW(g_Ui.hChkTls,   BM_GETCHECK, 0, 0) == BST_CHECKED) f |= WB_FLAG_TLS13_BRIDGE;
    if (SendMessageW(g_Ui.hChkDx,    BM_GETCHECK, 0, 0) == BST_CHECKED) f |= WB_FLAG_DX12_FALLBACK;
    if (SendMessageW(g_Ui.hChkWinRt, BM_GETCHECK, 0, 0) == BST_CHECKED) f |= WB_FLAG_WINRT_BRIDGE;
    if (SendMessageW(g_Ui.hChkProp,  BM_GETCHECK, 0, 0) == BST_CHECKED) f |= WB_FLAG_PROPAGATE_CHILDREN;
    return f;
}

static void SetControlFont(HWND h, HFONT f) {
    SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_Ui.hMain = hwnd;
        g_Ui.hFont      = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        g_Ui.hFontTitle = CreateFontW(-18, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        g_Ui.hFontMono  = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Consolas");

        g_Ui.hTitle    = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 16, 12, 560, 24, hwnd, nullptr, nullptr, nullptr);
        g_Ui.hSubtitle = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 16, 36, 560, 18, hwnd, nullptr, nullptr, nullptr);
        g_Ui.hBtnLang  = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 640, 16, 120, 30, hwnd, (HMENU)IDC_BTN_LANG, nullptr, nullptr);

        g_Ui.hTab = CreateWindowW(WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 16, 66, 744, 420, hwnd, (HMENU)IDC_TAB_MAIN, nullptr, nullptr);
        TCITEMW tie = {};
        tie.mask = TCIF_TEXT;
        tie.pszText = const_cast<LPWSTR>(L"Tab");
        TabCtrl_InsertItem(g_Ui.hTab, 0, &tie);
        TabCtrl_InsertItem(g_Ui.hTab, 1, &tie);
        TabCtrl_InsertItem(g_Ui.hTab, 2, &tie);

        /* Tab 0 Controls */
        g_Ui.hListApps  = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY, 32, 108, 712, 160, hwnd, (HMENU)IDC_LIST_APPS, nullptr, nullptr);
        g_Ui.hBtnAdd    = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 32, 278, 150, 30, hwnd, (HMENU)IDC_BTN_ADD, nullptr, nullptr);
        g_Ui.hBtnRemove = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 192, 278, 100, 30, hwnd, (HMENU)IDC_BTN_REMOVE, nullptr, nullptr);
        g_Ui.hBtnLaunch = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 302, 278, 160, 30, hwnd, (HMENU)IDC_BTN_LAUNCH, nullptr, nullptr);

        g_Ui.hLblOs     = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 480, 284, 90, 20, hwnd, nullptr, nullptr, nullptr);
        g_Ui.hComboOs   = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 574, 280, 170, 100, hwnd, (HMENU)IDC_COMBO_OS, nullptr, nullptr);
        SendMessageW(g_Ui.hComboOs, CB_ADDSTRING, 0, (LPARAM)L"Windows 10 22H2 (19045)");
        SendMessageW(g_Ui.hComboOs, CB_ADDSTRING, 0, (LPARAM)L"Windows 11 24H2 (26100)");
        SendMessageW(g_Ui.hComboOs, CB_SETCURSEL, 0, 0);

        g_Ui.hChkSpoof  = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 32, 324, 340, 22, hwnd, (HMENU)IDC_CHK_SPOOF, nullptr, nullptr);
        g_Ui.hChkDpi    = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 32, 352, 340, 22, hwnd, (HMENU)IDC_CHK_DPI, nullptr, nullptr);
        g_Ui.hChkTls    = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 32, 380, 340, 22, hwnd, (HMENU)IDC_CHK_TLS, nullptr, nullptr);
        g_Ui.hChkDx     = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 390, 324, 350, 22, hwnd, (HMENU)IDC_CHK_DX, nullptr, nullptr);
        g_Ui.hChkWinRt  = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 390, 352, 350, 22, hwnd, (HMENU)IDC_CHK_WINRT, nullptr, nullptr);
        g_Ui.hChkProp   = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 390, 380, 350, 22, hwnd, (HMENU)IDC_CHK_PROP, nullptr, nullptr);

        for (HWND chk : { g_Ui.hChkSpoof, g_Ui.hChkDpi, g_Ui.hChkTls, g_Ui.hChkDx, g_Ui.hChkWinRt, g_Ui.hChkProp }) {
            SendMessageW(chk, BM_SETCHECK, BST_CHECKED, 0);
        }

        /* Tab 1 Controls: PE Compatibility Scanner */
        g_Ui.hBtnScan  = CreateWindowW(L"BUTTON", L"", WS_CHILD, 32, 108, 180, 30, hwnd, (HMENU)IDC_BTN_SCAN, nullptr, nullptr);
        g_Ui.hEditScan = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_HSCROLL, 32, 148, 712, 320, hwnd, (HMENU)IDC_EDIT_SCAN, nullptr, nullptr);

        /* Tab 2 Controls: System, Driver & Certs */
        g_Ui.hBtnRefreshSys = CreateWindowW(L"BUTTON", L"", WS_CHILD, 32, 108, 120, 30, hwnd, (HMENU)IDC_BTN_REFRESH_SYS, nullptr, nullptr);
        g_Ui.hBtnSyncCerts  = CreateWindowW(L"BUTTON", L"", WS_CHILD, 162, 108, 220, 30, hwnd, (HMENU)IDC_BTN_SYNC_CERTS, nullptr, nullptr);
        g_Ui.hEditSys       = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_HSCROLL, 32, 148, 712, 320, hwnd, (HMENU)IDC_EDIT_SYS, nullptr, nullptr);

        g_Ui.hStatus = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 16, 496, 744, 20, hwnd, (HMENU)IDC_STATUS_BAR, nullptr, nullptr);

        SetControlFont(g_Ui.hTitle, g_Ui.hFontTitle);
        for (HWND h : { g_Ui.hSubtitle, g_Ui.hBtnLang, g_Ui.hTab, g_Ui.hListApps, g_Ui.hBtnAdd, g_Ui.hBtnRemove,
                        g_Ui.hBtnLaunch, g_Ui.hLblOs, g_Ui.hComboOs, g_Ui.hChkSpoof, g_Ui.hChkDpi, g_Ui.hChkTls,
                        g_Ui.hChkDx, g_Ui.hChkWinRt, g_Ui.hChkProp, g_Ui.hBtnScan, g_Ui.hBtnRefreshSys,
                        g_Ui.hBtnSyncCerts, g_Ui.hStatus }) {
            SetControlFont(h, g_Ui.hFont);
        }
        SetControlFont(g_Ui.hEditScan, g_Ui.hFontMono);
        SetControlFont(g_Ui.hEditSys, g_Ui.hFontMono);

        ApplyLanguage();
        RefreshProfilesList();
        UpdateTabVisibility();
        return 0;
    }

    case WM_NOTIFY: {
        NMHDR* hdr = reinterpret_cast<NMHDR*>(lParam);
        if (hdr && hdr->idFrom == IDC_TAB_MAIN && hdr->code == TCN_SELCHANGE) {
            g_Ui.activeTab = TabCtrl_GetCurSel(g_Ui.hTab);
            UpdateTabVisibility();
        }
        return 0;
    }

    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == IDC_BTN_LANG) {
            g_Ui.lang = (g_Ui.lang == WB_LANG_TR) ? WB_LANG_EN : WB_LANG_TR;
            ApplyLanguage();
        } else if (id == IDC_BTN_ADD) {
            std::wstring path;
            if (BrowseForExecutable(hwnd, path, false)) {
                winbridge::AppProfile p;
                p.exe_path  = path;
                p.exe_name  = winbridge::ExtractBaseName(path);
                p.target_os = (SendMessageW(g_Ui.hComboOs, CB_GETCURSEL, 0, 0) == 1)
                    ? WB_TARGET_WIN11_24H2 : WB_TARGET_WIN10_22H2;
                p.flags     = ReadUiFlags();
                std::wstring err;
                winbridge::SaveAppProfile(p, false, err);
                RefreshProfilesList();
                SetWindowTextW(g_Ui.hStatus, (L"Added: " + p.exe_name).c_str());
            }
        } else if (id == IDC_BTN_REMOVE) {
            int sel = (int)SendMessageW(g_Ui.hListApps, LB_GETCURSEL, 0, 0);
            if (sel >= 0 && (size_t)sel < g_Ui.profiles.size()) {
                std::wstring err;
                winbridge::RemoveAppProfile(g_Ui.profiles[sel].exe_name, err);
                RefreshProfilesList();
            }
        } else if (id == IDC_BTN_LAUNCH) {
            int sel = (int)SendMessageW(g_Ui.hListApps, LB_GETCURSEL, 0, 0);
            if (sel >= 0 && (size_t)sel < g_Ui.profiles.size()) {
                const auto& p = g_Ui.profiles[sel];
                std::wstring args = std::wstring(L"--os=") +
                    (p.target_os == WB_TARGET_WIN11_24H2 ? L"win11" : L"win10") +
                    L" \"" + p.exe_path + L"\"";
                ShellExecuteW(hwnd, L"open", L"winbridge-run.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
            }
        } else if (id == IDC_BTN_SCAN) {
            std::wstring path;
            if (BrowseForExecutable(hwnd, path, true)) {
                auto rep = winbridge::ScanPeFile(path);
                std::string txt = winbridge::FormatPeScanReportText(rep, g_Ui.lang == WB_LANG_TR);
                SetWindowTextW(g_Ui.hEditScan, NormalizeCrlf(Utf8ToWide(txt)).c_str());
            }
        } else if (id == IDC_BTN_REFRESH_SYS) {
            RefreshSystemDiagnostics();
        } else if (id == IDC_BTN_SYNC_CERTS) {
            int ok = WbConfigureTls12Defaults();
            MessageBoxW(hwnd,
                ok ? L"Schannel TLS 1.2 & WinHTTP defaults configured successfully."
                   : L"Run WinBridgeMgr.exe as Administrator to write HKLM Schannel TLS 1.2 defaults.",
                L"WinBridge", MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONWARNING));
            RefreshSystemDiagnostics();
        }
        return 0;
    }

    case WM_DESTROY:
        if (g_Ui.hFont)      DeleteObject(g_Ui.hFont);
        if (g_Ui.hFontTitle) DeleteObject(g_Ui.hFontTitle);
        if (g_Ui.hFontMono)  DeleteObject(g_Ui.hFontMono);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_TAB_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    WNDCLASSW wc = {};
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"WinBridgeMgrWndClass";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"WinBridge Manager — by Ervin",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 792, 565,
        nullptr, nullptr, hInst, nullptr
    );
    if (!hwnd) return 1;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
