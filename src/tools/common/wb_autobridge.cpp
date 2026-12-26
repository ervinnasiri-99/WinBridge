/*
 * WinBridge v2.3 — Universal Auto-Bridge Engine Implementation
 * Author: Ervin (2026) | License: MIT
 */

#include "common/wb_autobridge.h"
#include "winbridge/wb_common.h"
#include "winbridge/wb_config.h"

#include <windows.h>
#include <tlhelp32.h>
#include <fstream>
#include <cstring>
#include <algorithm>

namespace winbridge {

static const wchar_t* const kAutoBridgeRegKey = L"SOFTWARE\\WinBridge\\AutoBridge";
static const wchar_t* const kRunRegKey        = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run";

static std::wstring ToLowerW(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

static std::wstring BaseNameOf(const std::wstring& p) {
    size_t pos = p.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? p : p.substr(pos + 1);
}

bool IsProtectedSystemExecutable(const std::wstring& exeName, const std::wstring& fullPath) {
    std::wstring lowName = ToLowerW(exeName);
    std::wstring lowPath = ToLowerW(fullPath);

    if (lowName.empty()) return true;
    if (lowName.rfind(L"wb_", 0) == 0 || lowName.rfind(L"_wb_tmp_", 0) == 0 ||
        lowName.rfind(L"winbridge", 0) == 0) {
        return true;
    }
    if (!lowPath.empty() &&
        (lowPath.find(L"\\windows\\") != std::wstring::npos ||
         lowPath.find(L"\\system32\\") != std::wstring::npos ||
         lowPath.find(L"\\syswow64\\") != std::wstring::npos ||
         lowPath.find(L"\\winsxs\\") != std::wstring::npos)) {
        return true;
    }

    static const wchar_t* const kDeny[] = {
        L"csrss.exe", L"smss.exe", L"wininit.exe", L"winlogon.exe", L"services.exe",
        L"lsass.exe", L"svchost.exe", L"dwm.exe", L"explorer.exe", L"conhost.exe",
        L"cmd.exe", L"powershell.exe", L"pwsh.exe", L"msiexec.exe", L"regedit.exe",
        L"taskmgr.exe", L"taskhost.exe", L"taskhostex.exe", L"taskhostw.exe",
        L"rundll32.exe", L"dllhost.exe", L"spoolsv.exe", L"searchindexer.exe",
        L"wmiprvse.exe", L"audiodg.exe", L"fontdrvhost.exe", L"sihost.exe",
        L"ctfmon.exe", L"schtasks.exe", L"sc.exe", L"net.exe", L"net1.exe",
        L"reg.exe", L"regsvr32.exe", L"werfault.exe", L"wermgr.exe",
        L"mmc.exe", L"mshta.exe", L"cscript.exe", L"wscript.exe", L"ssh.exe",
        L"sshd.exe", L"scp.exe", L"git.exe", L"tar.exe", L"7z.exe"
    };
    for (const wchar_t* d : kDeny) {
        if (lowName == d) return true;
    }
    return false;
}

static bool RvaToOffAB(size_t fsz, uint32_t rva, const IMAGE_SECTION_HEADER* secs, uint16_t n, size_t& out) {
    for (uint16_t i = 0; i < n; ++i) {
        uint32_t vsz = secs[i].Misc.VirtualSize ? secs[i].Misc.VirtualSize : secs[i].SizeOfRawData;
        if (rva >= secs[i].VirtualAddress && rva < secs[i].VirtualAddress + vsz) {
            size_t off = (size_t)secs[i].PointerToRawData + (rva - secs[i].VirtualAddress);
            if (off < fsz) { out = off; return true; }
        }
    }
    return false;
}

AutoBridgeCheckResult AnalyzeExeForAutoBridge(const std::wstring& exePath) {
    AutoBridgeCheckResult res;
    std::wstring name = BaseNameOf(exePath);
    if (IsProtectedSystemExecutable(name, exePath)) return res;

    std::ifstream ifs(exePath, std::ios::binary | std::ios::ate);
    if (!ifs) return res;
    auto sz = ifs.tellg();
    if (sz < 512 || sz > 256LL * 1024LL * 1024LL) return res;
    ifs.seekg(0);

    /* Read PE headers + up to 8 MB (or whole file if smaller) to inspect imports quickly */
    size_t readSz = (size_t)sz;
    if (readSz > 32 * 1024 * 1024) readSz = 32 * 1024 * 1024;
    std::vector<uint8_t> buf(readSz);
    if (!ifs.read(reinterpret_cast<char*>(buf.data()), (std::streamsize)readSz)) return res;

    auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(buf.data());
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return res;
    size_t ntOff = (size_t)dos->e_lfanew;
    if (ntOff + 4 + sizeof(IMAGE_FILE_HEADER) + 64 > buf.size()) return res;
    if (*reinterpret_cast<const uint32_t*>(buf.data() + ntOff) != IMAGE_NT_SIGNATURE) return res;

    auto* fh = reinterpret_cast<const IMAGE_FILE_HEADER*>(buf.data() + ntOff + 4);
    /* Skip ARM64 / non-x86-64 binaries */
    if (fh->Machine != IMAGE_FILE_MACHINE_AMD64 && fh->Machine != IMAGE_FILE_MACHINE_I386) return res;

    size_t optOff = ntOff + 4 + sizeof(IMAGE_FILE_HEADER);
    uint16_t magic = *reinterpret_cast<const uint16_t*>(buf.data() + optOff);
    bool is64 = (magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC);
    if (!is64 && magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC) return res;

    uint32_t impRva = 0;
    uint16_t subsys = 0;
    if (is64) {
        auto* opt = reinterpret_cast<const IMAGE_OPTIONAL_HEADER64*>(buf.data() + optOff);
        res.subsys_major = opt->MajorSubsystemVersion;
        res.subsys_minor = opt->MinorSubsystemVersion;
        subsys = opt->Subsystem;
        if (opt->NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_IMPORT)
            impRva = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    } else {
        auto* opt = reinterpret_cast<const IMAGE_OPTIONAL_HEADER32*>(buf.data() + optOff);
        res.subsys_major = opt->MajorSubsystemVersion;
        res.subsys_minor = opt->MinorSubsystemVersion;
        subsys = opt->Subsystem;
        if (opt->NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_IMPORT)
            impRva = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    }
    res.is_gui_app = (subsys == IMAGE_SUBSYSTEM_WINDOWS_GUI);

    /* Criterion 1: MajorSubsystemVersion >= 10 (Win10/11-only, triggers Error 193 on Win7/8.1!) */
    if (res.subsys_major >= 10) {
        res.needs_winbridge = true;
        res.reason = L"Subsystem " + std::to_wstring(res.subsys_major) + L"." + std::to_wstring(res.subsys_minor);
        return res;
    }

    /* Criterion 2: Imports any Win10-only DLL or Win10-only function */
    auto* secs = reinterpret_cast<const IMAGE_SECTION_HEADER*>(buf.data() + optOff + fh->SizeOfOptionalHeader);
    size_t impOff = 0;
    if (impRva && RvaToOffAB(buf.size(), impRva, secs, fh->NumberOfSections, impOff)) {
        static const char* const kWin10OnlyDlls[] = {
            "dxcore.dll", "d3d12.dll", "d3d12core.dll", "icu.dll", "icuuc.dll", "icuin.dll",
            "webauthn.dll", "coremessaging.dll", "coreuicomponents.dll", "wintypes.dll",
            "twinapi.appcore.dll", "kernel.appcore.dll", "win32u.dll", "xaudio2_9.dll",
            "xaudio2_9redist.dll", "gameinput.dll", "dstorage.dll", "conpty.dll",
            "api-ms-win-core-realtime-l1-1-1.dll", "api-ms-win-core-file-l1-2-2.dll",
            "api-ms-win-ntuser-sysparams-l1-1-0.dll"
        };
        static const char* const kWin10OnlyProcs[] = {
            "CompareObjectHandles", "SetThreadDescription", "GetThreadDescription",
            "VirtualAlloc2", "VirtualAlloc2FromApp", "MapViewOfFile3", "MapViewOfFileNuma2",
            "CreatePseudoConsole", "GetDpiForWindow", "GetDpiForSystem",
            "SetProcessDpiAwarenessContext", "GetSystemMetricsForDpi",
            "GetSystemCpuSetInformation", "GetTempPath2W", "DiscardVirtualMemory",
            "IsWow64Process2", "UiaRaiseNotificationEvent", "OpenThemeDataForDpi",
            "BCryptHash", "ProcessPrng"
        };
        for (size_t d = 0; impOff + (d + 1) * sizeof(IMAGE_IMPORT_DESCRIPTOR) <= buf.size(); ++d) {
            auto* desc = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(buf.data() + impOff + d * sizeof(IMAGE_IMPORT_DESCRIPTOR));
            if (desc->Name == 0 && desc->FirstThunk == 0) break;
            size_t nOff = 0;
            if (!RvaToOffAB(buf.size(), desc->Name, secs, fh->NumberOfSections, nOff)) continue;
            const char* dll = reinterpret_cast<const char*>(buf.data() + nOff);
            for (const char* w10d : kWin10OnlyDlls) {
                if (_stricmp(dll, w10d) == 0) {
                    res.needs_winbridge = true;
                    res.reason = L"Win10 DLL: " + std::wstring(dll, dll + std::strlen(dll));
                    return res;
                }
            }
            uint32_t oftRva = desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk;
            size_t oftOff = 0;
            if (!RvaToOffAB(buf.size(), oftRva, secs, fh->NumberOfSections, oftOff)) continue;
            size_t ptrSz = is64 ? 8 : 4;
            for (size_t t = 0; oftOff + (t + 1) * ptrSz <= buf.size(); ++t) {
                uint64_t tv = is64 ? *reinterpret_cast<const uint64_t*>(buf.data() + oftOff + t * 8)
                                   : *reinterpret_cast<const uint32_t*>(buf.data() + oftOff + t * 4);
                if (tv == 0) break;
                bool byOrd = is64 ? ((tv & 0x8000000000000000ULL) != 0) : ((tv & 0x80000000ULL) != 0);
                if (byOrd) continue;
                size_t ibnOff = 0;
                if (!RvaToOffAB(buf.size(), (uint32_t)tv, secs, fh->NumberOfSections, ibnOff) || ibnOff + 3 >= buf.size()) continue;
                const char* fn = reinterpret_cast<const char*>(buf.data() + ibnOff + 2);
                for (const char* w10f : kWin10OnlyProcs) {
                    if (_stricmp(fn, w10f) == 0) {
                        res.needs_winbridge = true;
                        res.reason = L"Win10 API: " + std::wstring(fn, fn + std::strlen(fn));
                        return res;
                    }
                }
            }
        }
    }
    return res;
}

bool RegisterAutoBridgeExe(const std::wstring& exeName, const std::wstring& winBridgeDir,
                           bool isGuiApp, const std::wstring& reason, std::wstring& outError,
                           const std::wstring& filterFullPath) {
    std::wstring base = BaseNameOf(exeName);
    if (IsProtectedSystemExecutable(base, L"")) {
        outError = L"Protected system executable";
        return false;
    }

    /* Prefer windowless winbridge-runw.exe for GUI apps (zero console flash!) if present */
    std::wstring runnerExe = winBridgeDir + L"\\winbridge-run.exe";
    if (isGuiApp) {
        std::wstring guiRunner = winBridgeDir + L"\\winbridge-runw.exe";
        if (GetFileAttributesW(guiRunner.c_str()) != INVALID_FILE_ATTRIBUTES) {
            runnerExe = guiRunner;
        }
    }
    std::wstring dbgCmd = L"\"" + runnerExe + L"\" --ifeo-child --os=win10";

    std::wstring ifeoPath = std::wstring(WB_REG_IFEO_KEY_W) + L"\\" + base;
    HKEY hIfeo = nullptr;
    LONG st = RegCreateKeyExW(HKEY_LOCAL_MACHINE, ifeoPath.c_str(), 0, nullptr, 0, KEY_READ | KEY_WRITE, nullptr, &hIfeo, nullptr);
    if (st != ERROR_SUCCESS) {
        outError = L"HKLM IFEO write requires Administrator privileges";
        return false;
    }
    RegDeleteValueW(hIfeo, L"VerifierDlls");
    RegDeleteValueW(hIfeo, L"VerifierFlags");
    RegDeleteValueW(hIfeo, L"GlobalFlag");
    DWORD managed = 1;

    if (!filterFullPath.empty()) {
        /* Per-path kernel IFEO filter (UseFilter=1 + numbered subkey with FilterFullPath):
         * Intercepts ONLY this exact Win10 executable path so any native Win7/8.1 copy
         * of the same filename (e.g. pre-installed Chrome 109) stays 100% untouched! */
        RegDeleteValueW(hIfeo, L"Debugger");
        RegDeleteValueW(hIfeo, L"FilterFullPath");
        DWORD useFlt = 1;
        RegSetValueExW(hIfeo, L"UseFilter", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&useFlt), sizeof(DWORD));
        RegSetValueExW(hIfeo, L"WinBridgeManaged", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&managed), sizeof(DWORD));

        /* Find existing slot matching filterFullPath, or first free slot 0..63 */
        std::wstring targetSlot;
        for (int idx = 0; idx < 64; ++idx) {
            std::wstring subName = std::to_wstring(idx);
            HKEY hSub = nullptr;
            if (RegOpenKeyExW(hIfeo, subName.c_str(), 0, KEY_READ, &hSub) == ERROR_SUCCESS) {
                wchar_t existing[MAX_PATH * 2] = {};
                DWORD cb = sizeof(existing);
                bool match = (RegQueryValueExW(hSub, L"FilterFullPath", nullptr, nullptr,
                                               reinterpret_cast<BYTE*>(existing), &cb) == ERROR_SUCCESS &&
                              _wcsicmp(existing, filterFullPath.c_str()) == 0);
                RegCloseKey(hSub);
                if (match) { targetSlot = subName; break; }
            } else if (targetSlot.empty()) {
                targetSlot = subName;
                break;
            }
        }
        if (targetSlot.empty()) targetSlot = L"0";

        HKEY hSlot = nullptr;
        if (RegCreateKeyExW(hIfeo, targetSlot.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &hSlot, nullptr) == ERROR_SUCCESS) {
            RegSetValueExW(hSlot, L"FilterFullPath", 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(filterFullPath.c_str()),
                           (DWORD)((filterFullPath.size() + 1) * sizeof(wchar_t)));
            RegSetValueExW(hSlot, L"Debugger", 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(dbgCmd.c_str()),
                           (DWORD)((dbgCmd.size() + 1) * sizeof(wchar_t)));
            RegSetValueExW(hSlot, L"WinBridgeManaged", 0, REG_DWORD,
                           reinterpret_cast<const BYTE*>(&managed), sizeof(DWORD));
            RegCloseKey(hSlot);
        }
    } else {
        /* Global pre-arming for catalog apps not yet installed.
         * Never overwrite an existing UseFilter=1 key (preserves native copies!). */
        DWORD existingFilter = 0, cb = sizeof(DWORD);
        if (RegQueryValueExW(hIfeo, L"UseFilter", nullptr, nullptr,
                             reinterpret_cast<BYTE*>(&existingFilter), &cb) == ERROR_SUCCESS && existingFilter == 1) {
            RegCloseKey(hIfeo);
            return true;
        }
        RegDeleteValueW(hIfeo, L"UseFilter");
        RegDeleteValueW(hIfeo, L"FilterFullPath");
        RegSetValueExW(hIfeo, L"Debugger", 0, REG_SZ,
                       reinterpret_cast<const BYTE*>(dbgCmd.c_str()),
                       (DWORD)((dbgCmd.size() + 1) * sizeof(wchar_t)));
        RegSetValueExW(hIfeo, L"WinBridgeManaged", 0, REG_DWORD,
                       reinterpret_cast<const BYTE*>(&managed), sizeof(DWORD));
    }
    RegCloseKey(hIfeo);

