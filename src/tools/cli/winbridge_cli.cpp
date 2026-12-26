/*
 * WinBridge — Command-Line Interface & Diagnostics Tool (winbridge-cli.exe)
 * Author: Ervin (2026) | License: MIT
 */

#include <windows.h>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <cstring>

#include "winbridge/wb_common.h"
#include "winbridge/wb_certs.h"
#include "winbridge/wb_ioctl.h"
#include "pe_scanner/wb_pe_scanner.h"
#include "common/wb_config_store.h"
#include "common/wb_autobridge.h"

static void PrintHelp() {
    std::wcout
        << L"WinBridge CLI v" << WINBRIDGE_VERSION_STR_W << L" - Windows 10/11 Layer for Win7 & Win8.1 (by Ervin)\n\n"
        << L"Commands:\n"
        << L"  doctor                               Show OS-Delta, driver, TLS 1.2/1.3 & Root CA health\n"
        << L"  scan <file.exe|dll> [--json] [--tr]  Analyze PE imports & Win7/Win8.1 compatibility %\n"
        << L"  enable <file.exe> [--os=win10|win11] [--ifeo]\n"
        << L"                                       Register per-app WinBridge profile\n"
        << L"  disable <file.exe>                   Remove per-app WinBridge profile\n"
        << L"  list                                 List configured WinBridge app profiles\n"
        << L"  certs [status|sync]                  Audit or sync 2026 pinned Root CAs & Schannel TLS 1.2\n"
        << L"  driver status                        Query optional PatchGuard-safe winbridge.sys driver\n"
        << L"  service-redirect <dir>               Deploy local WinBridge shims for Windows Services / Launchers\n"
        << L"  patch-dlls <dir> [--restore]         Opt-in .wb_bak-backed fixup for sibling DLLs (chrome.dll, Qt6Core.dll)\n"
        << L"  gpu status                           Check Vulkan, DXVK (D3D8-11->Vk) & vkd3d-proton (D3D12->Vk) runtimes\n"
        << L"  gpu install [dxvk|dxvk-legacy|vkd3d|all]\n"
        << L"                                       Auto-fetch official DXVK / vkd3d-proton into LocalAppData\\WinBridge\\runtimes\n"
        << L"  gpu deploy <app_dir> [all|dxvk|vkd3d|clean]\n"
        << L"                                       Deploy or remove per-app DXVK / vkd3d-proton DLLs (zero System32 touch)\n"
        << L"  autobridge status|enable|disable|scan [dir]\n"
        << L"                                       Zero-config automatic interception for Chrome & all Win10/11 apps\n";
}

static int CmdDoctor() {
    WbInitialize();
    uint32_t host  = WbGetHostOs();
    uint32_t delta = WbGetActiveDeltaMask();
    int drv = WbIsKernelDriverAvailable();

    std::wcout << L"=== WinBridge System Doctor v" << WINBRIDGE_VERSION_STR_W << L" (by Ervin) ===\n";
#if defined(_WIN64)
    std::wcout << L"CLI Architecture:     x64\n";
#else
    std::wcout << L"CLI Architecture:     x86 (32-bit / WOW64)\n";
#endif
    std::wcout << L"Detected Host OS:     ";
    if (host == WB_HOST_WIN7_SP1)      std::wcout << L"Windows 7 SP1 (NT 6.1)\n";
    else if (host == WB_HOST_WIN81)    std::wcout << L"Windows 8.1 (NT 6.3)\n";
    else                               std::wcout << L"Windows 10/11 (NT 10.0+ Host/Test Mode)\n";

    std::wcout << L"Active OS-Delta:      ";
    if (delta == WB_DELTA_NONE)        std::wcout << L"None (Native NT 10.0+)\n";
    else {
        if (delta & WB_DELTA_NT61_TO_63)  std::wcout << L"[NT 6.1 -> 6.3] ";
        if (delta & WB_DELTA_NT63_TO_100) std::wcout << L"[NT 6.3 -> 10.0] ";
        if (delta & WB_DELTA_SIMULATED)   std::wcout << L"(Simulated)";
        std::wcout << L"\n";
    }

    std::wcout << L"Kernel Companion:     "
               << (drv ? L"CONNECTED (winbridge.sys active)\n" : L"Not loaded (Pure User-Mode active - no Test Signing needed)\n");

    WB_CERT_AUDIT audit = {};
    if (WbInspectRootCaStore(&audit)) {
        std::wcout << L"Trusted Root CAs:     " << audit.total_root_certs << L" installed\n";
        std::wcout << L"  ISRG Root X1:       " << (audit.has_isrg_root_x1 ? L"OK" : L"MISSING") << L"\n";
        std::wcout << L"  DigiCert Root G2:   " << (audit.has_digicert_root_g2 ? L"OK" : L"MISSING") << L"\n";
        std::wcout << L"  Google GTS Root R1: " << (audit.has_gts_root_r1 ? L"OK" : L"MISSING") << L"\n";
        std::wcout << L"Schannel TLS 1.2:     " << (audit.tls12_schannel_enabled ? L"Enabled" : L"Disabled (run certs sync)") << L"\n";
        std::wcout << L"WinBridge TLS 1.3:    " << (audit.tls13_capable ? L"Ready" : L"Unavailable") << L"\n";
    }

    HMODULE hVk = LoadLibraryW(L"vulkan-1.dll");
    std::wcout << L"Vulkan 1.x Runtime:   " << (hVk ? L"AVAILABLE (Hardware/ICD ready for DXVK & vkd3d-proton)\n"
                                        : L"Not in System32 (use hardware driver or Mesa Lavapipe runtime)\n");
    if (hVk) FreeLibrary(hVk);

    HMODULE hWddm2 = LoadLibraryW(L"d3d12_wddm2.dll");
    std::wcout << L"D3D12 Backend:        " << (hWddm2 ? L"WDDM2Win7 Detected\n" : L"vkd3d-proton / DXGI 1.6 Proxy Ready\n");
    if (hWddm2) FreeLibrary(hWddm2);

    auto profiles = winbridge::ListAppProfiles();
    std::wcout << L"Configured Profiles:  " << profiles.size() << L"\n";
    return 0;
}

