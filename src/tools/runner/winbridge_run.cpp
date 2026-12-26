/*
 * WinBridge v0.3 — Zero-Install Portable Launcher, Static-Import Fixup Engine & Strict Runner
 * Author: Ervin (2026) | License: MIT
 *
 * Usage:
 *   winbridge-run.exe [--os=win10|win11|native] [--simulate=6.1|6.3]
 *                     [--strict-os=win7|win81] [--patch-subsystem]
 *                     [--trace] <target.exe> [args...]
 */

#include <windows.h>
#include <shellapi.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <string>
#include <vector>
#include <cstring>
#include "winbridge/wb_common.h"
#include "winbridge/wb_config.h"
#include "winbridge/wb_apiset_peb.h"
#include "common/wb_autobridge.h"

static std::wstring GetOwnDirectory() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring path(buf);
    size_t slash = path.find_last_of(L"\\/");
    return (slash == std::wstring::npos) ? L"." : path.substr(0, slash);
}

static void PrintUsage() {
    std::wcout
        << L"WinBridge Portable Runner v" << WINBRIDGE_VERSION_STR_W << L" (by Ervin)\n"
        << L"Usage:\n"
        << L"  winbridge-run.exe [--os=win10|win11|native] [--simulate=6.1|6.3]\n"
        << L"                    [--strict-os=win7|win81] [--gpu=native|dxvk|vkd3d|lavapipe]\n"
        << L"                    [--patch-subsystem] [--trace] <target.exe> [args...]\n";
}

/* Helper: Convert PE RVA to file offset */
static bool RvaToFileOffset(size_t fileSize, uint32_t rva,
                            const IMAGE_SECTION_HEADER* secs, uint16_t numSecs, size_t& outOff) {
    for (uint16_t i = 0; i < numSecs; ++i) {
        uint32_t vSize = secs[i].Misc.VirtualSize ? secs[i].Misc.VirtualSize : secs[i].SizeOfRawData;
        if (rva >= secs[i].VirtualAddress && rva < secs[i].VirtualAddress + vSize) {
            size_t off = (size_t)secs[i].PointerToRawData + (rva - secs[i].VirtualAddress);
            if (off < fileSize) {
                outOff = off;
                return true;
            }
        }
    }
    return false;
}

/* Helper: Find any existing exported function name in a host DLL whose length <= maxLen */
static std::string FindShortExistingExport(HMODULE hMod, size_t maxLen) {
    if (!hMod || maxLen == 0) return "";
    const auto* base = reinterpret_cast<const uint8_t*>(hMod);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return "";
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return "";
    DWORD expRva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
    if (!expRva) return "";
    const auto* exp = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(base + expRva);
    const auto* names = reinterpret_cast<const DWORD*>(base + exp->AddressOfNames);
    for (DWORD i = 0; i < exp->NumberOfNames; ++i) {
        const char* name = reinterpret_cast<const char*>(base + names[i]);
        size_t len = std::strlen(name);
        if (len > 0 && len <= maxLen) {
            return std::string(name);
        }
    }
    return "";
}

/* Check if any of the 7 WinBridge shims actually exports funcName (via DONT_RESOLVE_DLL_REFERENCES
 * so we NEVER rewrite a WinSxS/ComCtl32 v6 export that WinBridge does not shim!) */
