# WinBridge v0.4.0 — Real Windows 8.1 Pro Full Cross-Matrix Compatibility Report

**Test Environment:** Real **Windows 8.1 Pro (`NT 6.3.9600`, Turkish)** Hyper-V VM (5 vCPU, 2.4 GB RAM, zero `System32` patches, zero VC++ Redist installed in `System32`)  
**Harness:** [`scripts/gui_mega_matrix.ps1`](../scripts/gui_mega_matrix.ps1) — Interactive Desktop (`Session 1`) across **6 launch combinations × 21 real GUI applications = 126 live GUI tests** + 4 modern Win10+ CLI/runtime apps (**Python 3.15.2**, **Node.js v26.13.1**, **GitHub CLI v2.106.0**, **FFmpeg 9.1 Full**) + **12/12 CTest (`x64` & `x86`)**.  
**Author:** Ervin (2026) | **License:** MIT

---

## Summary (Phase 1 Baseline → Phase 3 `v0.4.0` Batch-Fixed)

| Metric | Phase 1 (`v0.3.1`) | Phase 3 (`v0.4.0`) | Delta |
| :--- | :---: | :---: | :---: |
| **GUI Apps Opening Visible Window via WinBridge** | 11 / 21 (52%) | **14 / 21 (67%)** | **+3 apps** (`Blender 5.3`, `RustDesk 1.5`, `LocalSend` IFEO) |
| **IFEO Permanent Mode (`IFEO_Win10`, Zero System32)** | **0 / 21** (`0xC0000142`) | **12 / 21 PASS** | **Fixed globally** (`IFEO\Debugger` + `--ifeo-child` detach) |
| **Win10+ Only Apps Rescued from Raw Win8.1 Crash** | 2 GUI + 4 CLI | **3 GUI + 4 CLI** | `LocalSend 1.19` (Flutter), `CP Editor 7.1` (Qt6), `Blender 5.3` + `Python 3.15`, `Node v26`, `gh 2.106`, `FFmpeg 9.1` |
| **Core Unit & Integration Suite (`x64` & `x86` on Win8.1)** | 12/12 | **12/12 (`x64` & `x86`)** | 100% Pass |

---

## Full 6-Combination Cross-Matrix (21 Real GUI Apps on Real Windows 8.1 Pro)

