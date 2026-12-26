# WinBridge v1.7.0 — Real Windows 8.1 Pro Full Cross-Matrix Compatibility Report

**Test Environment:** Real **Windows 8.1 Pro (`NT 6.3.9600`, Turkish)** Hyper-V VM (5 vCPU, 2.4 GB RAM, zero `System32` patches)  
**Harness:** [`scripts/gui_mega_matrix.ps1`](../scripts/gui_mega_matrix.ps1) — Interactive Desktop (`Session 1`) across **Wave 1 (21 GUI apps × 6 combinations = 126 live tests)** + **Wave 2 Big App Pack** + 4 modern Win10+ CLI/runtime apps (**Python 3.15.2**, **Node.js v26.13.1**, **GitHub CLI v2.106.0**, **FFmpeg 9.1 Full**) + **12/12 CTest (`x64` & `x86`)**.  
**Author:** Ervin (2026) | **License:** MIT

---

## Summary Progression (`v0.3.1` → `v1.6.0` → `v1.7.0`)

| Metric | Phase 1 (`v0.3.1`) | `v1.6.0` | **Current (`v1.7.0`)** | Delta |
| :--- | :---: | :---: | :---: | :--- |
| **Wave 1 GUI Apps Opening Live Painted Window on Win8.1 Pro** | 11 / 21 (52%) | 18 / 21 (86%) | **19 / 21 (90.5%)** | **+8 apps** (`Chrome 159`, `Edge 159`, `VS Code 2026`, `OBS 33.0.3` crisp Turkish, `Alacritty 0.17` via Mesa3D, `Blender 5.3`, `RustDesk 1.5`, `LocalSend`) |
| **Wave 2 Major 2026 Apps Verified Live on Win8.1 Pro** | — | — | **Brave `159.1.101.68` PASS + Steam `x86` Live Updater** | Plus `KeePassXC 2.8.0` Qt6 window boot & `Firefox 2026` `xul.dll` load + breakaway fix |
| **Win10 API-Set Pure-Forwarder DLLs (`win10_shims/`)** | 6 | 8 | **15** | Added `version`, `libraryloader`, `heap-l2`, `kernel32-legacy-ansi` (`SetDllDirectoryA`), `security-systemfunctions`, `ntuser-sysparams`, `core-file-l1-2-2` |
| **IFEO Permanent Mode (`IFEO_Win10`, Zero System32)** | 0 / 21 (`0xC0000142`) | 12 / 21 PASS | **12 / 21 PASS** | Fixed globally (`IFEO\Debugger` + `--ifeo-child` detach) |
| **Core Unit & Integration Suite (`x64` & `x86`)** | 12/12 | 12/12 + Green CI | **12/12 + Green CI** | Real WDK `winbridge.sys` on `x64` CI |

---

## Wave 1: Full 21-App Cross-Matrix on Real Windows 8.1 Pro (`19 / 21 — 90.5%`)

| # | Application | Framework / Arch | Raw Win8.1 | WinBridge `v1.7.0` Status | Key Notes | Live Screenshot |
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
| 20 | **Paint.NET 5.2** | .NET 9 / Direct2D 1.3 (`x64`) | `0xC0000135` | **CoreCLR Boots (D2D 1.3 Gate)** | Passes SSE4.2 `__cpuid`, `hostfxr`, `.NET 9` C# `MainImpl`; stops at Win10 `ID2D1Factory7` (`0x80004002`) | [paintdotnet_cpuid.png](screenshots/mega/paintdotnet_cpuid.png) |
| 21 | **WezTerm** | Rust / ConPTY (`x64`) | `0xC0000139` | `EXIT 101` | Needs `AF_UNIX` Winsock (`10047`) + ConPTY pseudo-console I/O bridge | — |

---

## Wave 2: Additional 2026 Major Desktop Apps (Real Windows 8.1 Pro)