    /* Track in HKCU\SOFTWARE\WinBridge\AutoBridge for fast UI & clean uninstall */
    HKEY hTrack = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kAutoBridgeRegKey, 0, nullptr, 0, KEY_WRITE, nullptr, &hTrack, nullptr) == ERROR_SUCCESS) {
        DWORD en = 1;
        RegSetValueExW(hTrack, L"Enabled", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&en), sizeof(DWORD));
        RegSetValueExW(hTrack, base.c_str(), 0, REG_SZ,
                       reinterpret_cast<const BYTE*>(reason.c_str()),
                       (DWORD)((reason.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(hTrack);
    }
    return true;
}

bool UnregisterAutoBridgeExe(const std::wstring& exeName) {
    std::wstring base = BaseNameOf(exeName);
    std::wstring ifeoPath = std::wstring(WB_REG_IFEO_KEY_W) + L"\\" + base;
    HKEY hIfeo = nullptr;
    bool deleteWholeKey = false;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, ifeoPath.c_str(), 0, KEY_READ | KEY_WRITE, &hIfeo) == ERROR_SUCCESS) {
        DWORD managed = 0, cb = sizeof(DWORD);
        if (RegQueryValueExW(hIfeo, L"WinBridgeManaged", nullptr, nullptr, reinterpret_cast<BYTE*>(&managed), &cb) == ERROR_SUCCESS && managed == 1) {
            RegDeleteValueW(hIfeo, L"Debugger");
            RegDeleteValueW(hIfeo, L"UseFilter");
            RegDeleteValueW(hIfeo, L"FilterFullPath");
            RegDeleteValueW(hIfeo, L"WinBridgeManaged");
            deleteWholeKey = true;
        }
        RegCloseKey(hIfeo);
    }
    if (deleteWholeKey) {
        RegDeleteTreeW(HKEY_LOCAL_MACHINE, ifeoPath.c_str());
    }
    HKEY hTrack = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kAutoBridgeRegKey, 0, KEY_WRITE, &hTrack) == ERROR_SUCCESS) {
        RegDeleteValueW(hTrack, base.c_str());
        RegCloseKey(hTrack);
    }
    return true;
}