| # | Application | Framework / Arch | Raw Win8.1 | Portable Win10 (GPU) | Portable Win10 (SW) | Portable Win11 (GPU) | Portable Win11 (SW) | IFEO Permanent (`Win10`) | Live Screenshot |
| :-: | :--- | :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| 1 | **LocalSend 1.19** | Flutter (`x64`) | `FAIL 0xC0000135` | **PASS** | **PASS** | **PASS** | **PASS** | **PASS** | [localsend.png](screenshots/mega/localsend.png) |
| 2 | **CP Editor 7.1** | Qt6 (`x64`) | `FAIL 0xC0000135` | **PASS** | **PASS** | **PASS** | **PASS** | **PASS** | [cpeditor.png](screenshots/mega/cpeditor.png) |
| 3 | **Blender 5.3 (2026)** | 3D / OpenGL (`x64`) | `ALIVE_NOWIN` | **PASS** | `ALIVE_NOWIN` | `ALIVE_NOWIN` | `ALIVE_NOWIN` | `ALIVE_NOWIN` | [blender.png](screenshots/mega/blender.png) |
| 4 | **RustDesk 1.5** | Flutter/Rust (`x64`) | PASS | **PASS** | **PASS** | **PASS** | **PASS** | **PASS** | [rustdesk.png](screenshots/mega/rustdesk.png) |
| 5 | **Telegram Desktop** | Qt6 (`x64`) | PASS | **PASS** | **PASS** | **PASS** | **PASS** | **PASS** | [telegram.png](screenshots/mega/telegram.png) |
| 6 | **VLC Media Player** | Qt / Media (`x64`) | PASS | **PASS** | **PASS** | **PASS** | **PASS** | **PASS** | [vlc.png](screenshots/mega/vlc.png) |
| 7 | **Notepad++ (`x64`)** | Native Win32 (`x64`) | PASS | **PASS** | **PASS** | **PASS** | **PASS** | **PASS** | [notepadpp_x64.png](screenshots/mega/notepadpp_x64.png) |
| 8 | **Notepad++ 8.9 (`x86`)** | Native Win32 (`x86`) | PASS | **PASS** | **PASS** | **PASS** | **PASS** | **PASS** | [notepadpp_x86.png](screenshots/mega/notepadpp_x86.png) |
| 9 | **SumatraPDF 3.5 (`x64`)** | Win32 / D2D (`x64`) | PASS | **PASS** | **PASS** | **PASS** | **PASS** | **PASS** | [sumatrapdf_x64.png](screenshots/mega/sumatrapdf_x64.png) |
| 10 | **SumatraPDF 3.5 (`x86`)** | Win32 / D2D (`x86`) | PASS | **PASS** | **PASS** | **PASS** | **PASS** | **PASS** | [sumatrapdf_x86.png](screenshots/mega/sumatrapdf_x86.png) |
| 11 | **Everything 1.4 (`x64`)** | Native Win32 (`x64`) | PASS | **PASS** | **PASS** | **PASS** | **PASS** | **PASS** | [everything_x64.png](screenshots/mega/everything_x64.png) |
| 12 | **Everything 1.4 (`x86`)** | Native Win32 (`x86`) | PASS | **PASS** | **PASS** | **PASS** | **PASS** | **PASS** | [everything_x86.png](screenshots/mega/everything_x86.png) |
| 13 | **7-Zip FM 24.09 (`x64`)** | Native Win32 (`x64`) | PASS | **PASS** | **PASS** | **PASS** | **PASS** | **PASS** | [7zfm.png](screenshots/mega/7zfm.png) |
| 14 | **Spotify Installer** | CEF (`x86`) | PASS | **PASS** | **PASS** | **PASS** | **PASS** | `ERR3` | [spotify_setup.png](screenshots/mega/spotify_setup.png) |
| 15 | **VS Code (Electron)** | Electron/Subsys 10.0 (`x64`) | `ERR 193` | `0x80000003` | `0x80000003` | `0x80000003` | `0x80000003` | `TIMEOUT` | — |
| 16 | **Google Chrome 2026** | Chromium/Subsys 10.0 (`x64`) | `ERR 193` | `0xC0000139` | `0xC0000139` | `0xC0000139` | `0xC0000139` | `0xC0000139` | — |
| 17 | **Microsoft Edge 2026** | Chromium/Subsys 10.0 (`x64`) | `ERR 193` | `0xC0000139` | `0xC0000139` | `0xC0000139` | `0xC0000139` | `0xC0000139` | — |
| 18 | **OBS Studio 33.0** | Qt6 / DirectX (`x64`) | `0xC0000135` | `0xC0000135` | `0xC0000135` | `0xC0000135` | `0xC0000135` | `0xC0000135` | — |
| 19 | **Paint.NET 5.2** | .NET 9 / Direct2D (`x64`) | `0xC0000135` | `TIMEOUT` | `TIMEOUT` | `TIMEOUT` | `TIMEOUT` | `TIMEOUT` | — |
| 20 | **WezTerm** | Rust / ConPTY (`x64`) | `0xC0000139` | `EXIT 101` | `EXIT 101` | `EXIT 101` | `EXIT 101` | `EXIT 101` | — |
| 21 | **Alacritty 0.17** | Rust / OpenGL (`x64`) | `0xC0000135` | `EXIT 1` | `EXIT 1` | `EXIT 1` | `EXIT 1` | `EXIT 1` | — |

---

## Diagnosed Next-Phase Progress (`v0.5.0` Breakthroughs on Real Windows 8.1 Pro)

1. **Google Chrome 159 (`2026`):** `Error 193` → `0xC0000139` → **loader wall broken!** `winbridge-cli patch-dlls` fixes `KERNEL32!DiscardVirtualMemory` in `chrome_elf.dll` & `chrome.dll` (`.wb_bak` backed). Chrome 159 now boots straight into `chrome.dll` (`chrome_browser_cloud_management_controller.cc`) and runs for 19s on real Win8.1 Pro before hitting a Chromium `0x80000003` breakpoint.
2. **Microsoft Edge 159 (`2026`):** `Error 193` → `0xC0000139` → **loader wall broken!** Same fix on `msedge_elf.dll` & `msedge.dll`; boots straight into `msedge.dll` for 10.5s before `0x80000003`.
3. **OBS Studio 33.0 (`Qt6`):** `0xC0000135` (`icuuc.dll` missing) → `0xC0000139` → **`0xC0000138`!** Added MIT-licensed `icuuc` converter shim + `icuuc.dll` forwarder (6th Win10 forwarder), `IsWow64Process2` in `wb_kernel.dll`, and `patch-dlls` support for `Qt6Core.dll`, `Qt6Gui.dll`, `Qt6Widgets.dll`, and `obs.dll`.
4. **VS Code (Electron):** `Error 193` → **boots straight into Electron `BrowserMainLoop`** on real Win8.1 Pro; crashes later on GPU/Network child process launch (`error_code=63`).
5. **WezTerm & Alacritty / Paint.NET:** Next-phase targets (`AF_UNIX` + ConPTY, Mesa3D software GL 3.3, .NET 9 Direct2D 1.3).
