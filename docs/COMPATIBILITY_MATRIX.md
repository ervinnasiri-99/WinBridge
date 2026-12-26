# WinBridge v2.0.0 — Real Windows 8.1 Pro Full Cross-Matrix Compatibility Report

**Test Environment:** Real **Windows 8.1 Pro (`NT 6.3.9600`, Turkish)** Hyper-V VM (5 vCPU, 2.4 GB RAM, zero `System32` patches)  
**Harness:** [`scripts/gui_mega_matrix.ps1`](../scripts/gui_mega_matrix.ps1) — Interactive Desktop (`Session 1`) across **Wave 1 (21 GUI apps × 6 combinations = 126 live tests)** + **Wave 2 Big App Pack** + 4 modern Win10+ CLI/runtime apps (**Python 3.15.2**, **Node.js v26.13.1**, **GitHub CLI v2.106.0**, **FFmpeg 9.1 Full**) + **20/20 Automated Verification Suite (`x64` & `x86`, live on Host & Real Windows 8.1 Pro)**.  
**Author:** Ervin (2026) | **License:** MIT

---

## Summary Progression (`v0.3.1` → `v1.7.0` → `v2.0.0 Mega-Drop`)

| Metric | Phase 1 (`v0.3.1`) | `v1.7.0` | **Current (`v2.0.0`)** | Delta |
| :--- | :---: | :---: | :---: | :--- |
| **In-Memory `PEB->ApiSetMap` Win10 Contracts** | 502 (OS native) | 502 (OS native) | **1,284 (`+782` live on Win8.1)** | Synthesized v2 (Win7) & v4 (Win8.1) maps covering all **891** Win10 v6 contracts, zero `System32` touch |
| **Standalone Win10 DLLs (`win10_shims/`)** | 6 | 15 | **25** | Added `win32u`, `d3d12core`, `icuin`, `WinTypes`, `CoreUIComponents`, `twinapi.appcore`, `kernel.appcore`, `amsi`, `wldp`, `edputil` |
| **Core Compatibility Shims (`wb_*.dll`)** | 6 | 6 | **7 (+200 new Win10 APIs)** | Added 7th shim `wb_d2d_dwrite.dll` (`ID2D1Factory7` + `IDWriteFactory5`), **100% `kernel32.dll` parity**, **100% `bcrypt.dll` parity**, real **`AF_UNIX`** Winsock bridge, UxTheme Dark Mode `#132–#138` |
| **Wave 1 GUI Apps Opening Live Painted Window on Win8.1 Pro** | 11 / 21 (52%) | 19 / 21 (90.5%) | **19 / 21 (90.5%) + Paint.NET 5.2 passes `D2D1.CreateFactory7`** | `Paint.NET 5.2` (`.NET 9`) now passes `InitializeContext2`, `QueueUserAPC2`, and **`D2D1.CreateFactory7`** via `wb_d2d_dwrite.dll` (next gate: `ID2D1DeviceContext6`) |
| **Wave 2 Major 2026 Apps Verified Live on Win8.1 Pro** | — | Brave 159 + Steam x86 | **Brave `159.1.101.68` PASS + Steam `x86` Live Updater** | Plus `KeePassXC 2.8.0` Qt6 window boot, `HandBrake 1.12.0` `.NET 10` apphost & `Firefox 2026` `xul.dll` load |
| **Core Unit & Integration Suite (`x64` & `x86`)** | 12 / 12 | 12 / 12 + Green CI | **20 / 20 on Host & Real Win8.1 Pro + Green CI** | Covers `PEB->ApiSetMap` v2/v4, 100% `kernel32`, `ntdll` v2, `user32` DPI/Dark, `D2D1Factory7`/`DWrite5`, real `AF_UNIX`, `BCryptHash` SHA-256 KAT, `dx`/`winrt` v2 & all 25 DLLs |

---

## Wave 1: Full 21-App Cross-Matrix on Real Windows 8.1 Pro (`19 / 21 — 90.5%`)