uint32_t EnableBuiltInAutoBridgeCatalog(const std::wstring& winBridgeDir) {
    struct BuiltInTarget { const wchar_t* exe; bool isGui; const wchar_t* tag; };
    /* Top 42 Win10/11-only 2026 apps & installers — pre-armed even BEFORE user installs them! */
    static const BuiltInTarget kCatalog[] = {
        /* Browsers & Electron */
        { L"chrome.exe", true, L"Catalog: Chromium 2026" },
        { L"chrome_installer.exe", true, L"Catalog: Chrome Installer" },
        { L"msedge.exe", true, L"Catalog: Edge 2026" },
        { L"brave.exe", true, L"Catalog: Brave 2026" },
        { L"vivaldi.exe", true, L"Catalog: Vivaldi" },
        { L"opera.exe", true, L"Catalog: Opera" },
        { L"Code.exe", true, L"Catalog: VS Code 2026" },
        { L"Discord.exe", true, L"Catalog: Discord" },
        { L"Spotify.exe", true, L"Catalog: Spotify" },
        { L"Obsidian.exe", true, L"Catalog: Obsidian" },
        { L"Slack.exe", true, L"Catalog: Slack" },
        /* Creative, Media & Desktop */
        { L"obs64.exe", true, L"Catalog: OBS Studio" },
        { L"blender.exe", true, L"Catalog: Blender 5" },
        { L"paintdotnet.exe", true, L"Catalog: Paint.NET 5" },
        { L"Photoshop.exe", true, L"Catalog: Adobe Photoshop" },
        { L"alacritty.exe", true, L"Catalog: Alacritty" },
        { L"localsend_app.exe", true, L"Catalog: LocalSend" },
        { L"cpeditor.exe", true, L"Catalog: CP Editor" },
        { L"rustdesk.exe", true, L"Catalog: RustDesk" },
        { L"Telegram.exe", true, L"Catalog: Telegram" },
        { L"qbittorrent.exe", true, L"Catalog: qBittorrent" },
        { L"KeePassXC.exe", true, L"Catalog: KeePassXC" },
        { L"HandBrake.exe", true, L"Catalog: HandBrake" },
        { L"DB Browser for SQLite.exe", true, L"Catalog: DB Browser Qt6" },
        { L"imhex-gui.exe", true, L"Catalog: ImHex" },
        { L"WinDirStat.exe", true, L"Catalog: WinDirStat" },
        { L"flameshot.exe", true, L"Catalog: Flameshot" },
        /* Gaming & 3D */
        { L"steam.exe", true, L"Catalog: Steam" },
        { L"EpicGamesLauncher.exe", true, L"Catalog: Epic Games" },
        { L"Dolphin.exe", true, L"Catalog: Dolphin" },
        { L"pcsx2-qt.exe", true, L"Catalog: PCSX2" },
        { L"PPSSPPWindows64.exe", true, L"Catalog: PPSSPP" },
        /* Modern 2026 Dev Runtimes & CLI (keep console stdout via winbridge-run.exe!) */
        { L"node.exe", false, L"Catalog: Node.js 26" },
        { L"deno.exe", false, L"Catalog: Deno 2" },
        { L"bun.exe", false, L"Catalog: Bun 1.5" },
        { L"python.exe", false, L"Catalog: Python 3.15" },
        { L"gh.exe", false, L"Catalog: GitHub CLI" },
        { L"ffmpeg.exe", false, L"Catalog: FFmpeg 9" },
        { L"fzf.exe", false, L"Catalog: fzf" },
        { L"bat.exe", false, L"Catalog: bat" },
        { L"lazygit.exe", false, L"Catalog: lazygit" },
        { L"hx.exe", false, L"Catalog: Helix" }
    };

    /* Never blindly set global IFEO over an already-installed native Win7/8.1 browser
     * (e.g. Chrome 109 in Program Files). WinBridgeGuard & ScanDirectory use per-path
     * UseFilter=1 for any Win10 chrome.exe/msedge.exe/brave.exe! */
    auto HasNativeCopyInstalled = [](const wchar_t* exeName) -> bool {
        if (_wcsicmp(exeName, L"chrome.exe") == 0) {
            const wchar_t* probes[] = {
                L"C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe",
                L"C:\\Program Files (x86)\\Google\\Chrome\\Application\\chrome.exe"
            };
            for (const wchar_t* p : probes) {
                if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) {
                    auto chk = AnalyzeExeForAutoBridge(p);
                    if (!chk.needs_winbridge) return true;
                }
            }
        }
        return false;
    };

    uint32_t ok = 0;
    for (const auto& t : kCatalog) {
        if (HasNativeCopyInstalled(t.exe)) continue;
        std::wstring err;
        if (RegisterAutoBridgeExe(t.exe, winBridgeDir, t.isGui, t.tag, err)) {
            ++ok;
        }
    }
    return ok;
}

