#pragma once
/*
 * WinBridge — Curated Per-Application Compatibility Database & Presets
 * Author: Ervin (2026) | License: MIT
 *
 * Inspired by real-world NT 6.1/6.3 app quirks (Chromium, Discord, Spotify,
 * Steam, Adobe Photoshop, Qt6/Dolphin/Kdenlive, VSCode, .NET 8-11).
 */

#include <stdint.h>
#include "winbridge/wb_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Additional granular compatibility flags */
#define WB_FLAG_NO_DWRITE_OVERRIDE 0x00000400u /* Needed for Adobe Photoshop / Steinberg */
#define WB_FLAG_BYOD_WIN81_DXGI    0x00000800u /* Use user-supplied Win8.1 d3d11/dxgi on Win7 */
#define WB_FLAG_SERVICE_REDIRECT   0x00001000u /* Local DLL redirect for elevated/service helpers */
#define WB_FLAG_WEBAUTHN_BRIDGE    0x00002000u /* webauthn.dll shim (Discord / Passkeys) */
#define WB_FLAG_PASSIVE_MODE       0x00004000u /* No OS spoofing; missing API shims only */

typedef enum WB_COMPAT_PRESET {
    WB_PRESET_WIN10_BALANCED = 0,
    WB_PRESET_WIN11_MODERN   = 1,
    WB_PRESET_WIN10_NODWRITE = 2,
    WB_PRESET_D3D11_GAME_QT6 = 3,
    WB_PRESET_SERVICE_ELEV   = 4,
    WB_PRESET_PASSIVE        = 5
} WB_COMPAT_PRESET;

typedef struct WB_APPDB_RULE {
    const wchar_t*   exe_name;
    WB_COMPAT_PRESET preset;
    uint32_t         target_os;
    uint32_t         flags;
    const wchar_t*   notes;
} WB_APPDB_RULE;

static const WB_APPDB_RULE g_WbAppDb[] = {
    { L"chrome.exe",     WB_PRESET_WIN11_MODERN,   WB_TARGET_WIN11_24H2, WB_FLAGS_DEFAULT | WB_FLAG_WEBAUTHN_BRIDGE,                               L"Caller-aware spoof fixes Ctrl+S; UIA & DComp enabled" },
    { L"msedge.exe",     WB_PRESET_WIN11_MODERN,   WB_TARGET_WIN11_24H2, WB_FLAGS_DEFAULT | WB_FLAG_WEBAUTHN_BRIDGE,                               L"Win11 profile + WebAuthN + DirectComposition" },
    { L"firefox.exe",    WB_PRESET_WIN10_BALANCED, WB_TARGET_WIN10_22H2, WB_FLAGS_DEFAULT,                                                         L"Win10 22H2 + Per-Monitor DPI v2 + TLS 1.3" },
    { L"discord.exe",    WB_PRESET_WIN10_BALANCED, WB_TARGET_WIN10_22H2, WB_FLAGS_DEFAULT | WB_FLAG_WEBAUTHN_BRIDGE,                               L"Electron + WebAuthN + WinRT HSTRING + Child propagation" },
    { L"spotify.exe",    WB_PRESET_WIN10_BALANCED, WB_TARGET_WIN10_22H2, WB_FLAGS_DEFAULT,                                                         L"Unpackaged AppModel (APPMODEL_ERROR_NO_PACKAGE) safe" },
    { L"code.exe",       WB_PRESET_WIN11_MODERN,   WB_TARGET_WIN11_24H2, WB_FLAGS_DEFAULT | WB_FLAG_WEBAUTHN_BRIDGE,                               L"Electron + ConPTY terminal + Caller-aware file dialogs" },
    { L"steam.exe",      WB_PRESET_SERVICE_ELEV,   WB_TARGET_WIN10_22H2, WB_FLAGS_DEFAULT | WB_FLAG_SERVICE_REDIRECT | WB_FLAG_ALLOW_SERVICES,     L"Service redirect + x64/WOW64 child game propagation" },
    { L"photoshop.exe",  WB_PRESET_WIN10_NODWRITE, WB_TARGET_WIN10_22H2, WB_FLAGS_DEFAULT | WB_FLAG_NO_DWRITE_OVERRIDE,                            L"NoDWrite prevents text/UI corruption on Win7/8.1" },
    { L"kdenlive.exe",   WB_PRESET_D3D11_GAME_QT6, WB_TARGET_WIN10_22H2, WB_FLAGS_DEFAULT | WB_FLAG_BYOD_WIN81_DXGI,                               L"Qt6 + DXGI/DXCore + optional BYOD Win8.1 D3D11" },
    { L"dolphin.exe",    WB_PRESET_D3D11_GAME_QT6, WB_TARGET_WIN10_22H2, WB_FLAGS_DEFAULT | WB_FLAG_BYOD_WIN81_DXGI,                               L"Qt6 + DXCore + XAudio 2.9 + D3D12 fallback" },
    { L"pcsx2-qt.exe",   WB_PRESET_D3D11_GAME_QT6, WB_TARGET_WIN10_22H2, WB_FLAGS_DEFAULT | WB_FLAG_BYOD_WIN81_DXGI,                               L"Qt6 + DXCore + D3D11/Vulkan fallback" },
    { L"blender.exe",    WB_PRESET_WIN10_BALANCED, WB_TARGET_WIN10_22H2, WB_FLAGS_DEFAULT,                                                         L"Win10 22H2 + DPI v2 + Modern CRT" }
};

#define WB_APPDB_COUNT (sizeof(g_WbAppDb) / sizeof(g_WbAppDb[0]))

#ifdef __cplusplus
}
#endif
