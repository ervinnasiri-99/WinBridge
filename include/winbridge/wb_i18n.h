#pragma once
/*
 * WinBridge — Zero-Dependency Bilingual UI Strings (Turkish & English)
 * Author: Ervin (2026) | License: MIT
 */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum WB_LANG {
    WB_LANG_EN = 0,
    WB_LANG_TR = 1
} WB_LANG;

typedef enum WB_STR_ID {
    WB_STR_APP_TITLE = 0,
    WB_STR_SUBTITLE,
    WB_STR_TAB_APPS,
    WB_STR_TAB_SCANNER,
    WB_STR_TAB_SYSTEM,
    WB_STR_BTN_ADD_APP,
    WB_STR_BTN_REMOVE_APP,
    WB_STR_BTN_LAUNCH_PORTABLE,
    WB_STR_BTN_SCAN_FILE,
    WB_STR_BTN_REFRESH,
    WB_STR_BTN_LANG_TOGGLE,
    WB_STR_BTN_DRIVER_INSTALL,
    WB_STR_BTN_DRIVER_UNINSTALL,
    WB_STR_BTN_SYNC_CERTS,
    WB_STR_LBL_TARGET_OS,
    WB_STR_CHK_CALLER_SPOOF,
    WB_STR_CHK_DPI_PMV2,
    WB_STR_CHK_TLS13,
    WB_STR_CHK_DX12,
    WB_STR_CHK_WINRT,
    WB_STR_CHK_PROPAGATE,
    WB_STR_STATUS_READY,
    WB_STR_COUNT
} WB_STR_ID;

static inline const wchar_t* WbGetString(WB_LANG lang, WB_STR_ID id) {
    static const wchar_t* kStrings[2][WB_STR_COUNT] = {
        /* English */
        {
            L"WinBridge Manager v0.1.0 — by Ervin",
            L"Windows 10/11 Compatibility Layer for Windows 7 SP1 & Windows 8.1",
            L"Applications",
            L"PE Compatibility Scanner",
            L"System, Driver & Certs",
            L"Add Application...",
            L"Remove",
            L"Launch Portable",
            L"Scan EXE / DLL...",
            L"Refresh",
            L"Türkçe",
            L"Install Driver (winbridge.sys)",
            L"Uninstall Driver",
            L"Sync 2026 Root CAs",
            L"Spoofed OS:",
            L"Caller-Aware Version Spoof (Fixes Ctrl+S dialogs)",
            L"Per-Monitor DPI v2 Scaling",
            L"TLS 1.3 & Modern Crypto Bridge",
            L"DXGI 1.6 / DXCore / D3D12 Fallback",
            L"WinRT Desktop Bridge (HSTRING / Dark Mode)",
            L"Propagate to Child Processes (x64 & WOW64)",
            L"Ready — WinBridge by Ervin"
        },
        /* Turkish */
        {
            L"WinBridge Yöneticisi v0.1.0 — Ervin",
            L"Windows 7 SP1 ve Windows 8.1 için Windows 10/11 Uyumluluk Katmanı",
            L"Uygulamalar",
            L"PE Uyumluluk Tarayıcısı",
            L"Sistem, Sürücü ve Sertifikalar",
            L"Uygulama Ekle...",
            L"Kaldır",
            L"Taşınabilir Başlat",
            L"EXE / DLL Tara...",
            L"Yenile",
            L"English",
            L"Sürücüyü Kur (winbridge.sys)",
            L"Sürücüyü Kaldır",
            L"2026 Kök Sertifikalarını Eşitle",
            L"Hedef OS:",
            L"Akıllı Sürüm Taklidi (Ctrl+S çökmesini önler)",
            L"Per-Monitor DPI v2 Ölçekleme",
            L"TLS 1.3 ve Modern Kripto Köprüsü",
            L"DXGI 1.6 / DXCore / D3D12 Yönlendirici",
            L"WinRT Masaüstü Köprüsü (HSTRING / Karanlık Mod)",
            L"Alt Süreçlere Yay (x64 ve WOW64)",
            L"Hazır — WinBridge (Ervin tarafından yapıldı)"
        }
    };
    if ((int)id < 0 || id >= WB_STR_COUNT) return L"";
    return kStrings[lang == WB_LANG_TR ? 1 : 0][id];
}

#ifdef __cplusplus
}
#endif