uint32_t ScanDirectoryForAutoBridge(const std::wstring& rootDir, const std::wstring& winBridgeDir,
                                    int maxDepth, std::vector<std::wstring>* outAdded) {
    if (rootDir.empty() || maxDepth < 0) return 0;
    uint32_t added = 0;

    struct DirNode { std::wstring path; int depth; };
    std::vector<DirNode> stack;
    stack.push_back({ rootDir, 0 });

    while (!stack.empty()) {
        DirNode cur = std::move(stack.back());
        stack.pop_back();

        WIN32_FIND_DATAW fd = {};
        HANDLE hFind = FindFirstFileW((cur.path + L"\\*").c_str(), &fd);
        if (hFind == INVALID_HANDLE_VALUE) continue;
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            std::wstring full = cur.path + L"\\" + fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (cur.depth < maxDepth &&
                    _wcsicmp(fd.cFileName, L"Windows") != 0 &&
                    _wcsicmp(fd.cFileName, L"WinSxS") != 0 &&
                    _wcsicmp(fd.cFileName, L"node_modules") != 0 &&
                    _wcsicmp(fd.cFileName, L".git") != 0 &&
                    _wcsicmp(fd.cFileName, L"win10_shims") != 0) {
                    stack.push_back({ full, cur.depth + 1 });
                }
            } else {
                std::wstring fn(fd.cFileName);
                size_t dot = fn.find_last_of(L'.');
                if (dot != std::wstring::npos && _wcsicmp(fn.substr(dot).c_str(), L".exe") == 0) {
                    auto chk = AnalyzeExeForAutoBridge(full);
                    if (chk.needs_winbridge) {
                        std::wstring err;
                        if (RegisterAutoBridgeExe(fn, winBridgeDir, chk.is_gui_app, chk.reason, err, full)) {
                            ++added;
                            if (outAdded) outAdded->push_back(fn + L" (" + chk.reason + L")");
                        }
                    }
                }
            }
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
    }
    return added;
}

