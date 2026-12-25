# WinBridge v1.6.0 — Real Windows 8.1 Pro Full Cross-Matrix Compatibility Report

**Test Environment:** Real **Windows 8.1 Pro (`NT 6.3.9600`, Turkish)** Hyper-V VM (5 vCPU, 2.4 GB RAM, zero `System32` patches, zero VC++ Redist installed in `System32`)  
**Harness:** [`scripts/gui_mega_matrix.ps1`](../scripts/gui_mega_matrix.ps1) — Interactive Desktop (`Session 1`) across **6 launch combinations × 21 real GUI applications = 126 live GUI tests** + 4 modern Win10+ CLI/runtime apps (**Python 3.15.2**, **Node.js v26.13.1**, **GitHub CLI v2.106.0**, **FFmpeg 9.1 Full**) + **12/12 CTest (`x64` & `x86`)**.  
**Author:** Ervin (2026) | **License:** MIT

---

## Summary Progression (`v0.3.1` → `v0.4.0` → `v1.6.0`)

| Metric | Phase 1 (`v0.3.1`) | Phase 3 (`v0.4.0`) | Current (`v1.6.0`) | Delta |
| :--- | :---: | :---: | :---: | :---: |
| **GUI Apps Opening Live Painted Window on Win8.1 Pro** | 11 / 21 (52%) | 15 / 21 (71%) | **18 / 21 (86%)** | **+7 apps** (`Chrome 159`, `Edge 159`, `VS Code 2026`, `OBS 33.0.3` crisp Turkish, `Blender 5.3`, `RustDesk 1.5`, `LocalSend`) |
| **IFEO Permanent Mode (`IFEO_Win10`, Zero System32)** | **0 / 21** (`0xC0000142`) | **12 / 21 PASS** | **12 / 21 PASS** | Fixed globally (`IFEO\Debugger` + `--ifeo-child` detach) |
| **Win10+ Only Apps Rescued from Raw Win8.1 Crash** | 2 GUI + 4 CLI | 3 GUI + 4 CLI | **7 GUI + 4 CLI** | `Chrome 159`, `Edge 159`, `VS Code 2026`, `OBS 33.0.3`, `LocalSend 1.19`, `CP Editor 7.1`, `Blender 5.3` + `Python 3.15`, `Node v26`, `gh 2.106`, `FFmpeg 9.1` |
| **Core Unit & Integration Suite (`x64` & `x86`)** | 12/12 | 12/12 | **12/12 + Green CI** | Real WDK `winbridge.sys` on `x64` CI |

---

## Full 6-Combination Cross-Matrix (21 Real GUI Apps on Real Windows 8.1 Pro)

