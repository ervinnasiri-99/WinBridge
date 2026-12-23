# WinBridge

**Modern Windows 10/11 Compatibility Translation Layer for Windows 7 SP1 & Windows 8.1 (`x64` & `x86`)**  
*Created by Ervin — MIT License*

---

## English Overview

**WinBridge** enables modern Windows 10/11 applications (Chromium/Electron, VSCode, Discord, .NET 8–11, Python 3.13+, Rust, Go, Qt6, modern media/graphics apps) to run cleanly on **Windows 7 SP1 (`NT 6.1.7601`)** and **Windows 8.1 (`NT 6.3.9600`)** without modifying Windows system files on disk.

### Key Architectural Highlights
- **OS-Delta Engine (`NT 6.1 → NT 6.3 → NT 10.0`):** Windows 8.1 keeps its native `NT 6.3` APIs (`WaitOnAddress`, `GetSystemTimePreciseAsFileTime`, `combase`, `DXGI 1.3`, `WinRT v1`) untouched and loads only the `6.3 → 10.0` delta; Windows 7 SP1 activates both deltas cleanly.
- **Hybrid User-Mode + Optional PatchGuard-Safe Driver (`winbridge.sys`):** Works out-of-the-box without Test Signing via per-app IFEO `VerifierDlls` or portable `winbridge-run.exe`. Installing the optional `winbridge.sys` driver unlocks Windows Services support, transparent subsystem bypass, and cross-bitness policy inheritance via documented NT callbacks.
- **Runtime Loader + Virtual API Set Schema v6:** Intercepts `LdrLoadDll`, `LdrGetProcedureAddressEx`, and `LdrResolveDelayLoadedAPI` alongside a real Windows 10 API Set v6 table, avoiding static PE rewrite failures on Go, Rust, .NET CoreCLR, 32-bit CEF, and integrity-checked binaries.
- **Caller-Aware Version Spoofing:** Applications see Windows 10 (`10.0.19045`) or Windows 11 (`10.0.26100`), while host Windows UI DLLs (`comdlg32.dll`, `shell32.dll`, `uxtheme.dll`) see the true host OS—permanently fixing broken File Open/Save (`Ctrl+S`) dialogs.
- **Zero-Bloat Native Tooling (TR / EN):** Pure C11/C++20 Win32 GUI (`WinBridgeMgr.exe`), PE Compatibility Scanner, Portable Runner (`winbridge-run.exe`), CLI (`winbridge-cli.exe`), and Explorer Shell Property Sheet (`wb_shellex.dll`).

---

## Türkçe Özet

**WinBridge**, 2026 yılında düşük donanımlı veya eski bilgisayarlarda **Windows 7 SP1** ve **Windows 8.1** kullanmaya devam eden kullanıcılar için sistem dosyalarına dokunmadan modern Windows 10/11 uygulamalarını çalıştıran, hafif ve açık kaynaklı bir uyumluluk katmanıdır.

- **OS-Delta Motoru:** Windows 8.1 kendi doğal `NT 6.3` fonksiyonlarını koruyarak yalnızca Windows 10 farkını yükler; Windows 7 SP1 ise `6.1 → 6.3 → 10.0` zincirini otomatik devreye alır.
- **Hibrit Mimari:** Test Signing gerektirmeden doğrudan user-mode çalışır; opsiyonel PatchGuard-güvenli `winbridge.sys` sürücüsü kurulduğunda Windows Servisleri ve şeffaf subsystem bypass desteği açılır.
- **Sıfır Şişkinlik (Zero-Bloat):** Saf C11/C++20 ile yazılmış, 1 MB altı bellek kullanan Türkçe/İngilizce arayüz (`WinBridgeMgr.exe`), PE Uyumluluk Tarayıcısı, taşınabilir çalıştırıcı (`winbridge-run.exe`) ve CLI (`winbridge-cli.exe`).

---

## Building (`x64` & `x86`)

Requires Visual Studio 2022 (MSVC) and Windows 10/11 SDK (WDK optional for production `.sys` linking; standalone `/kernel` ABI check runs automatically when WDK is absent):

```powershell
# Build & test x64
cmake --preset x64-release
cmake --build --preset x64-release
ctest --preset x64-release --output-on-failure

# Build & test x86 (WOW64 & 32-bit Windows 7 / 8.1)
cmake --preset x86-release
cmake --build --preset x86-release
ctest --preset x86-release --output-on-failure
```

## Quick Usage

```powershell
# System health & OS-Delta diagnostics
winbridge-cli.exe doctor

# Scan any Windows 10/11 executable for Win7 & Win8.1 compatibility
winbridge-cli.exe scan "C:\Path\To\App.exe"

# Launch an app portably with WinBridge (zero install)
winbridge-run.exe --os=win10 --trace "C:\Path\To\App.exe"

# Register an app permanently via per-app IFEO profile
winbridge-cli.exe enable "C:\Path\To\App.exe" --os=win10 --dpi=pmv2 --tls13
```