static bool WinBridgeShimsExportProc(const std::wstring& ownDir, const char* funcName) {
    static const wchar_t* const kShims[] = {
        L"wb_ntdll.dll", L"wb_kernel.dll", L"wb_user.dll",
        L"wb_com_winrt.dll", L"wb_crypto_net.dll", L"wb_dx.dll", L"wb_d2d_dwrite.dll"
    };
    static HMODULE s_ShimMods[7] = {};
    static bool s_Loaded = false;
    if (!s_Loaded) {
        for (int i = 0; i < 7; ++i) {
            std::wstring p = ownDir + L"\\" + kShims[i];
            s_ShimMods[i] = LoadLibraryExW(p.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
        }
        s_Loaded = true;
    }
    for (int i = 0; i < 7; ++i) {
        if (s_ShimMods[i] && GetProcAddress(s_ShimMods[i], funcName) != nullptr) {
            return true;
        }
    }
    return false;
}

/*
 * Non-destructive PE preparation for Win7/8.1:
 *  1) Automatically detects static imports missing on the real host OS (e.g. KERNEL32!SetThreadDescription
 *     in FFmpeg 9.1 on Windows 8.1) AND exported by WinBridge shims, then rewrites ONLY those entries
 *     in a temporary shadow copy to a safe short export in the same DLL, recording the exact IAT RVA ->
 *     original function name in outFixups so wb_loader.dll patches the live IAT slot BEFORE main() runs!
 *  2) Optionally patches MajorSubsystemVersion -> 6.1 if --patch-subsystem is requested.
 */
static std::wstring PrepareExecutableForHost(const std::wstring& srcPath, const std::wstring& ownDir,
                                             bool patchSubsys, bool trace,
                                             std::wstring& outFixups, bool& outIsTemp) {
    outFixups.clear();
    outIsTemp = false;

    std::ifstream ifs(srcPath, std::ios::binary | std::ios::ate);
    if (!ifs) return srcPath;
    auto sz = ifs.tellg();
    if (sz < 256) return srcPath;
    ifs.seekg(0);
    std::vector<uint8_t> buf((size_t)sz);
    if (!ifs.read(reinterpret_cast<char*>(buf.data()), sz)) return srcPath;

    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(buf.data());
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return srcPath;
    size_t ntOff = (size_t)dos->e_lfanew;
    if (ntOff + 4 + sizeof(IMAGE_FILE_HEADER) + 64 > buf.size()) return srcPath;
    if (*reinterpret_cast<uint32_t*>(buf.data() + ntOff) != IMAGE_NT_SIGNATURE) return srcPath;

    auto* fh = reinterpret_cast<IMAGE_FILE_HEADER*>(buf.data() + ntOff + 4);
    size_t optOff = ntOff + 4 + sizeof(IMAGE_FILE_HEADER);
    uint16_t magic = *reinterpret_cast<uint16_t*>(buf.data() + optOff);

    bool is64 = (magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC);
    bool is32 = (magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC);
    if (!is64 && !is32) return srcPath;

    /* Match architecture of current winbridge-run.exe before probing GetProcAddress */
#if defined(_WIN64)
    bool canProbeHost = is64;
#else
    bool canProbeHost = is32;
#endif

    bool modified = false;
    uint32_t impRva = 0;
    if (is64) {
        auto* opt = reinterpret_cast<IMAGE_OPTIONAL_HEADER64*>(buf.data() + optOff);
        if (patchSubsys && (opt->MajorSubsystemVersion > 6 || (opt->MajorSubsystemVersion == 6 && opt->MinorSubsystemVersion > 1))) {
            opt->MajorOperatingSystemVersion = 6; opt->MinorOperatingSystemVersion = 1;
            opt->MajorSubsystemVersion = 6;       opt->MinorSubsystemVersion = 1;
            modified = true;
        }
        if (opt->NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_IMPORT) {
            impRva = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
        }
    } else {
        auto* opt = reinterpret_cast<IMAGE_OPTIONAL_HEADER32*>(buf.data() + optOff);
        if (patchSubsys && (opt->MajorSubsystemVersion > 6 || (opt->MajorSubsystemVersion == 6 && opt->MinorSubsystemVersion > 1))) {
            opt->MajorOperatingSystemVersion = 6; opt->MinorOperatingSystemVersion = 1;
            opt->MajorSubsystemVersion = 6;       opt->MinorSubsystemVersion = 1;
            modified = true;
        }
        if (opt->NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_IMPORT) {
            impRva = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
        }
    }

    auto* secs = reinterpret_cast<IMAGE_SECTION_HEADER*>(buf.data() + optOff + fh->SizeOfOptionalHeader);
    std::wostringstream fixupStream;

    if (canProbeHost && impRva != 0) {
        size_t impOff = 0;
        if (RvaToFileOffset(buf.size(), impRva, secs, fh->NumberOfSections, impOff)) {
            for (size_t dIdx = 0; impOff + (dIdx + 1) * sizeof(IMAGE_IMPORT_DESCRIPTOR) <= buf.size(); ++dIdx) {
                auto* desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(buf.data() + impOff + dIdx * sizeof(IMAGE_IMPORT_DESCRIPTOR));
                if (desc->Name == 0 && desc->FirstThunk == 0) break;

                size_t dllNameOff = 0;
                if (!RvaToFileOffset(buf.size(), desc->Name, secs, fh->NumberOfSections, dllNameOff)) continue;
                const char* dllNameA = reinterpret_cast<const char*>(buf.data() + dllNameOff);

                /* Skip UCRT (api-ms-win-crt-*) and WinSxS comctl32 (manifested v6 exports differ from v5.82).
                 * DO probe api-ms-win-core-* / ext-ms-* because Win7/8.1 map them to kernelbase.dll/user32.dll
                 * which may lack Win10 exports like CompareObjectHandles (e.g. bat.exe, modern Rust/C++20)! */
                if (_strnicmp(dllNameA, "api-ms-win-crt-", 15) == 0 ||
                    _stricmp(dllNameA, "comctl32.dll") == 0) continue;

                HMODULE hHostDll = LoadLibraryExA(dllNameA, nullptr, DONT_RESOLVE_DLL_REFERENCES);
                if (!hHostDll) continue;

                uint32_t oftRva = desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk;
                size_t oftOff = 0;
                if (!RvaToFileOffset(buf.size(), oftRva, secs, fh->NumberOfSections, oftOff)) {
                    FreeLibrary(hHostDll);
                    continue;
                }

                size_t ptrSize = is64 ? 8 : 4;
                for (size_t tIdx = 0; oftOff + (tIdx + 1) * ptrSize <= buf.size(); ++tIdx) {
                    uint64_t thunkVal = is64
                        ? *reinterpret_cast<uint64_t*>(buf.data() + oftOff + tIdx * 8)
                        : *reinterpret_cast<uint32_t*>(buf.data() + oftOff + tIdx * 4);
                    if (thunkVal == 0) break;
                    bool byOrd = is64 ? ((thunkVal & 0x8000000000000000ULL) != 0) : ((thunkVal & 0x80000000ULL) != 0);
                    if (byOrd) continue;

                    size_t ibnOff = 0;
                    if (!RvaToFileOffset(buf.size(), (uint32_t)thunkVal, secs, fh->NumberOfSections, ibnOff)) continue;
                    if (ibnOff + 3 >= buf.size()) continue;

                    char* funcName = reinterpret_cast<char*>(buf.data() + ibnOff + 2);
                    size_t funcLen = std::strlen(funcName);
                    if (funcLen == 0) continue;

                    /* Check if host OS natively exports this function AND WinBridge has a shim for it */
                    if (GetProcAddress(hHostDll, funcName) == nullptr &&
                        WinBridgeShimsExportProc(ownDir, funcName)) {
                        std::string savedName(funcName);
                        std::string dummy = FindShortExistingExport(hHostDll, funcLen);
                        if (!dummy.empty()) {
                            /* Overwrite name in shadow copy with short existing export (zero RVA shift!) */
                            std::memset(funcName, 0, funcLen);
                            std::memcpy(funcName, dummy.c_str(), dummy.size());
                            uint32_t iatSlotRva = desc->FirstThunk + (uint32_t)(tIdx * ptrSize);
                            fixupStream << std::hex << iatSlotRva << L"=";
                            for (char c : savedName) fixupStream << (wchar_t)(unsigned char)c;
                            fixupStream << L";";
                            modified = true;
                            if (trace) {
                                std::wcout << L"[WinBridge] Static import fixup: "
                                           << std::wstring(dllNameA, dllNameA + std::strlen(dllNameA))
                                           << L"!" << std::wstring(savedName.begin(), savedName.end())
                                           << L" (IAT RVA 0x" << std::hex << iatSlotRva << std::dec << L")\n";
                            }
                        }
                    }
                }
                FreeLibrary(hHostDll);
            }
        }
    }

    if (!modified) return srcPath;

    outFixups = fixupStream.str();

    /* Prefer same directory as target EXE so sibling DLLs (e.g. ucrtbase.dll) resolve naturally */
    std::wstring dst;
    size_t slash = srcPath.find_last_of(L"\\/");
    std::wstring baseDir  = (slash == std::wstring::npos) ? L"." : srcPath.substr(0, slash);
    std::wstring fileName = (slash == std::wstring::npos) ? srcPath : srcPath.substr(slash + 1);
    dst = baseDir + L"\\_wb_tmp_" + std::to_wstring(GetCurrentProcessId()) + L"_" + fileName;

    std::ofstream ofs(dst, std::ios::binary);
    if (!ofs) {
        wchar_t tmpDir[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, tmpDir);
        dst = std::wstring(tmpDir) + L"_wb_tmp_" + std::to_wstring(GetCurrentProcessId()) + L"_" + fileName;
        ofs.open(dst, std::ios::binary);
        if (!ofs) return srcPath;
    }
    ofs.write(reinterpret_cast<const char*>(buf.data()), (std::streamsize)buf.size());
    ofs.close();
    outIsTemp = true;
    return dst;
}

static int WbRunnerMain(int argc, wchar_t** argv) {
    if (argc < 2) { PrintUsage(); return 1; }

    std::wstring targetOs = L"win10";
    std::wstring simulateOs;
    std::wstring strictOs;
    std::wstring gpuBackend; /* native | dxvk | vkd3d | lavapipe */
    bool patchSubsys = false;
    bool trace = false;
    bool ifeoChild = false;
    int targetIdx = -1;

    for (int i = 1; i < argc; ++i) {
        std::wstring arg = argv[i];
        if (arg == L"--help" || arg == L"-h") { PrintUsage(); return 0; }
        else if (arg.rfind(L"--os=", 0) == 0)        targetOs = arg.substr(5);
        else if (arg.rfind(L"--target-os=", 0) == 0) targetOs = arg.substr(12);
        else if (arg.rfind(L"--simulate=", 0) == 0)  simulateOs = arg.substr(11);
        else if (arg.rfind(L"--strict-os=", 0) == 0) strictOs = arg.substr(12);
        else if (arg.rfind(L"--gpu=", 0) == 0)       gpuBackend = arg.substr(6);
        else if (arg == L"--patch-subsystem")        patchSubsys = true;
        else if (arg == L"--ifeo-child")             ifeoChild = true;
        else if (arg == L"--trace")                  trace = true;
        else { targetIdx = i; break; }
    }

    if (targetIdx < 0) { PrintUsage(); return 1; }

    /* Auto-enable non-destructive Subsystem 10.0 -> 6.1 bypass on real Win7 & Win8.1.
     * Probe the host with RtlGetVersion directly: calling WbGetHostOs() would initialize
     * wb_loader inside this runner process and hook its own GetProcAddress, which would make
     * the static-import probe below think missing exports exist. */
    {
        typedef LONG (WINAPI *PFN_RtlGetVersion)(PRTL_OSVERSIONINFOW);
        auto pRtl = reinterpret_cast<PFN_RtlGetVersion>(
            GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
        RTL_OSVERSIONINFOW vi = {};
        vi.dwOSVersionInfoSize = sizeof(vi);
        if (pRtl && pRtl(&vi) == 0 && vi.dwMajorVersion == 6 && vi.dwMinorVersion <= 3) {
            patchSubsys = true;
        }
    }

    std::wstring ownDir = GetOwnDirectory();
    std::wstring targetExe = argv[targetIdx];
    /* Windows IFEO Debugger may pass an unquoted target path containing spaces
     * (e.g. C:\Program Files\...\app.exe or DB Browser for SQLite.exe). Rejoin tokens
     * until we match an existing file on disk, mirroring CreateProcessW behavior. */
    if (GetFileAttributesW(targetExe.c_str()) == INVALID_FILE_ATTRIBUTES && targetIdx + 1 < argc) {
        std::wstring joined = targetExe;
        for (int j = targetIdx + 1; j < argc; ++j) {
            joined += L" ";
            joined += argv[j];
            if (GetFileAttributesW(joined.c_str()) != INVALID_FILE_ATTRIBUTES) {
                targetExe = joined;
                targetIdx = j;
                break;
            }
        }
    }

    /* WinBridge v2.3.1 Smart Native Passthrough for Auto-Bridge (--ifeo-child):
     * If an IFEO-intercepted EXE is ALREADY native to the host OS (e.g. pre-installed
     * Chrome 109 Subsystem 5.2 on Win8.1 with zero Win10-only imports), launch it
     * directly with zero injection and zero OS version spoofing! */
    if (ifeoChild && patchSubsys) {
        auto abChk = winbridge::AnalyzeExeForAutoBridge(targetExe);
        if (!abChk.needs_winbridge) {
            std::wstring passCmd = L"\"" + targetExe + L"\"";
            for (int i = targetIdx + 1; i < argc; ++i) {
                passCmd += L" ";
                std::wstring a = argv[i];
                passCmd += (a.find(L' ') != std::wstring::npos) ? (L"\"" + a + L"\"") : a;
            }
            STARTUPINFOW psi = {}; psi.cb = sizeof(psi);
            PROCESS_INFORMATION ppi = {};
            std::vector<wchar_t> pmut(passCmd.begin(), passCmd.end());
            pmut.push_back(L'\0');
            if (CreateProcessW(targetExe.c_str(), pmut.data(), nullptr, nullptr, TRUE,
                               CREATE_SUSPENDED | DEBUG_ONLY_THIS_PROCESS, nullptr, nullptr, &psi, &ppi)) {
                DebugSetProcessKillOnExit(FALSE);
                DebugActiveProcessStop(ppi.dwProcessId);
                ResumeThread(ppi.hThread);
                CloseHandle(ppi.hThread);
                CloseHandle(ppi.hProcess);
                return 0;
            }
        }
    }

    /* WinBridge v2.3.1 Auto Sibling-DLL Fixup for newly installed Chromium/Qt6/OBS apps:
     * If a Win10 app dir contains an unpatched chrome.dll / msedge.dll / libobs-winrt.dll
     * (no .wb_bak yet), automatically run winbridge-cli patch-dlls once before launch! */
    std::wstring targetDir;
    std::wstring targetBase = targetExe;
    {
        size_t sl = targetExe.find_last_of(L"\\/");
        if (sl != std::wstring::npos) {
            targetDir  = targetExe.substr(0, sl);
            targetBase = targetExe.substr(sl + 1);
        }
    }
    if (patchSubsys && !targetDir.empty()) {
        auto NeedsSiblingPatch = [&](const std::wstring& dir) -> bool {
            const wchar_t* watchDlls[] = { L"chrome.dll", L"msedge.dll", L"libobs-winrt.dll" };
            for (const wchar_t* d : watchDlls) {
                std::wstring p = dir + L"\\" + d;
                if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES &&
                    GetFileAttributesW((p + L".wb_bak").c_str()) == INVALID_FILE_ATTRIBUTES) {
                    return true;
                }
            }
            /* Also check 1-level version subdirs (e.g. 159.0.8154.113\chrome.dll) */
            WIN32_FIND_DATAW fd = {};
            HANDLE hf = FindFirstFileW((dir + L"\\*").c_str(), &fd);
            if (hf != INVALID_HANDLE_VALUE) {
                do {
                    if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                        fd.cFileName[0] >= L'0' && fd.cFileName[0] <= L'9') {
                        std::wstring sub = dir + L"\\" + fd.cFileName;
                        for (const wchar_t* d : watchDlls) {
                            std::wstring p = sub + L"\\" + d;
                            if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES &&
                                GetFileAttributesW((p + L".wb_bak").c_str()) == INVALID_FILE_ATTRIBUTES) {
                                FindClose(hf);
                                return true;
                            }
                        }
                    }
                } while (FindNextFileW(hf, &fd));
                FindClose(hf);
            }
            return false;
        };
        if (NeedsSiblingPatch(targetDir)) {
            std::wstring cliExe = ownDir + L"\\winbridge-cli.exe";
            if (GetFileAttributesW(cliExe.c_str()) != INVALID_FILE_ATTRIBUTES) {
                std::wstring pcmd = L"\"" + cliExe + L"\" patch-dlls \"" + targetDir + L"\"";
                std::vector<wchar_t> pmut(pcmd.begin(), pcmd.end()); pmut.push_back(L'\0');
                STARTUPINFOW psi = {}; psi.cb = sizeof(psi);
                PROCESS_INFORMATION ppi = {};
                if (CreateProcessW(cliExe.c_str(), pmut.data(), nullptr, nullptr, FALSE,
                                   CREATE_NO_WINDOW, nullptr, ownDir.c_str(), &psi, &ppi)) {
                    WaitForSingleObject(ppi.hProcess, 15000);
                    CloseHandle(ppi.hThread);
                    CloseHandle(ppi.hProcess);
                }
            }
        }
    }

    std::wstring staticFixups;
    bool isTempExe = false;
    std::wstring launchExe = PrepareExecutableForHost(targetExe, ownDir, patchSubsys, trace, staticFixups, isTempExe);

    std::wstring cmdLine = L"\"" + launchExe + L"\"";
    bool hasNoSandbox = false;
    for (int i = targetIdx + 1; i < argc; ++i) {
        cmdLine += L" ";
        std::wstring a = argv[i];
        if (a == L"--no-sandbox") hasNoSandbox = true;
        cmdLine += (a.find(L' ') != std::wstring::npos) ? (L"\"" + a + L"\"") : a;
    }

    /* WinBridge v2.3.1: Modern Chromium/Electron Win10 sandbox hits CHECK() INT3 (0x80000003)
     * on real Win7/8.1 unless --no-sandbox is supplied. Auto-append --no-sandbox for Chromium/
     * Electron apps on Win7/8.1 so double-clicking Chrome/Edge/Brave/VS Code opens instantly! */
    if (patchSubsys && !hasNoSandbox) {
        bool isChromium =
            _wcsicmp(targetBase.c_str(), L"chrome.exe") == 0 ||
            _wcsicmp(targetBase.c_str(), L"msedge.exe") == 0 ||
            _wcsicmp(targetBase.c_str(), L"brave.exe") == 0 ||
            _wcsicmp(targetBase.c_str(), L"vivaldi.exe") == 0 ||
            _wcsicmp(targetBase.c_str(), L"opera.exe") == 0 ||
            _wcsicmp(targetBase.c_str(), L"Code.exe") == 0 ||
            _wcsicmp(targetBase.c_str(), L"Discord.exe") == 0 ||
            _wcsicmp(targetBase.c_str(), L"Slack.exe") == 0 ||
            _wcsicmp(targetBase.c_str(), L"Obsidian.exe") == 0 ||
            (!targetDir.empty() && GetFileAttributesW((targetDir + L"\\chrome_elf.dll").c_str()) != INVALID_FILE_ATTRIBUTES);
        if (isChromium) {
            cmdLine += L" --no-sandbox";
        }
    }

    SetEnvironmentVariableW(WB_ENV_TARGET_OS_W, targetOs.c_str());
    SetEnvironmentVariableW(WB_ENV_BIN_DIR_W, ownDir.c_str());
    if (!simulateOs.empty())    SetEnvironmentVariableW(WB_ENV_SIMULATE_HOST_W, simulateOs.c_str());
    if (!strictOs.empty())      SetEnvironmentVariableW(WB_ENV_STRICT_LEGACY_W, strictOs.c_str());
    if (trace)                  SetEnvironmentVariableW(WB_ENV_TRACE_W, L"1");
    if (!staticFixups.empty())  SetEnvironmentVariableW(L"WB_STATIC_FIXUPS", staticFixups.c_str());

    wchar_t curPath[32768] = {};
    GetEnvironmentVariableW(L"PATH", curPath, 32768);
    std::wstring gpuPathPrefix;
    if (!gpuBackend.empty() && gpuBackend != L"native") {
        wchar_t localApp[MAX_PATH] = {};
        GetEnvironmentVariableW(L"LOCALAPPDATA", localApp, MAX_PATH);
#if defined(_WIN64)
        const std::wstring archDir = L"x64";
#else
        const std::wstring archDir = L"x86";
#endif
        std::wstring rtRoot = std::wstring(localApp) + L"\\WinBridge\\runtimes";
        if (gpuBackend == L"dxvk" || gpuBackend == L"vkd3d" || gpuBackend == L"lavapipe") {
            std::wstring dxvkDir = rtRoot + L"\\dxvk\\" + archDir;
            std::wstring vkd3dDir = rtRoot + L"\\vkd3d-proton\\" + archDir;
            std::wstring mesaDir = rtRoot + L"\\mesa\\" + archDir;
            if (GetFileAttributesW(vkd3dDir.c_str()) != INVALID_FILE_ATTRIBUTES) {
                gpuPathPrefix += vkd3dDir + L";";
                SetEnvironmentVariableW(L"WINBRIDGE_VKD3D_DIR", vkd3dDir.c_str());
            }
            if (GetFileAttributesW(dxvkDir.c_str()) != INVALID_FILE_ATTRIBUTES) {
                gpuPathPrefix += dxvkDir + L";";
            }
            if (gpuBackend == L"lavapipe" && GetFileAttributesW(mesaDir.c_str()) != INVALID_FILE_ATTRIBUTES) {
                gpuPathPrefix += mesaDir + L";";
#if defined(_WIN64)
                std::wstring icdJson = mesaDir + L"\\lvp_icd.x86_64.json";
#else
                std::wstring icdJson = mesaDir + L"\\lvp_icd.x86.json";
#endif
                if (GetFileAttributesW(icdJson.c_str()) == INVALID_FILE_ATTRIBUTES) {
                    icdJson = mesaDir + L"\\lvp_icd.json";
                }
                if (GetFileAttributesW(icdJson.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    SetEnvironmentVariableW(L"VK_ICD_FILENAMES", icdJson.c_str());
                    SetEnvironmentVariableW(L"VK_DRIVER_FILES", icdJson.c_str());
                }
            }
        }
    }
    std::wstring origDirPrefix;
    if (isTempExe) {
        size_t sl = targetExe.find_last_of(L"\\/");
        if (sl != std::wstring::npos) {
            origDirPrefix = targetExe.substr(0, sl) + L";";
        }
    }
    std::wstring newPath = origDirPrefix + gpuPathPrefix + ownDir + L";" + ownDir + L"\\win10_shims;" + curPath;
    SetEnvironmentVariableW(L"PATH", newPath.c_str());

    /* On real Win7/8.1, Qt 6.x DirectWrite queries Win10 IDWriteFactory3 and renders tofu boxes
     * when OS version is spoofed to Win10; default to GDI fontengine unless user overrides it. */
    if (patchSubsys && GetEnvironmentVariableW(L"QT_QPA_PLATFORM", nullptr, 0) == 0) {
        SetEnvironmentVariableW(L"QT_QPA_PLATFORM", L"windows:fontengine=gdi");
    }
    /* On real Win7/8.1, .NET 6-10 sees our minimal Win10 icu.dll forwarder and tries full ICU;
     * use native Windows NLS (full locale/Turkish support, zero ICU dependency) unless overridden. */
    if (patchSubsys && GetEnvironmentVariableW(L"DOTNET_SYSTEM_GLOBALIZATION_USENLS", nullptr, 0) == 0) {
        SetEnvironmentVariableW(L"DOTNET_SYSTEM_GLOBALIZATION_USENLS", L"1");
    }

    std::wstring loaderPath = ownDir + L"\\wb_loader.dll";
    if (GetFileAttributesW(loaderPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        std::wcerr << L"[WinBridge] Error: wb_loader.dll not found at " << loaderPath << L"\n";
        return 2;
    }

    if (trace) {
        std::wcout << L"[WinBridge] Launching: " << launchExe << L"\n";
        std::wcout << L"[WinBridge] Target Spoof: " << targetOs;
        if (!strictOs.empty())        std::wcout << L" | STRICT VM-less Mode: " << strictOs;
        else if (!simulateOs.empty()) std::wcout << L" | Simulated Host: NT " << simulateOs;
        std::wcout << L"\n[WinBridge] Early Loader: " << loaderPath << L"\n";
    }

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    std::vector<wchar_t> mutableCmd(cmdLine.begin(), cmdLine.end());
    mutableCmd.push_back(L'\0');

    /* When invoked via IFEO\Debugger (--ifeo-child) on the original filename, pass
     * DEBUG_ONLY_THIS_PROCESS so Windows skips re-invoking IFEO, then detach cleanly! */
    DWORD createFlags = CREATE_SUSPENDED;
    bool useDbgDetach = (ifeoChild && !isTempExe);
    if (useDbgDetach) createFlags |= DEBUG_ONLY_THIS_PROCESS;

    if (!CreateProcessW(launchExe.c_str(), mutableCmd.data(), nullptr, nullptr, TRUE,
                        createFlags, nullptr, nullptr, &si, &pi)) {
        std::wcerr << L"[WinBridge] CreateProcessW failed (error " << GetLastError() << L")\n";
        if (isTempExe) DeleteFileW(launchExe.c_str());
        return 3;
    }
    if (useDbgDetach) {
        DebugSetProcessKillOnExit(FALSE);
        DebugActiveProcessStop(pi.dwProcessId);
    }

    /* WinBridge v2.0: Expand suspended child's PEB->ApiSetMap (Win7 v2 / Win8.1 v4)
     * with ALL 891 Windows 10 ApiSet v6 contracts before LdrInitializeThunk runs! */
    winbridge::ExpandRemotePebApiSetMap(pi.hProcess, trace);

    size_t byteLen = (loaderPath.size() + 1) * sizeof(wchar_t);
    void* remotePath = VirtualAllocEx(pi.hProcess, nullptr, byteLen, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (remotePath) {
        SIZE_T written = 0;
        if (WriteProcessMemory(pi.hProcess, remotePath, loaderPath.c_str(), byteLen, &written)) {
            HMODULE hK32 = GetModuleHandleW(L"kernel32.dll");
            auto pLoadLib = reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(hK32, "LoadLibraryW"));
            if (pLoadLib) {
                HANDLE hInject = CreateRemoteThread(pi.hProcess, nullptr, 0, pLoadLib, remotePath, 0, nullptr);
                if (hInject) {
                    WaitForSingleObject(hInject, 10000);
                    CloseHandle(hInject);
                    if (trace) std::wcout << L"[WinBridge] wb_loader.dll early injection succeeded.\n";
                }
            }
        }
        VirtualFreeEx(pi.hProcess, remotePath, 0, MEM_RELEASE);
    }

    ResumeThread(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);

    DWORD exitCode = 0;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    if (isTempExe && launchExe != targetExe) {
        DeleteFileW(launchExe.c_str());
    }
    if (trace) {
        std::wcout << L"[WinBridge] Target process exited with code " << exitCode << L".\n";
    }
    return (int)exitCode;
}

#ifdef WB_WINDOWLESS_RUNNER
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;
    int rc = WbRunnerMain(argc, argv);
    LocalFree(argv);
    return rc;
}
#else
int wmain(int argc, wchar_t** argv) {
    return WbRunnerMain(argc, argv);
}
#endif