| Application | Framework / Arch | WinBridge `v1.7.0` Status | Exact Verified Telemetry & Honest Blockers | Screenshot |
| :--- | :--- | :---: | :--- | :---: |
| **Brave Browser `159.1.101.68` (2026)** | Chromium / Subsys 10.0 (`x64`) | **PASS (Live HTTPS 2026 UI)** | 7 procs (`108.7 MB`), loads `github.com/ervinnasiri-99/WinBridge` live over HTTPS with Brave Shields & Leo AI | [brave101_live.png](screenshots/mega/brave101_live.png) |
| **Steam (2026 Client)** | WOW64 (`x86`) | **PASS (Live Updater / Extractor)** | 630.5 MB live `Updating Steam... Extracting package...` window on Win8.1 Pro (`winbridge-run x86`) | [steam_v170.png](screenshots/mega/steam_v170.png) |
| **KeePassXC `2.8.0`** | Qt 6 (`x64`) | **Partial (Window Opens)** | Unblocked via `SetDllDirectoryA` forwarder + VC++ redist; opens `816×639` frame (`44.5 MB`), client area black (Qt6 D3D backing store WIP) | — |
| **HandBrake `1.12.0`** | `.NET 10` WPF (`x64`) | **Partial (AppHost Boots)** | Native `.NET 10.0.16` apphost GUI launches cleanly on Win8.1 Pro; prompts for `.NET 10 Desktop Runtime` (not bundled in portable zip) | — |
| **Mozilla Firefox (2026 Latest)** | Gecko / `xul.dll` (`x64`) | **WIP (Past XPCOM)** | `xul.dll` (`GetSystemCpuSetInformation -> GlobalFix`) & `MapViewOfFileNuma2` + `CREATE_BREAKAWAY_FROM_JOB` retry all succeed; hits `firefox.exe+0x46EC3` IPC guard | — |
| **qBittorrent `5.3.1`** | Qt 6 (`x64`) | **WIP (Exits 0)** | `GetDpiForSystem -> OemKeyScan` & `GetTempPath2W` bridged cleanly; exits `0` during Qt6 startup | — |

---

## Key Engineering Breakthroughs (`v1.5.0` → `v1.7.0`)

1. **Official WinBridge Design System v1.0 & Bottles-Style Manager (`WinBridgeMgr.exe`):** Complete brand kit ([`assets/brand/winbridge-logo.svg`](../assets/brand/winbridge-logo.svg), 7-res [`winbridge.ico`](../assets/brand/winbridge.ico), [`wb_design_tokens.h`](../include/winbridge/wb_design_tokens.h), [`DESIGN_SYSTEM.md`](DESIGN_SYSTEM.md)) and zero-bloat native C++20/GDI+ Libadwaita/Bottles Manager verified live on Windows 8.1 Pro.
2. **15 Win10 API-Set Pure-Forwarder DLLs (`win10_shims/`):** Prevents `0xC0000135` across Chromium, Electron, Qt6, Flutter, Rust, and `.NET` apps without modifying `System32`.
3. **Runtime IAT Sentinels & Child Process Breakaway (`wb_hook_engine.c` + `winbridge_cli.cpp`):** `UpdateProcThreadAttribute` no-op filter, `CREATE_BREAKAWAY_FROM_JOB` retry fallback, `GetDpiForWindow -> GetKBCodePage`, `GetDpiForSystem -> OemKeyScan`, and `GetSystemCpuSetInformation -> GlobalFix`.
4. **Full Kernel/Qt6/`.NET 9` Additions (`wb_kernel.c` + `wb_ntdll.c` + `winbridge_run.cpp`):** Hardware `__cpuid` (SSSE3–AVX2), `GetTempPath2W/A`, `MapViewOfFileNuma2`, `IsUserCetAvailableInEnvironment`, automatic `QT_QPA_PLATFORM=windows:fontengine=gdi` (zero Qt6 tofu glyphs!), and `DOTNET_SYSTEM_GLOBALIZATION_USENLS=1`.