uint32_t ScanStandardInstallDirsForAutoBridge(const std::wstring& winBridgeDir,
                                              std::vector<std::wstring>* outAdded) {
    uint32_t total = 0;
    const wchar_t* envDirs[] = { L"ProgramFiles", L"ProgramFiles(x86)", L"LOCALAPPDATA" };
    for (const wchar_t* ev : envDirs) {
        wchar_t buf[MAX_PATH] = {};
        if (GetEnvironmentVariableW(ev, buf, MAX_PATH) > 0) {
            total += ScanDirectoryForAutoBridge(buf, winBridgeDir, 3, outAdded);
        }
    }
    wchar_t prof[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"USERPROFILE", prof, MAX_PATH) > 0) {
        total += ScanDirectoryForAutoBridge(std::wstring(prof) + L"\\Desktop", winBridgeDir, 2, outAdded);
        total += ScanDirectoryForAutoBridge(std::wstring(prof) + L"\\Downloads", winBridgeDir, 2, outAdded);
    }
    return total;
}

uint32_t DisableAllAutoBridge() {
    StopGuardProcess();
    SetAutoBridgeLogonGuard(L"", false);

    uint32_t removed = 0;
    HKEY hIfeoRoot = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, WB_REG_IFEO_KEY_W, 0, KEY_READ, &hIfeoRoot) == ERROR_SUCCESS) {
        std::vector<std::wstring> toClean;
        wchar_t sub[256];
        for (DWORD i = 0; ; ++i) {
            DWORD len = 256;
            if (RegEnumKeyExW(hIfeoRoot, i, sub, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
            HKEY hSub = nullptr;
            if (RegOpenKeyExW(hIfeoRoot, sub, 0, KEY_READ, &hSub) == ERROR_SUCCESS) {
                DWORD managed = 0, cb = sizeof(DWORD);
                if (RegQueryValueExW(hSub, L"WinBridgeManaged", nullptr, nullptr, reinterpret_cast<BYTE*>(&managed), &cb) == ERROR_SUCCESS && managed == 1) {
                    toClean.push_back(sub);
                }
                RegCloseKey(hSub);
            }
        }
        RegCloseKey(hIfeoRoot);
        for (const auto& name : toClean) {
            if (UnregisterAutoBridgeExe(name)) ++removed;
        }
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, kAutoBridgeRegKey);
    return removed;
}

bool SetAutoBridgeLogonGuard(const std::wstring& winBridgeDir, bool enable) {
    HKEY hRun = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunRegKey, 0, nullptr, 0, KEY_WRITE, nullptr, &hRun, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    if (enable) {
        std::wstring cmd = L"\"" + winBridgeDir + L"\\WinBridgeGuard.exe\"";
        RegSetValueExW(hRun, L"WinBridgeGuard", 0, REG_SZ,
                       reinterpret_cast<const BYTE*>(cmd.c_str()),
                       (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(hRun, L"WinBridgeGuard");
    }
    RegCloseKey(hRun);
    return true;
}

bool LaunchGuardProcess(const std::wstring& winBridgeDir) {
    std::wstring guardExe = winBridgeDir + L"\\WinBridgeGuard.exe";
    if (GetFileAttributesW(guardExe.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    STARTUPINFOW si = {}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    std::wstring cmd = L"\"" + guardExe + L"\"";
    std::vector<wchar_t> mut(cmd.begin(), cmd.end()); mut.push_back(L'\0');
    if (CreateProcessW(guardExe.c_str(), mut.data(), nullptr, nullptr, FALSE,
                       DETACHED_PROCESS | CREATE_NO_WINDOW, nullptr, winBridgeDir.c_str(), &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return true;
    }
    return false;
}

void StopGuardProcess() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe = {}; pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"WinBridgeGuard.exe") == 0) {
                HANDLE hp = OpenProcess(PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
                if (hp) { TerminateProcess(hp, 0); CloseHandle(hp); }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
}

AutoBridgeStats QueryAutoBridgeStatus() {
    AutoBridgeStats st;
    HKEY hTrack = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kAutoBridgeRegKey, 0, KEY_READ, &hTrack) == ERROR_SUCCESS) {
        DWORD en = 0, cb = sizeof(DWORD);
        if (RegQueryValueExW(hTrack, L"Enabled", nullptr, nullptr, reinterpret_cast<BYTE*>(&en), &cb) == ERROR_SUCCESS) {
            st.enabled = (en != 0);
        }
        RegCloseKey(hTrack);
    }
    HKEY hIfeoRoot = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, WB_REG_IFEO_KEY_W, 0, KEY_READ, &hIfeoRoot) == ERROR_SUCCESS) {
        wchar_t sub[256];
        for (DWORD i = 0; ; ++i) {
            DWORD len = 256;
            if (RegEnumKeyExW(hIfeoRoot, i, sub, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
            HKEY hSub = nullptr;
            if (RegOpenKeyExW(hIfeoRoot, sub, 0, KEY_READ, &hSub) == ERROR_SUCCESS) {
                DWORD managed = 0, cb = sizeof(DWORD);
                if (RegQueryValueExW(hSub, L"WinBridgeManaged", nullptr, nullptr, reinterpret_cast<BYTE*>(&managed), &cb) == ERROR_SUCCESS && managed == 1) {
                    st.managed_ifeo_cnt++;
                }
                RegCloseKey(hSub);
            }
        }
        RegCloseKey(hIfeoRoot);
    }
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe = {}; pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe)) {
            do {
                if (_wcsicmp(pe.szExeFile, L"WinBridgeGuard.exe") == 0) {
                    st.guard_running = true;
                    break;
                }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }
    return st;
}

} // namespace winbridge
