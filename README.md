<div align="center">

<img src="assets/brand/winbridge-logo.png" alt="WinBridge Logo" width="128" height="128" />

# WinBridge

**Next-Generation Windows 10/11 Compatibility Translation Layer for Windows 7 SP1 & Windows 8.1 (`x64` & `x86`)**  
*Created by **Ervin** — Lightweight, Open-Source (MIT), Zero System File Patching*

[![Build & Test](https://github.com/ervinnasiri-99/WinBridge/actions/workflows/build.yml/badge.svg)](https://github.com/ervinnasiri-99/WinBridge/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/ervinnasiri-99/WinBridge?color=14B8A6)](https://github.com/ervinnasiri-99/WinBridge/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-10b981.svg)](LICENSE)
[![Targets](https://img.shields.io/badge/Targets-Win7%20SP1%20%26%20Win8.1-38BDF8.svg)](#architecture)
[![Arch](https://img.shields.io/badge/Arch-x64%20%2B%20x86%20(WOW64)-14B8A6.svg)](#binary-footprint)
[![Design System](https://img.shields.io/badge/Design%20System-v1.0%20Aero--to--Modern-10B981.svg)](docs/DESIGN_SYSTEM.md)

</div>

---

## Real Field Screenshots / Gerçek Saha Görüntüleri

### Bottles-Style Native WinBridge Manager (`WinBridgeMgr.exe` — Design System v1.0 on Real Windows 8.1 Pro)
Built 100% in pure native C++20 + double-buffered GDI+ (zero WebView2/Electron, `< 645 KB` including 7-res `.ico`), combining **Bottles / GNOME Libadwaita** structural clarity with WinBridge's **Aero-to-Modern Bridge** palette ([`docs/DESIGN_SYSTEM.md`](docs/DESIGN_SYSTEM.md)):

| Profiles & AppDB (`Profiller`) | Profile Detail (`Profil Detayı`) |
| :---: | :---: |
| ![WinBridge Manager Profiles](docs/screenshots/mgr_bottles_profiles.png) | ![WinBridge Manager Detail](docs/screenshots/mgr_bottles_detail.png) |

| Create Profile Sheet (`Yeni Profil`) | System, Driver & 2026 Certs (`Sistem`) |
| :---: | :---: |
| ![WinBridge Manager Create Modal](docs/screenshots/mgr_bottles_create.png) | ![WinBridge Manager System](docs/screenshots/mgr_bottles_system.png) |

### Brave Browser `159.1.101.68` (2026, Live GitHub HTTPS + Shields + Leo AI) on Real Windows 8.1 Pro
![Brave Browser 159.1.101.68 Live on Real Windows 8.1 Pro via WinBridge v1.7.0](docs/screenshots/mega/brave101_live.png)

### Google Chrome `159.0.8154.113` (2026) Running Live on Real Windows 8.1 Pro (Build 9600)
![Google Chrome 159.0.8154.113 Live on Real Windows 8.1 Pro via WinBridge v1.6.0](docs/screenshots/mega/chrome159_v160.png)

### Visual Studio Code 2026 Running Live on Real Windows 8.1 Pro (Build 9600)
![Visual Studio Code 2026 Live on Real Windows 8.1 Pro via WinBridge v1.5.0](docs/screenshots/mega/vscode_painted.png)

### Microsoft Edge `159.0.4402.78` (2026 + Copilot) Running Live on Real Windows 8.1 Pro (Build 9600)
![Microsoft Edge 159.0.4402.78 Live on Real Windows 8.1 Pro via WinBridge v1.6.0](docs/screenshots/mega/edge159_v164.png)

### OBS Studio `33.0.3` (`Qt 6.11.1` + `CEF 150`, Crisp Turkish UI) Running Live on Real Windows 8.1 Pro
![OBS Studio 33.0.3 Crisp Turkish Studio UI on Real Windows 8.1 Pro via WinBridge v1.6.0](docs/screenshots/mega/obs33_crisp_studio_final.png)

### Alacritty `0.17` (Rust GPU Terminal via Mesa3D Software GL 3.3) on Real Windows 8.1 Pro
![Alacritty 0.17 Live on Real Windows 8.1 Pro via WinBridge v1.7.0](docs/screenshots/mega/alacritty_mesa_live.png)

### 10-Step Fullscreen Liquid Glass Setup Wizard (`WinBridgeSetup.exe`)
![WinBridge 10-Step Fullscreen Liquid Glass Setup on Real Windows 8.1 Pro](docs/screenshots/win81_setup_live.png)

---

## Why WinBridge? (2026 Ecosystem Comparison)

Millions of older and low-end PCs still rely on **Windows 7 SP1 (`NT 6.1`)** and **Windows 8.1 (`NT 6.3`)**. Existing solutions either ignore Windows 8.1, froze development, or are closed-source and `x64`-only. **WinBridge** unifies the best engineering ideas into a tiny, open-source C11/C++20 translation layer:

| Feature | `i486/VxKex` | `VxKex-NEXT` | `Second System` | **WinBridge (by Ervin)** |
| :--- | :---: | :---: | :---: | :---: |
| **License** | Open Source | Open Source (Paused → Aug '27) | Closed / Paid | **MIT Open Source** |
| **Windows 7 SP1 (`NT 6.1`)** | Yes | Yes | Yes | **Yes (Full OS-Delta)** |
| **Windows 8.1 (`NT 6.3`)** | No | Secondary | Yes | **Yes (Native NT 6.3 + Slim Delta)** |
| **Architectures** | `x64` + `x86` | `x64` + `x86` | `x64` only | **`x64` + `x86` (WOW64 + 32-bit)** |
| **Zero `System32` Patching** | Yes | Yes | Yes | **Yes (100% Non-Invasive)** |
| **Caller-Aware Spoof (`Ctrl+S` Fix)** | No (breaks dialogs) | No (breaks dialogs) | Partial | **Yes (`comdlg32`/`shell32` safe)** |
| **Optional PatchGuard-Safe Driver** | No | No | No | **Yes (`winbridge.sys` NT callbacks)** |
| **VM-less Win7/8.1 Strict Test Mode** | No | No | No | **Yes (`--strict-os=win7\|win81`)** |

---

## Architecture

```mermaid
flowchart TD
    UI["WinBridgeSetup.exe (338.5 KB) • WinBridgeMgr.exe (387.5 KB)\nwinbridge-cli.exe • winbridge-run.exe • wb_shellex.dll"]
    ACT["Per-App IFEO / Portable Runner\n+ Optional PatchGuard-Safe winbridge.sys"]
    LDR["wb_loader.dll (57 KB, Pure ntdll-only, Zero CRT)\nOS-Delta (6.1 vs 6.3) • API Set v6 • Live IAT Redirector • Caller-Aware Spoof"]
    SHIMS["Six Modular Win10/11 Shims (x64 & x86)\nwb_ntdll • wb_kernel • wb_user • wb_com_winrt • wb_crypto_net • wb_dx"]

    UI --> ACT --> LDR --> SHIMS
```

### Core Technical Highlights
- **OS-Delta Engine (`NT 6.1 → NT 6.3 → NT 10.0`):** On Windows 8.1, native `NT 6.3` APIs (`WaitOnAddress`, `GetSystemTimePreciseAsFileTime`, `combase`, `DXGI 1.3`, `WinRT v1`) pass straight through untouched while only the `6.3 → 10.0` delta activates.
- **Caller-Aware Version Spoofing:** Application modules see Windows 10 22H2 (`10.0.19045`) or Windows 11 24H2 (`10.0.26100`), while Windows UI/Shell DLLs (`comdlg32.dll`, `shell32.dll`, `uxtheme.dll`) see the true host OS—permanently fixing Chromium/Electron File Open/Save (`Ctrl+S`) crashes.
- **Pure `ntdll`-Only Early Loader (`57 KB`):** `wb_loader.dll` has zero CRT and zero `kernel32.dll` static imports, safe for early IFEO `VerifierDlls` boot and `winbridge-run.exe` suspended injection.
- **Six Modular Shims:**
  - `wb_ntdll.dll`: `RtlAddGrowableFunctionTable`/`Grow`/`Delete` (**.NET 8–11 CoreCLR**), `RtlGetSystemTimePrecise`, `NtAlertThreadByThreadId`, WNF state store, `NtTestAlert` (Cygwin/MSYS2), `NtCreateSectionEx`.
  - `wb_kernel.dll`: `VirtualAlloc2` (`MEM_RESERVE_PLACEHOLDER`/`MEM_REPLACE_PLACEHOLDER`), `WaitOnAddress`, `SetThreadDescription`/`GetThreadDescription`, ConPTY (`CreatePseudoConsole`), `DiscardVirtualMemory`/`OfferVirtualMemory`, `GetProductInfo`, `AddDllDirectory`, unpackaged AppModel (`APPMODEL_ERROR_NO_PACKAGE`), `icu.dll` exports.
  - `wb_user.dll`: Per-Monitor DPI v2 (`SetProcessDpiAwarenessContext`, `SetThreadDpiAwarenessContext`, `GetDpiForWindow/System`, `GetScaleFactorForMonitor`), Pointer APIs, `UiaDisconnectProvider/AllProviders`, `DwmSetWindowAttribute` dark-mode handler.
  - `wb_com_winrt.dll`: Complete `HSTRING` & `HSTRING_BUFFER` runtime (32-bit CEF / Ubisoft / Electron), `RoGetActivationFactory`, `RoGetAgileReference`, desktop WinRT `UISettings`, `Language`, `Clipboard`, `ToastNotificationManager`, `SystemMediaTransportControls`.
  - `wb_crypto_net.dll`: `BCRYPT_HASH_REUSABLE_FLAG` CNG emulation (**.NET 8–11 crypto**), `ProcessPrng` (**Go & Rust**), `WinHttpWebSocket*`, `webauthn.dll` (**Discord / Passkeys**), `SCH_CREDENTIALS v5 → v4` TLS 1.3 bridge, and 2026 Root CA Store auditor.
  - `wb_dx.dll`: Real DXGI-backed `DXCoreCreateAdapterFactory`, `CreateDirect3D11DeviceFromDXGIDevice` (**Rust**), `DCompositionCreateDevice2/3`, BYOD Win8.1 `dxgi.dll` router, `D3D12CreateDevice` (`WDDM2Win7` / `vkd3d-proton` / `D3D12On7` / clean fallback), `XAudio2Create`.
- **Curated AppDB (`wb_appdb.h`) & Service Redirect:** Pre-tuned compatibility profiles for Chrome, Edge, Firefox, Discord, Spotify, VSCode, Steam, Photoshop (`NoDWrite`), Kdenlive, Dolphin, PCSX2, and Blender.

---

## Real Field Test Results (Verified Live on Real Windows 8.1 Pro & Host)

> **Full Cross-Matrix Compatibility Report:** See [docs/COMPATIBILITY_MATRIX.md](docs/COMPATIBILITY_MATRIX.md) — **19/21 (90.5%)** Wave 1 GUI apps + **Brave Browser `159.1.101.68`**, **Alacritty `0.17` (Rust GL 3.3 via Mesa3D)**, and **Steam `x86` 2026 Client Updater (`630.5 MB`)** verified live on real Windows 8.1 Pro, alongside **Google Chrome `159.0.8154.113` (12 procs)**, **Microsoft Edge `159.0.4402.78` (13 procs)**, **Visual Studio Code 2026 (8 procs)**, **OBS Studio `33.0.3` (`Qt 6.11.1` + `CEF 150`, crisp Turkish GDI text)**, **LocalSend 1.19 (Flutter)**, **CP Editor 7.1 (Qt6)**, **Blender 5.3**, **RustDesk 1.5**, **Telegram Desktop**, **VLC**, **Notepad++ x64/x86**, **SumatraPDF x64/x86**, **Everything x64/x86**, **7-Zip FM**, and **Spotify**; backed by **15 Win10 pure-forwarder DLLs** and **zero-`System32` IFEO permanent mode**!

| Target / Suite | Environment / Mode | Key Verification | Result |
| :--- | :--- | :--- | :---: |
| **Node.js `v26.13.1` (V8 `14.6`, Win10+ Only)** | **Real Windows 8.1 Pro (`NT 6.3.9600`)** | `VerifyVersionInfoW` + `RtlGetVersion` + V8 allocator fix (`require('os').release()` → `10.0.19045`, zero `NODE_SKIP_PLATFORM_CHECK`) | **PASS (`Exit 0`)** |
| **GitHub CLI `gh v2.106.0` (Go, Subsys 10.0)** | **Real Windows 8.1 Pro (`NT 6.3.9600`)** | Automatic Subsystem `10.0 → 6.1` bypass (fixes `Error 193: ERROR_BAD_EXE_FORMAT`) | **PASS (`Exit 0`)** |
| **Python `3.15.2` (Win10+ Only)** | **Real Windows 8.1 Pro (`NT 6.3.9600`)** | `sys.getwindowsversion()` → `10.0.19045` + all 8 Win10 forwarders (`dxcore`, `d3d12`, `webauthn`, `icu`, `icuuc`, `CoreMessaging`, `api-ms-win-core-realtime-l1-1-1`, `xaudio2_9`) | **PASS (`Exit 0`)** |
| **FFmpeg `9.1` Full (`ffmpeg.exe`)** | **Real Windows 8.1 Pro (`NT 6.3.9600`)** | Auto Static-Import Fixup (`KERNEL32!SetThreadDescription`) bypassed `0xC0000139` cleanly | **PASS (`Exit 0`)** |
| **Root CA Sync (`certs sync`)** | **Real Windows 8.1 Pro (`NT 6.3.9600`)** | SHA-256 pinned `ISRG Root X1`, `Google GTS Root R1`, `DigiCert G2` + Schannel TLS 1.2 | **PASS (3/3 OK)** |
| **`WinBridgeSetup.exe` Real Install** | **Real Windows 8.1 Pro (`NT 6.3.9600`)** | 13 core files + 8 Win10 forwarders + Desktop/Start Menu `.lnk` + HKCU ShellEx + Uninstaller | **PASS (`Exit 0`)** |
| **WinBridge CTest Suite (`x64` & `x86`)** | **Real Windows 8.1 Pro (`NT 6.3.9600`)** | All 6 Shims + Loader + Live IAT Redirect | **12 / 12 PASS (both)** |
| **Git `2.56.1` (`git.exe`)** | Live `--strict-os=win7` | 84 imports (55 bridged) | **PASS (`Exit 0`, 100%)** |
| **PowerShell `5.1` (Subsys 10.0)** | Live `--strict-os=win7` | 131 imports | **PASS (`Exit 0`, 100%)** |
| **300 Real Windows EXEs Mass Benchmark** | `scripts/mass_benchmark.ps1` | 299/300 (99.7%) ≥ 95% • 291/300 (97.0%) at 100% | **99.96% Avg Coverage** |

---

## Binary Footprint (Built for Low-End PCs)

| Binary | Size (`x64`) | Role |
| :--- | :---: | :--- |
| `wb_loader.dll` | **57 KB** | Early native `ntdll`-only core loader + Static-Import Fixup Engine + VEH Tracer |
| `wb_ntdll.dll` / `wb_kernel.dll` / `wb_user.dll` / `wb_com_winrt.dll` / `wb_crypto_net.dll` / `wb_dx.dll` | **103.5–140 KB each** | Modular Win10/11 translation shims |
| `win10_shims/*.dll` (`dxcore`, `d3d12`, `webauthn`, `icu`, `icuuc`, `CoreMessaging`, `realtime`, `xaudio2_9`, `version`, `libraryloader`, `heap-l2`, `kernel32-legacy-ansi`, `security-systemfunctions`, `ntuser-sysparams`, `core-file-l1-2-2`) | **2.5–3.5 KB each** | **15** pure-forwarder Win10-only DLLs (prevent `0xC0000135`/`0xC0000138`) |
| `WinBridgeSetup.exe` | **512 KB** | 10-step fullscreen Liquid Glass Setup Wizard + embedded 7-res `.ico` |
| `WinBridgeMgr.exe` | **641 KB** | Bottles-style Native C++20/GDI+ Manager (Design System v1.0 + 7-res `.ico`) |
| `winbridge-cli.exe` / `winbridge-run.exe` | **403 KB / 319 KB** | CLI Doctor, Scanner, Service Redirect & Portable Runner |

---

## Quick Start

Download the latest ZIP from [**GitHub Releases**](https://github.com/ervinnasiri-99/WinBridge/releases), extract anywhere, and run:

```powershell
# Launch the 10-step fullscreen Liquid Glass Setup Wizard
.\WinBridgeSetup.exe

# Run system health, OS-Delta & 2026 Root CA diagnostics
.\winbridge-cli.exe doctor

# Scan any Windows 10/11 .exe or .dll for Win7 & Win8.1 compatibility
.\winbridge-cli.exe scan "C:\Path\To\App.exe" --tr

# Run an app portably with VM-less Strict Windows 7 testing
.\winbridge-run.exe --os=win10 --strict-os=win7 --trace "C:\Path\To\App.exe"

# Deploy local shims for Windows Services / Steam / Launchers (zero System32 edits)
.\winbridge-cli.exe service-redirect "C:\Program Files (x86)\Steam"
```

---

## Building from Source (`x64` & `x86`)

Requires Visual Studio 2022 (MSVC) + Windows 10/11 SDK. Optional: run `scripts\install_dev_env.ps1` as Administrator to install WDK for production `winbridge.sys` linking.

```powershell
cmake --preset x64-release
cmake --build --preset x64-release --parallel
ctest --preset x64-release --output-on-failure

cmake --preset x86-release
cmake --build --preset x86-release --parallel
ctest --preset x86-release --output-on-failure
```

---

## Türkçe Özet

**WinBridge (Ervin tarafından geliştirildi)**, 2026 yılında eski ve düşük donanımlı bilgisayarlarda **Windows 7 SP1** ve **Windows 8.1** kullanmaya devam eden kullanıcılar için geliştirilmiş, sistem dosyalarına (`System32`) kesinlikle dokunmayan, **MIT lisanslı açık kaynak** Windows 10/11 uyumluluk katmanıdır.

- **OS-Delta Motoru:** Windows 8.1 kendi doğal `NT 6.3` API'lerini bozulmadan kullanır; Windows 7 SP1 tam `6.1 → 6.3 → 10.0` köprüsünü devreye alır.
- **Akıllı Sürüm Taklidi (`Ctrl+S` Düzeltmesi):** Uygulamalara Windows 10/11 görünürken `comdlg32.dll` / `shell32.dll` gibi sistem arayüz DLL'lerine gerçek işletim sistemi sürümü döndürülür.
- **VM'siz Katı Test Modu:** Windows 10 üzerinde bile `--strict-os=win7` ve `--strict-os=win81` ile gerçek Windows 7 / 8.1 eksik-API yönlendirmesini canlı test edebilirsiniz.
- **10 Adımlı Tam Ekran Liquid Glass Kurulum:** Yalnızca `312.5 KB` boyutunda, Türkçe & İngilizce destekli modern kurulum deneyimi.

---

<div align="center">
Made with passion by <strong>Ervin</strong> • MIT License
</div>