| # | Application | Framework / Arch | Raw Win8.1 | WinBridge `v1.6.0` Status | Key Notes | Live Screenshot |
| :-: | :--- | :--- | :---: | :---: | :--- | :---: |
| 1 | **Google Chrome `159.0.8154.113`** | Chromium / Subsys 10.0 (`x64`) | `ERR 193` | **PASS (Live 2026 UI)** | 12 procs (`106.7 MB`), Material You + `AI Modu`, SwiftShader, non-elevated | [chrome159_v160.png](screenshots/mega/chrome159_v160.png) |
| 2 | **Microsoft Edge `159.0.4402.78`** | Chromium / Subsys 10.0 (`x64`) | `ERR 193` | **PASS (Live 2026 UI)** | 13 procs (`112.4 MB`), Copilot `Sohbet et`, CPU compositor, `patch-dlls` | [edge159_v164.png](screenshots/mega/edge159_v164.png) |
| 3 | **Visual Studio Code 2026** | Electron / Subsys 10.0 (`x64`) | `ERR 193` | **PASS (Live Dark UI)** | 8 procs (`190.5 MB`), full Workbench, menus & shortcuts, SwiftShader | [vscode_painted.png](screenshots/mega/vscode_painted.png) |
| 4 | **OBS Studio `33.0.3`** | Qt 6.11.1 / CEF 150 (`x64`) | `0xC0000135` | **PASS (Crisp Turkish UI)** | 75.8 MB, auto `QT_QPA_PLATFORM=windows:fontengine=gdi`, zero tofu glyphs | [obs33_crisp_studio_final.png](screenshots/mega/obs33_crisp_studio_final.png) |
| 5 | **LocalSend 1.19** | Flutter (`x64`) | `0xC0000135` | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [localsend.png](screenshots/mega/localsend.png) |
| 6 | **CP Editor 7.1** | Qt6 (`x64`) | `0xC0000135` | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [cpeditor.png](screenshots/mega/cpeditor.png) |
| 7 | **Blender 5.3 (2026)** | 3D / OpenGL (`x64`) | `ALIVE_NOWIN` | **PASS (Portable Win10)** | Live 3D viewport on real Win8.1 Pro | [blender.png](screenshots/mega/blender.png) |
| 8 | **RustDesk 1.5** | Flutter / Rust (`x64`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [rustdesk.png](screenshots/mega/rustdesk.png) |
| 9 | **Telegram Desktop** | Qt6 (`x64`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [telegram.png](screenshots/mega/telegram.png) |
| 10 | **VLC Media Player** | Qt / Media (`x64`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [vlc.png](screenshots/mega/vlc.png) |
| 11 | **Notepad++ (`x64`)** | Native Win32 (`x64`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [notepadpp_x64.png](screenshots/mega/notepadpp_x64.png) |
| 12 | **Notepad++ 8.9 (`x86`)** | Native Win32 (`x86`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [notepadpp_x86.png](screenshots/mega/notepadpp_x86.png) |
| 13 | **SumatraPDF 3.5 (`x64`)** | Win32 / D2D (`x64`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [sumatrapdf_x64.png](screenshots/mega/sumatrapdf_x64.png) |
| 14 | **SumatraPDF 3.5 (`x86`)** | Win32 / D2D (`x86`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [sumatrapdf_x86.png](screenshots/mega/sumatrapdf_x86.png) |
| 15 | **Everything 1.4 (`x64`)** | Native Win32 (`x64`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [everything_x64.png](screenshots/mega/everything_x64.png) |
| 16 | **Everything 1.4 (`x86`)** | Native Win32 (`x86`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [everything_x86.png](screenshots/mega/everything_x86.png) |
| 17 | **7-Zip FM 24.09 (`x64`)** | Native Win32 (`x64`) | PASS | **PASS (All 5 modes + IFEO)** | Portable Win10/11 GPU/SW + IFEO Permanent | [7zfm.png](screenshots/mega/7zfm.png) |
| 18 | **Spotify Installer** | CEF (`x86`) | PASS | **PASS (All 4 Portable)** | Portable Win10/11 GPU/SW | [spotify_setup.png](screenshots/mega/spotify_setup.png) |
| 19 | **Paint.NET 5.2** | .NET 9 / Direct2D 1.3 (`x64`) | `0xC0000135` | **CoreCLR Boots (D2D 1.3 Gate)** | Passes SSE4.2 `__cpuid`, `hostfxr`, `.NET 9` C# `MainImpl`; stops at Win10 `ID2D1Factory7` (`0x80004002`) | [paintdotnet_cpuid.png](screenshots/mega/paintdotnet_cpuid.png) |
| 20 | **WezTerm** | Rust / ConPTY (`x64`) | `0xC0000139` | `EXIT 101` | Needs `AF_UNIX` Winsock (`10047`) + ConPTY pseudo-console I/O bridge | — |
| 21 | **Alacritty 0.17** | Rust / OpenGL 3.3 (`x64`) | `0xC0000135` | `EXIT 1` (VM GL 1.1) | Hyper-V virtual GPU only exposes OpenGL 1.1 (works on real OpenGL 3.3+ GPUs / Mesa3D) | — |

---

## Key Engineering Breakthroughs (`v1.5.0` → `v1.6.0`)

1. **`UpdateProcThreadAttribute` Hook (`wb_hook_engine.c`):** Accepts Win10-only mitigation/protection/child-process attributes as safe no-ops on Win7/8.1, permanently eliminating Chromium/Electron `SBOX error_code=63` and `NetworkService` crash loops across **Chrome 159**, **Edge 159**, and **VS Code 2026**.
2. **`NtQueryVirtualMemory` Guard (`wb_loader.c`):** Validates `MEM_COMMIT` + readable protection in `WbGetModuleExportA`, eliminating `0xC0000005` crashes on freed/unmapped or `LOAD_LIBRARY_AS_DATAFILE` handles.
3. **Automatic Qt6 GDI Font Engine & 96-DPI Sentinel (`winbridge_run.cpp` + `winbridge_cli.cpp` + `wb_hook_engine.c`):** Automatically defaults `QT_QPA_PLATFORM=windows:fontengine=gdi` on legacy Windows and maps `GetDpiForWindow` via `GetKBCodePage` sentinel → `wb_user!WbGetDpiForWindow` (96 DPI), completely fixing `□` tofu glyphs in **OBS Studio 33.0.3 (`Qt 6.11.1`)**.
4. **Full `.NET 9` CoreCLR Runtime Support (`wb_hook_engine.c` + `wb_ntdll.c` + `winbridge_run.cpp` + `wb_dx.c`):** Hardware `__cpuid` backing for `IsProcessorFeaturePresent`/`RtlIsProcessorFeaturePresent` (SSSE3/SSE4.1/SSE4.2/AVX/AVX2), `LoadLibraryExW` `LOAD_LIBRARY_SEARCH_*` fallback for `hostfxr.dll`, automatic `DOTNET_SYSTEM_GLOBALIZATION_USENLS=1`, and `DXGIDeclareAdapterRemovalSupport`.