| # | Application | Framework / Arch | Raw Win8.1 | WinBridge `v2.0.0` Status | Key Notes | Live Screenshot |
| :-: | :--- | :--- | :---: | :---: | :--- | :---: |
| 1 | **Google Chrome `159.0.8154.113`** | Chromium / Subsys 10.0 (`x64`) | `ERR 193` | **PASS (Live 2026 UI)** | 12 procs (`106.7 MB`), Material You + `AI Modu`, SwiftShader, non-elevated | [chrome159_v160.png](screenshots/mega/chrome159_v160.png) |
| 2 | **Microsoft Edge `159.0.4402.78`** | Chromium / Subsys 10.0 (`x64`) | `ERR 193` | **PASS (Live 2026 UI)** | 13 procs (`112.4 MB`), Copilot `Sohbet et`, CPU compositor, `patch-dlls` | [edge159_v164.png](screenshots/mega/edge159_v164.png) |
| 3 | **Visual Studio Code 2026** | Electron / Subsys 10.0 (`x64`) | `ERR 193` | **PASS (Live Dark UI)** | 8 procs (`190.5 MB`), full Workbench, menus & shortcuts, SwiftShader | [vscode_painted.png](screenshots/mega/vscode_painted.png) |
| 4 | **OBS Studio `33.0.3`** | Qt 6.11.1 / CEF 150 (`x64`) | `0xC0000135` | **PASS (Crisp Turkish UI)** | 75.8 MB, auto `QT_QPA_PLATFORM=windows:fontengine=gdi`, zero tofu glyphs | [obs33_crisp_studio_final.png](screenshots/mega/obs33_crisp_studio_final.png) |
| 5 | **Alacritty `0.17`** | Rust / OpenGL 3.3 (`x64`) | `0xC0000135` | **PASS (Live Terminal)** | 76.8 MB, live dark terminal with blinking cursor via Mesa3D 26.3.3 software GL 3.3 | [alacritty_mesa_live.png](screenshots/mega/alacritty_mesa_live.png) |
| 6 | **LocalSend 1.19** | Flutter (`x64`) | `0xC0000135` | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [localsend.png](screenshots/mega/localsend.png) |
| 7 | **CP Editor 7.1** | Qt6 (`x64`) | `0xC0000135` | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [cpeditor.png](screenshots/mega/cpeditor.png) |
| 8 | **Blender 5.3 (2026)** | 3D / OpenGL (`x64`) | `ALIVE_NOWIN` | **PASS (Portable Win10)** | Live 3D viewport on real Win8.1 Pro | [blender.png](screenshots/mega/blender.png) |
| 9 | **RustDesk 1.5** | Flutter / Rust (`x64`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [rustdesk.png](screenshots/mega/rustdesk.png) |
| 10 | **Telegram Desktop** | Qt6 (`x64`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [telegram.png](screenshots/mega/telegram.png) |
| 11 | **VLC Media Player** | Qt / Media (`x64`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [vlc.png](screenshots/mega/vlc.png) |
| 12 | **Notepad++ (`x64`)** | Native Win32 (`x64`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [notepadpp_x64.png](screenshots/mega/notepadpp_x64.png) |
| 13 | **Notepad++ 8.9 (`x86`)** | Native Win32 (`x86`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [notepadpp_x86.png](screenshots/mega/notepadpp_x86.png) |
| 14 | **SumatraPDF 3.5 (`x64`)** | Win32 / D2D (`x64`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [sumatrapdf_x64.png](screenshots/mega/sumatrapdf_x64.png) |
| 15 | **SumatraPDF 3.5 (`x86`)** | Win32 / D2D (`x86`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [sumatrapdf_x86.png](screenshots/mega/sumatrapdf_x86.png) |
| 16 | **Everything 1.4 (`x64`)** | Native Win32 (`x64`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [everything_x64.png](screenshots/mega/everything_x64.png) |
| 17 | **Everything 1.4 (`x86`)** | Native Win32 (`x86`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [everything_x86.png](screenshots/mega/everything_x86.png) |
| 18 | **7-Zip FM 24.09 (`x64`)** | Native Win32 (`x64`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [7zfm.png](screenshots/mega/7zfm.png) |
| 19 | **Spotify Installer** | CEF (`x86`) | PASS | **PASS (All 4 Portable)** | Portable Win10/11 GPU/SW | [spotify_setup.png](screenshots/mega/spotify_setup.png) |
| 20 | **Paint.NET 5.2** | .NET 9 / Direct2D 1.3 (`x64`) | `0xC0000135` | **Passes `D2D1.CreateFactory7` (WIP: `ID2D1DeviceContext6`)** | Passes SSE4.2 `__cpuid`, `InitializeContext2`, `QueueUserAPC2`, `.NET 9` C# `MainImpl`, and **`D2D1.CreateFactory7`** via `wb_d2d_dwrite.dll`; next COM layer is `ID2D1DeviceContext6` QI on bitmap render targets | [paintdotnet_cpuid.png](screenshots/mega/paintdotnet_cpuid.png) |
| 21 | **WezTerm** | Rust / ConPTY (`x64`) | `0xC0000139` | **WIP (`AF_UNIX` Bridged; ConPTY Lookup)** | Real `AF_UNIX` Named-Pipe bridge is live in `v2.0.0`; WezTerm's `wezterm-gui.exe` dynamically resolves `CreatePseudoConsole` in `pty\src\win\psuedocon.rs` (tracked for `v2.1`) | — |

---

## Wave 2: Additional 2026 Major Desktop Apps (Real Windows 8.1 Pro)

| Application | Framework / Arch | WinBridge `v2.0.0` Status | Exact Verified Telemetry & Honest Blockers | Screenshot |
| :--- | :--- | :---: | :--- | :---: |
| **Brave Browser `159.1.101.68` (2026)** | Chromium / Subsys 10.0 (`x64`) | **PASS (Live HTTPS 2026 UI)** | 7 procs (`108.7 MB`), loads `github.com/ervinnasiri-99/WinBridge` live over HTTPS with Brave Shields & Leo AI | [brave101_live.png](screenshots/mega/brave101_live.png) |
| **Steam (2026 Client)** | WOW64 (`x86`) | **PASS (Live Updater / Extractor)** | 630.5 MB live `Updating Steam... Extracting package...` window on Win8.1 Pro (`winbridge-run x86`) | [steam_v170.png](screenshots/mega/steam_v170.png) |
| **KeePassXC `2.8.0`** | Qt 6 (`x64`) | **Partial (Window Opens)** | Unblocked via `SetDllDirectoryA` forwarder + VC++ redist; opens `816×639` frame (`44.5 MB`), client area black (Qt6 D3D backing store WIP) | — |
| **HandBrake `1.12.0`** | `.NET 10` WPF (`x64`) | **Partial (AppHost Boots)** | Native `.NET 10.0.16` apphost GUI launches cleanly on Win8.1 Pro; prompts for `.NET 10 Desktop Runtime` (not bundled in portable zip) | — |
| **Mozilla Firefox (2026 Latest)** | Gecko / `xul.dll` (`x64`) | **WIP (Past XPCOM)** | `xul.dll` (`GetSystemCpuSetInformation -> GlobalFix`) & `MapViewOfFileNuma2` + `CREATE_BREAKAWAY_FROM_JOB` retry all succeed; hits `firefox.exe+0x46EC3` IPC guard | — |
| **qBittorrent `5.3.1`** | Qt 6 (`x64`) | **WIP (Exits 0)** | `GetDpiForSystem -> OemKeyScan` & `GetTempPath2W` bridged cleanly; exits `0` during Qt6 startup | — |

---

## Key Engineering Breakthroughs (`v1.5.0` → `v2.0.0 Mega-Drop`)

1. **In-Memory `PEB->ApiSetMap` Hot-Expander (`wb_apiset_peb.cpp` + `wb_apiset_v6_full.h`):** Synthesizes native Win7 v2 and Win8.1 v4 `ApiSetSchema` buffers directly into suspended child processes, expanding Windows 8.1 Pro live from **502 → 1,284 contracts (`+782` Win10 contracts)** with zero `System32` modifications.
2. **100% `kernel32.dll` & `bcrypt.dll` Parity + `ntdll` / `user32` / `uxtheme` v2 (`wb_kernel_v2.c`, `wb_ntdll_v2.c`, `wb_user_v2.c`, `wb_crypto_net_v2.c`):** Over **+200 new Win10 APIs** — all 7 `AppPolicyGet*`, all 5 `CpuSets`, `GetDiskSpaceInformationW/A`, `GeoNames`, `QueueUserAPC2`, `InitializeContext2`, `CreateFileMapping2`, full 20-function `PathCch*`, `WerRegister*`, `NtAllocateVirtualMemoryEx`, `NtCompareObjects`, `RtlAreLongPathsEnabled`, `BCryptHash`, WinHTTP ProxyEx, `Amsi*`/`Wldp*`/`Edp*`, DPI Hosting, and UxTheme Dark Mode ordinals `#132–#138`.
3. **7th Core Shim `wb_d2d_dwrite.dll` & Real `AF_UNIX` Winsock Bridge (`wb_d2d_dwrite.cpp` + `wb_afunix.c`):** Clean-room COM upgrade proxies for `ID2D1Factory3..7` and `IDWriteFactory3..5` (WOFF/WOFF2) plus thread-safe `AF_UNIX` Unix-domain sockets over Win32 Named Pipes, all wired via zero-LoaderLock lazy IAT trampolines.
4. **25 Standalone Win10 DLLs (`win10_shims/`) + BYOD DXVK/vkd3d-proton Deployer:** Zero-`System32` forwarders covering Win10 umbrella DLLs (`win32u.dll`, `d3d12core.dll`, `icuin.dll`, `WinTypes.dll`, `CoreUIComponents.dll`, `twinapi.appcore.dll`, `kernel.appcore.dll`, `amsi.dll`, `wldp.dll`, `edputil.dll`) plus `winbridge-cli dxvk status|deploy`.
5. **Official WinBridge Design System v1.0 & Bottles-Style Manager (`WinBridgeMgr.exe`):** Complete brand kit ([`assets/brand/winbridge-logo.svg`](../assets/brand/winbridge-logo.svg), 7-res [`winbridge.ico`](../assets/brand/winbridge.ico), [`wb_design_tokens.h`](../include/winbridge/wb_design_tokens.h), [`DESIGN_SYSTEM.md`](DESIGN_SYSTEM.md)) and zero-bloat native C++20/GDI+ Libadwaita/Bottles Manager verified live on Windows 8.1 Pro ([`mgr_bottles_system.png`](screenshots/mgr_bottles_system.png)).