static int CmdDriverStatus() {
    HANDLE hDev = CreateFileW(WB_DRV_USER_PATH_W, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hDev == INVALID_HANDLE_VALUE) {
        std::wcout << L"winbridge.sys status: Not loaded (WinBridge user-mode core works without it).\n";
        return 0;
    }

    WB_DRV_VERSION_INFO ver = {};
    DWORD returned = 0;
    if (DeviceIoControl(hDev, IOCTL_WB_GET_VERSION, nullptr, 0, &ver, sizeof(ver), &returned, nullptr)) {
        std::wcout << L"winbridge.sys v" << ver.major << L"." << ver.minor << L"." << ver.patch
                   << L" running on NT " << ver.nt_major << L"." << ver.nt_minor << L"." << ver.nt_build << L"\n"
                   << L"  Process Callback: " << (ver.process_callback_active ? L"Active" : L"Inactive") << L"\n"
                   << L"  Image Callback:   " << (ver.image_callback_active ? L"Active" : L"Inactive") << L"\n";
    }
    WB_DRV_TELEMETRY tel = {};
    if (DeviceIoControl(hDev, IOCTL_WB_GET_TELEMETRY, nullptr, 0, &tel, sizeof(tel), &returned, nullptr)) {
        std::wcout << L"  Policies Active:  " << tel.active_policy_count << L"\n"
                   << L"  Observed Procs:   " << tel.processes_observed << L"\n"
                   << L"  Matched Procs:    " << tel.processes_matched << L"\n"
                   << L"  Services Matched: " << tel.services_matched << L"\n"
                   << L"  Children Prop.:   " << tel.children_propagated << L"\n";
    }
    CloseHandle(hDev);
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        PrintHelp();
        return 0;
    }

    std::wstring cmd = argv[1];
    if (cmd == L"doctor") {
        return CmdDoctor();
    } else if (cmd == L"scan" && argc >= 3) {
        std::wstring file = argv[2];
        bool asJson = false;
        bool tr = false;
        for (int i = 3; i < argc; ++i) {
            if (std::wstring(argv[i]) == L"--json") asJson = true;
            if (std::wstring(argv[i]) == L"--tr")   tr = true;
        }
        auto rep = winbridge::ScanPeFile(file);
        std::cout << (asJson ? winbridge::FormatPeScanReportJson(rep)
                             : winbridge::FormatPeScanReportText(rep, tr));
        return rep.valid ? 0 : 1;
    } else if (cmd == L"enable" && argc >= 3) {
        winbridge::AppProfile p;
        p.exe_path  = argv[2];
        p.exe_name  = winbridge::ExtractBaseName(p.exe_path);
        p.target_os = WB_TARGET_WIN10_22H2;
        p.flags     = WB_FLAGS_DEFAULT;
        bool useIfeo = false;
        for (int i = 3; i < argc; ++i) {
            std::wstring a = argv[i];
            if (a == L"--os=win11") p.target_os = WB_TARGET_WIN11_24H2;
            if (a == L"--ifeo")     useIfeo = true;
        }
        std::wstring err;
        if (!winbridge::SaveAppProfile(p, useIfeo, err)) {
            std::wcerr << L"Failed: " << err << L"\n";
            return 1;
        }
        std::wcout << L"Enabled WinBridge profile for " << p.exe_name << L"\n";
        if (!err.empty()) std::wcout << L"Note: " << err << L"\n";
        return 0;
    } else if (cmd == L"disable" && argc >= 3) {
        std::wstring err;
        winbridge::RemoveAppProfile(argv[2], err);
        std::wcout << L"Removed WinBridge profile for " << argv[2] << L"\n";
        return 0;
    } else if (cmd == L"list") {
        auto list = winbridge::ListAppProfiles();
        std::wcout << L"Configured WinBridge Profiles (" << list.size() << L"):\n";
        for (const auto& p : list) {
            std::wcout << L"  - " << p.exe_name
                       << L" | Target=" << (p.target_os == WB_TARGET_WIN11_24H2 ? L"Win11" : L"Win10")
                       << L" | IFEO=" << (p.use_ifeo ? L"Yes" : L"Portable")
                       << L" | " << p.exe_path << L"\n";
        }
        return 0;
    } else if (cmd == L"certs") {
        std::wstring sub = (argc >= 3) ? argv[2] : L"status";
        if (sub == L"sync") {
            int installed = 0, tlsOk = 0;
            std::wcout << L"Syncing 2026 pinned Root CAs (ISRG Root X1, Google GTS Root R1, DigiCert G2)...\n";
            WbSyncRootCaStore(&installed, &tlsOk);
            std::wcout << L"Installed/Verified: " << installed << L"/3 Root CAs | Schannel TLS 1.2 Config: "
                       << (tlsOk ? L"Updated" : L"Skipped (run as Admin for HKLM)") << L"\n";
        }
        WB_CERT_AUDIT audit = {};
        WbInspectRootCaStore(&audit);
        std::wcout << L"Root CAs: " << audit.total_root_certs
                   << L" | ISRG X1: " << (audit.has_isrg_root_x1 ? L"OK" : L"Missing")
                   << L" | DigiCert G2: " << (audit.has_digicert_root_g2 ? L"OK" : L"Missing")
                   << L" | GTS R1: " << (audit.has_gts_root_r1 ? L"OK" : L"Missing")
                   << L" | TLS 1.2: " << (audit.tls12_schannel_enabled ? L"On" : L"Off") << L"\n";
        return 0;
    } else if (cmd == L"driver") {
        return CmdDriverStatus();
    } else if (cmd == L"service-redirect" && argc >= 3) {
        std::wstring dstDir = argv[2];
        wchar_t selfPath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, selfPath, MAX_PATH);
        std::wstring srcDir(selfPath);
        size_t sl = srcDir.find_last_of(L"\\/");
        srcDir = (sl == std::wstring::npos) ? L"." : srcDir.substr(0, sl);

        const wchar_t* shims[] = {
            L"wb_loader.dll", L"wb_ntdll.dll", L"wb_kernel.dll",
            L"wb_user.dll", L"wb_com_winrt.dll", L"wb_crypto_net.dll", L"wb_dx.dll"
        };
        int copied = 0;
        for (const wchar_t* f : shims) {
            std::wstring s = srcDir + L"\\" + f;
            std::wstring d = dstDir + L"\\" + f;
            if (CopyFileW(s.c_str(), d.c_str(), FALSE)) copied++;
        }
        const wchar_t* fwds[] = {
            L"dxcore.dll", L"d3d12.dll", L"webauthn.dll", L"icu.dll", L"icuuc.dll", L"xaudio2_9.dll"
        };
        int fwdCopied = 0;
        for (const wchar_t* f : fwds) {
            std::wstring s = srcDir + L"\\win10_shims\\" + f;
            std::wstring d = dstDir + L"\\" + f;
            if (CopyFileW(s.c_str(), d.c_str(), FALSE)) fwdCopied++;
        }
        std::wcout << L"Service Redirect deployed " << copied << L"/7 core shims + "
                   << fwdCopied << L"/6 Win10 forwarders to " << dstDir << L"\n";
        return (copied > 0) ? 0 : 1;
    } else if (cmd == L"patch-dlls" && argc >= 3) {
        std::wstring targetDir = argv[2];
        bool restore = (argc >= 4 && std::wstring(argv[3]) == L"--restore");
        auto RvaToOff = [](size_t fileSize, uint32_t rva, const IMAGE_SECTION_HEADER* secs, uint16_t n, size_t& outOff) -> bool {
            for (uint16_t i = 0; i < n; ++i) {
                uint32_t vs = secs[i].Misc.VirtualSize ? secs[i].Misc.VirtualSize : secs[i].SizeOfRawData;
                if (rva >= secs[i].VirtualAddress && rva < secs[i].VirtualAddress + vs) {
                    size_t off = (size_t)secs[i].PointerToRawData + (rva - secs[i].VirtualAddress);
                    if (off < fileSize) { outOff = off; return true; }
                }
            }
            return false;
        };

        auto HostDllHasExport = [](HMODULE hMod, const char* funcName) -> bool {
            if (!hMod || !funcName) return false;
            const auto* base = reinterpret_cast<const uint8_t*>(hMod);
            const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
            if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
            const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
            if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
            DWORD expRva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
            if (!expRva) return false;
            const auto* exp = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(base + expRva);
            const auto* names = reinterpret_cast<const DWORD*>(base + exp->AddressOfNames);
            for (DWORD i = 0; i < exp->NumberOfNames; ++i) {
                const char* cur = reinterpret_cast<const char*>(base + names[i]);
                if (std::strcmp(cur, funcName) == 0) return true;
            }
            return false;
        };

        auto PatchSingleDll = [&](const std::wstring& path) -> int {
            std::wstring bak = path + L".wb_bak";
            if (restore) {
                if (GetFileAttributesW(bak.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    CopyFileW(bak.c_str(), path.c_str(), FALSE);
                    DeleteFileW(bak.c_str());
                    std::wcout << L"[RESTORED] " << path << L"\n";
                    return 1;
                }
                return 0;
            }
            std::ifstream ifs(path, std::ios::binary | std::ios::ate);
            if (!ifs) return 0;
            auto sz = ifs.tellg();
            if (sz < 512) return 0;
            ifs.seekg(0);
            std::vector<uint8_t> buf((size_t)sz);
            if (!ifs.read(reinterpret_cast<char*>(buf.data()), sz)) return 0;
            ifs.close();

            auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(buf.data());
            if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
            size_t ntOff = (size_t)dos->e_lfanew;
            if (ntOff + 4 + sizeof(IMAGE_FILE_HEADER) + 64 > buf.size()) return 0;
            if (*reinterpret_cast<uint32_t*>(buf.data() + ntOff) != IMAGE_NT_SIGNATURE) return 0;
            auto* fh = reinterpret_cast<IMAGE_FILE_HEADER*>(buf.data() + ntOff + 4);
            size_t optOff = ntOff + 4 + sizeof(IMAGE_FILE_HEADER);
            uint16_t magic = *reinterpret_cast<uint16_t*>(buf.data() + optOff);
            bool is64 = (magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC);
            if (!is64 && magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC) return 0;

            bool changed = false;
            uint32_t impRva = 0;
            if (is64) {
                auto* opt = reinterpret_cast<IMAGE_OPTIONAL_HEADER64*>(buf.data() + optOff);
                if (opt->MajorSubsystemVersion > 6 || (opt->MajorSubsystemVersion == 6 && opt->MinorSubsystemVersion > 1)) {
                    opt->MajorOperatingSystemVersion = 6; opt->MinorOperatingSystemVersion = 1;
                    opt->MajorSubsystemVersion = 6;       opt->MinorSubsystemVersion = 1;
                    changed = true;
                }
                impRva = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
            } else {
                auto* opt = reinterpret_cast<IMAGE_OPTIONAL_HEADER32*>(buf.data() + optOff);
                if (opt->MajorSubsystemVersion > 6 || (opt->MajorSubsystemVersion == 6 && opt->MinorSubsystemVersion > 1)) {
                    opt->MajorOperatingSystemVersion = 6; opt->MinorOperatingSystemVersion = 1;
                    opt->MajorSubsystemVersion = 6;       opt->MinorSubsystemVersion = 1;
                    changed = true;
                }
                impRva = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
            }

            auto* secs = reinterpret_cast<IMAGE_SECTION_HEADER*>(buf.data() + optOff + fh->SizeOfOptionalHeader);
            size_t impOff = 0;
            int fixCount = 0;
            if (impRva && RvaToOff(buf.size(), impRva, secs, fh->NumberOfSections, impOff)) {
                for (size_t dIdx = 0; impOff + (dIdx + 1) * sizeof(IMAGE_IMPORT_DESCRIPTOR) <= buf.size(); ++dIdx) {
                    auto* desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(buf.data() + impOff + dIdx * sizeof(IMAGE_IMPORT_DESCRIPTOR));
                    if (desc->Name == 0 && desc->FirstThunk == 0) break;
                    size_t nameOff = 0;
                    if (!RvaToOff(buf.size(), desc->Name, secs, fh->NumberOfSections, nameOff)) continue;
                    char* dllNameMut = reinterpret_cast<char*>(buf.data() + nameOff);
                    const char* dllName = dllNameMut;
                    /* Exact 9-byte redirect: libobs-winrt.dll d3d11.dll -> wb_dx.dll */
                    if (_stricmp(dllName, "d3d11.dll") == 0 &&
                        path.find(L"libobs-winrt.dll") != std::wstring::npos) {
                        std::cout << "  [REDIR] d3d11.dll -> wb_dx.dll (CreateDirect3D11DeviceFromDXGIDevice)\n";
                        std::memcpy(dllNameMut, "wb_dx.dll", 9);
                        changed = true;
                        fixCount++;
                        continue;
                    }
                    if (_stricmp(dllName, "KERNEL32.dll") != 0 &&
                        _stricmp(dllName, "KERNELBASE.dll") != 0 &&
                        _stricmp(dllName, "USER32.dll") != 0 &&
                        _stricmp(dllName, "UIAutomationCore.DLL") != 0) continue;

                    HMODULE hDll = LoadLibraryExA(dllName, nullptr, DONT_RESOLVE_DLL_REFERENCES);
                    if (!hDll) continue;
                    uint32_t oftRva = desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk;
                    size_t oftOff = 0;
                    if (!RvaToOff(buf.size(), oftRva, secs, fh->NumberOfSections, oftOff)) { FreeLibrary(hDll); continue; }
                    size_t ptrSz = is64 ? 8 : 4;
                    for (size_t tIdx = 0; oftOff + (tIdx + 1) * ptrSz <= buf.size(); ++tIdx) {
                        uint64_t tv = is64 ? *reinterpret_cast<uint64_t*>(buf.data() + oftOff + tIdx * 8)
                                           : *reinterpret_cast<uint32_t*>(buf.data() + oftOff + tIdx * 4);
                        if (tv == 0) break;
                        bool byOrd = is64 ? ((tv & 0x8000000000000000ULL) != 0) : ((tv & 0x80000000ULL) != 0);
                        if (byOrd) continue;
                        size_t ibnOff = 0;
                        if (!RvaToOff(buf.size(), (uint32_t)tv, secs, fh->NumberOfSections, ibnOff) || ibnOff + 3 >= buf.size()) continue;
                        char* fn = reinterpret_cast<char*>(buf.data() + ibnOff + 2);
                        if (HostDllHasExport(hDll, fn)) continue;
                        const char* rep = nullptr;
                        if (_stricmp(fn, "DiscardVirtualMemory") == 0)                 rep = "GetLastError";
                        else if (_stricmp(fn, "SetThreadDescription") == 0)            rep = "SetLastError";
                        else if (_stricmp(fn, "IsWow64Process2") == 0)                 rep = "IsWow64Process";
                        else if (_stricmp(fn, "SystemParametersInfoForDpi") == 0)      rep = "SystemParametersInfoW";
                        else if (_stricmp(fn, "GetSystemMetricsForDpi") == 0)          rep = "GetSystemMetrics";
                        else if (_stricmp(fn, "AdjustWindowRectExForDpi") == 0)        rep = "AdjustWindowRectEx";
                        else if (_stricmp(fn, "GetDpiForWindow") == 0)                 rep = "GetKBCodePage"; /* Runtime IAT-hooked by wb_loader -> 96 DPI */
                        else if (_stricmp(fn, "GetDpiForSystem") == 0)                 rep = "OemKeyScan";    /* Runtime IAT-hooked by wb_loader -> 96 DPI */
                        else if (_stricmp(fn, "GetSystemCpuSetInformation") == 0)      rep = "GlobalFix";     /* Runtime IAT-hooked by wb_loader -> wb_kernel */
                        else if (_stricmp(fn, "SetProcessDpiAwarenessContext") == 0)   rep = "SetProcessDPIAware";
                        else if (_stricmp(fn, "EnableNonClientDpiScaling") == 0)       rep = "IsWindowVisible";
                        else if (_stricmp(fn, "IsValidDpiAwarenessContext") == 0)      rep = "IsWindowVisible";
                        else if (_stricmp(fn, "AreDpiAwarenessContextsEqual") == 0)    rep = "IsWindowVisible";
                        else if (_stricmp(fn, "GetWindowDpiAwarenessContext") == 0)    rep = "GetDesktopWindow";
                        else if (_stricmp(fn, "GetThreadDpiAwarenessContext") == 0)    rep = "GetDesktopWindow";
                        else if (_stricmp(fn, "UiaRaiseNotificationEvent") == 0)       rep = "UiaClientsAreListening";
                        if (rep && std::strlen(rep) <= std::strlen(fn)) {
                            std::cout << "  [FIX] " << dllName << "!" << fn << " -> " << rep << "\n";
                            std::memset(fn, 0, std::strlen(fn));
                            std::memcpy(fn, rep, std::strlen(rep));
                            changed = true;
                            fixCount++;
                        }
                    }
                    FreeLibrary(hDll);
                }
            }
            if (changed) {
                if (GetFileAttributesW(bak.c_str()) == INVALID_FILE_ATTRIBUTES) {
                    CopyFileW(path.c_str(), bak.c_str(), TRUE);
                }
                std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
                if (ofs) {
                    ofs.write(reinterpret_cast<const char*>(buf.data()), (std::streamsize)buf.size());
                    std::wcout << L"[PATCHED] " << path << L" (fixes=" << fixCount << L", backup=.wb_bak)\n";
                    return 1;
                }
            }
            return 0;
        };

        int total = 0;
        /* WinBridge v2.2 Universal Recursive PE Fixup (zero hardcoded app names!) */
        std::vector<std::wstring> stack = { targetDir };
        while (!stack.empty()) {
            std::wstring cur = stack.back();
            stack.pop_back();
            WIN32_FIND_DATAW fd = {};
            HANDLE hFind = FindFirstFileW((cur + L"\\*").c_str(), &fd);
            if (hFind == INVALID_HANDLE_VALUE) continue;
            do {
                if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
                std::wstring full = cur + L"\\" + fd.cFileName;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                    if (_wcsicmp(fd.cFileName, L"win10_shims") != 0) stack.push_back(full);
                } else {
                    std::wstring fn(fd.cFileName);
                    if (_wcsnicmp(fn.c_str(), L"wb_", 3) == 0 || _wcsnicmp(fn.c_str(), L"_wb_tmp_", 8) == 0) continue;
                    size_t dot = fn.find_last_of(L'.');
                    if (dot != std::wstring::npos) {
                        std::wstring ext = fn.substr(dot);
                        if (_wcsicmp(ext.c_str(), L".exe") == 0 || _wcsicmp(ext.c_str(), L".dll") == 0) {
                            total += PatchSingleDll(full);
                        }
                    }
                }
            } while (FindNextFileW(hFind, &fd));
            FindClose(hFind);
        }
        std::wcout << L"Done. " << (restore ? L"Restored " : L"Patched ") << total << L" PE binary/binaries (universal scan).\n";
        return 0;
    } else if ((cmd == L"gpu" || cmd == L"dxvk") && argc >= 3) {
        std::wstring sub = argv[2];
        wchar_t localApp[MAX_PATH] = {};
        GetEnvironmentVariableW(L"LOCALAPPDATA", localApp, MAX_PATH);
#if defined(_WIN64)
        const std::wstring archDir = L"x64";
#else
        const std::wstring archDir = L"x86";
#endif
        std::wstring rtRoot   = std::wstring(localApp) + L"\\WinBridge\\runtimes";
        std::wstring dxvkDir  = rtRoot + L"\\dxvk\\" + archDir;
        std::wstring vkd3dDir = rtRoot + L"\\vkd3d-proton\\" + archDir;
        std::wstring mesaDir  = rtRoot + L"\\mesa\\" + archDir;

        const wchar_t* dxvkDlls[]  = { L"d3d8.dll", L"d3d9.dll", L"d3d10core.dll", L"d3d11.dll", L"dxgi.dll" };
        const wchar_t* vkd3dDlls[] = { L"d3d12.dll", L"d3d12core.dll" };

        if (sub == L"status") {
            std::wcout << L"=== WinBridge Proton-Class GPU Stack Status [" << archDir << L"] ===\n";
            HMODULE hVk = LoadLibraryW(L"vulkan-1.dll");
            std::wcout << L"Host vulkan-1.dll:  " << (hVk ? L"PRESENT (Vulkan ready)" : L"Not found (install GPU driver or Mesa Lavapipe)") << L"\n";
            if (hVk) FreeLibrary(hVk);

            int dFound = 0, vFound = 0;
            std::wcout << L"\n[DXVK - Direct3D 8/9/10/11 -> Vulkan] (" << dxvkDir << L")\n";
            for (const wchar_t* f : dxvkDlls) {
                bool ok = (GetFileAttributesW((dxvkDir + L"\\" + f).c_str()) != INVALID_FILE_ATTRIBUTES);
                std::wcout << L"  " << f << L": " << (ok ? L"READY" : L"not installed") << L"\n";
                if (ok) ++dFound;
            }
            std::wcout << L"\n[vkd3d-proton - Direct3D 12 -> Vulkan] (" << vkd3dDir << L")\n";
            for (const wchar_t* f : vkd3dDlls) {
                bool ok = (GetFileAttributesW((vkd3dDir + L"\\" + f).c_str()) != INVALID_FILE_ATTRIBUTES);
                std::wcout << L"  " << f << L": " << (ok ? L"READY" : L"not installed") << L"\n";
                if (ok) ++vFound;
            }
            bool hasMesa = (GetFileAttributesW((mesaDir + L"\\vulkan_lvp.dll").c_str()) != INVALID_FILE_ATTRIBUTES) ||
                           (GetFileAttributesW((mesaDir + L"\\opengl32.dll").c_str()) != INVALID_FILE_ATTRIBUTES);
            std::wcout << L"\n[Mesa3D / Lavapipe Software Fallback] (" << mesaDir << L"): "
                       << (hasMesa ? L"READY" : L"not installed") << L"\n";
            std::wcout << L"\nSummary: DXVK " << dFound << L"/5 | vkd3d-proton " << vFound << L"/2\n";
            std::wcout << L"Tip: Run `winbridge-cli gpu install all` to auto-fetch official DXVK + vkd3d-proton.\n";
            return 0;
        } else if (sub == L"install") {
            std::wstring pkg = (argc >= 4) ? argv[3] : L"all";
            std::wstring psCmd =
                L"powershell -NoProfile -ExecutionPolicy Bypass -Command \""
                L"[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12; "
                L"$rt = Join-Path $env:LOCALAPPDATA 'WinBridge\\runtimes'; "
                L"$tmp = Join-Path $env:TEMP 'wb_gpu_dl'; New-Item -ItemType Directory -Force $tmp,$rt | Out-Null; ";
            if (pkg == L"dxvk" || pkg == L"dxvk-legacy" || pkg == L"all") {
                std::wstring dxvkUrl = (pkg == L"dxvk-legacy")
                    ? L"https://github.com/doitsujin/dxvk/releases/download/v1.10.3/dxvk-1.10.3.tar.gz"
                    : L"https://github.com/doitsujin/dxvk/releases/download/v3.2.1/dxvk-3.2.1.tar.gz";
                psCmd +=
                    L"Write-Host '[WinBridge GPU] Downloading DXVK from " + dxvkUrl + L"...'; "
                    L"$tgz = Join-Path $tmp 'dxvk.tar.gz'; Invoke-WebRequest -UseBasicParsing -Uri '" + dxvkUrl + L"' -OutFile $tgz; "
                    L"$ext = Join-Path $tmp 'dxvk_ext'; New-Item -ItemType Directory -Force $ext | Out-Null; "
                    L"tar -xzf $tgz -C $ext; "
                    L"$sub = Get-ChildItem $ext -Directory | Select-Object -First 1; "
                    L"New-Item -ItemType Directory -Force (Join-Path $rt 'dxvk\\x64'),(Join-Path $rt 'dxvk\\x86') | Out-Null; "
                    L"Copy-Item (Join-Path $sub.FullName 'x64\\*.dll') (Join-Path $rt 'dxvk\\x64\\') -Force; "
                    L"Copy-Item (Join-Path $sub.FullName 'x32\\*.dll') (Join-Path $rt 'dxvk\\x86\\') -Force; "
                    L"Write-Host '[WinBridge GPU] DXVK installed to ' (Join-Path $rt 'dxvk'); ";
            }
            if (pkg == L"vkd3d" || pkg == L"all") {
                psCmd +=
                    L"Write-Host '[WinBridge GPU] Downloading vkd3d-proton v3.2...'; "
                    L"$tz = Join-Path $tmp 'vkd3d.tar.zst'; "
                    L"Invoke-WebRequest -UseBasicParsing -Uri 'https://github.com/HansKristian-Work/vkd3d-proton/releases/download/v3.2/vkd3d-proton-3.2.tar.zst' -OutFile $tz; "
                    L"$ext2 = Join-Path $tmp 'vkd3d_ext'; New-Item -ItemType Directory -Force $ext2 | Out-Null; "
                    L"$sz = 'C:\\Program Files\\7-Zip\\7z.exe'; "
                    L"if (Test-Path $sz) { "
                    L"  $tdir = Join-Path $tmp 'vkd3d_tar'; New-Item -ItemType Directory -Force $tdir | Out-Null; "
                    L"  & $sz x $tz ('-o' + $tdir) -y | Out-Null; "
                    L"  $tf = Get-ChildItem $tdir -Filter '*.tar' | Select-Object -First 1; "
                    L"  if ($tf) { & $sz x $tf.FullName ('-o' + $ext2) -y | Out-Null } "
                    L"} else { tar --zstd -xf $tz -C $ext2 }; "
                    L"$sub2 = Get-ChildItem $ext2 -Directory | Select-Object -First 1; "
                    L"New-Item -ItemType Directory -Force (Join-Path $rt 'vkd3d-proton\\x64'),(Join-Path $rt 'vkd3d-proton\\x86') | Out-Null; "
                    L"Copy-Item (Join-Path $sub2.FullName 'x64\\*.dll') (Join-Path $rt 'vkd3d-proton\\x64\\') -Force; "
                    L"Copy-Item (Join-Path $sub2.FullName 'x86\\*.dll') (Join-Path $rt 'vkd3d-proton\\x86\\') -Force; "
                    L"Write-Host '[WinBridge GPU] vkd3d-proton installed to ' (Join-Path $rt 'vkd3d-proton'); ";
            }
            psCmd += L"\"";
            return _wsystem(psCmd.c_str());
        } else if (sub == L"deploy" && argc >= 4) {
            std::wstring dstDir = argv[3];
            std::wstring mode   = (argc >= 5) ? argv[4] : L"all";
            if (mode == L"clean") {
                int removed = 0;
                for (const wchar_t* f : dxvkDlls)  { if (DeleteFileW((dstDir + L"\\" + f).c_str())) ++removed; }
                for (const wchar_t* f : vkd3dDlls) { if (DeleteFileW((dstDir + L"\\" + f).c_str())) ++removed; }
                std::wcout << L"Removed " << removed << L" deployed GPU translation DLL(s) from " << dstDir << L".\n";
                return 0;
            }
            int copied = 0;
            if (mode == L"all" || mode == L"dxvk") {
                for (const wchar_t* f : dxvkDlls) {
                    std::wstring s = dxvkDir + L"\\" + f;
                    if (GetFileAttributesW(s.c_str()) != INVALID_FILE_ATTRIBUTES &&
                        CopyFileW(s.c_str(), (dstDir + L"\\" + f).c_str(), FALSE)) {
                        std::wcout << L"  [DXVK] Deployed " << f << L" -> " << dstDir << L"\n";
                        ++copied;
                    }
                }
            }
            if (mode == L"all" || mode == L"vkd3d") {
                for (const wchar_t* f : vkd3dDlls) {
                    std::wstring s = vkd3dDir + L"\\" + f;
                    if (GetFileAttributesW(s.c_str()) != INVALID_FILE_ATTRIBUTES &&
                        CopyFileW(s.c_str(), (dstDir + L"\\" + f).c_str(), FALSE)) {
                        std::wcout << L"  [vkd3d-proton] Deployed " << f << L" -> " << dstDir << L"\n";
                        ++copied;
                    }
                }
            }
            std::wcout << L"Deployed " << copied << L" GPU translation DLL(s) (System32 untouched).\n";
            return copied > 0 ? 0 : 1;
        }
    } else if (cmd == L"autobridge") {
        std::wstring sub = (argc >= 3) ? argv[2] : L"status";
        wchar_t selfPath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, selfPath, MAX_PATH);
        std::wstring ownDir(selfPath);
        size_t sl = ownDir.find_last_of(L"\\/");
        ownDir = (sl == std::wstring::npos) ? L"." : ownDir.substr(0, sl);

        if (sub == L"status") {
            auto st = winbridge::QueryAutoBridgeStatus();
            std::wcout << L"=== WinBridge Auto-Bridge Status (Zero-Config Interception) ===\n"
                       << L"Auto-Bridge Mode:     " << (st.enabled ? L"ENABLED" : L"DISABLED") << L"\n"
                       << L"Managed IFEO Hooks:   " << st.managed_ifeo_cnt << L" executable(s)\n"
                       << L"WinBridgeGuard.exe:   " << (st.guard_running ? L"RUNNING (live folder watcher active)" : L"STOPPED") << L"\n"
                       << L"Windowless Runner:    "
                       << (GetFileAttributesW((ownDir + L"\\winbridge-runw.exe").c_str()) != INVALID_FILE_ATTRIBUTES ? L"PRESENT (zero console flash)" : L"Missing") << L"\n";
            return 0;
        } else if (sub == L"enable") {
            uint32_t catCnt = winbridge::EnableBuiltInAutoBridgeCatalog(ownDir);
            std::vector<std::wstring> added;
            uint32_t scanCnt = winbridge::ScanStandardInstallDirsForAutoBridge(ownDir, &added);
            bool logonOk = winbridge::SetAutoBridgeLogonGuard(ownDir, true);
            bool guardOk = winbridge::LaunchGuardProcess(ownDir);
            std::wcout << L"[Auto-Bridge] Armed " << catCnt << L" built-in 2026 app catalog entries (Chrome, Edge, Brave, VS Code, Steam, etc.)\n"
                       << L"[Auto-Bridge] Auto-discovered " << scanCnt << L" installed Win10/11 executable(s) in Program Files & LocalAppData.\n"
                       << L"[Auto-Bridge] WinBridgeGuard.exe logon=" << (logonOk ? L"OK" : L"FAIL")
                       << L" | running=" << (guardOk ? L"OK" : L"already/skip") << L"\n";
            if (catCnt == 0) {
                std::wcout << L"[Auto-Bridge] Note: Writing HKLM IFEO requires Administrator privileges.\n";
                return 1;
            }
            return 0;
        } else if (sub == L"scan") {
            std::vector<std::wstring> added;
            uint32_t cnt = 0;
            if (argc >= 4) {
                cnt = winbridge::ScanDirectoryForAutoBridge(argv[3], ownDir, 5, &added);
            } else {
                cnt = winbridge::ScanStandardInstallDirsForAutoBridge(ownDir, &added);
            }
            std::wcout << L"[Auto-Bridge] Scanned & armed " << cnt << L" Win10/11 executable(s):\n";
            for (const auto& a : added) {
                std::wcout << L"  + " << a << L"\n";
            }
            return 0;
        } else if (sub == L"disable") {
            uint32_t rem = winbridge::DisableAllAutoBridge();
            std::wcout << L"[Auto-Bridge] Disabled. Cleanly removed " << rem
                       << L" WinBridgeManaged IFEO hook(s) and stopped WinBridgeGuard.exe.\n";
            return 0;
        }
    }

    PrintHelp();
    return 0;
}
