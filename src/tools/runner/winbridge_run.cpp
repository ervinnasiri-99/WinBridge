/*
 * WinBridge v0.2 — Zero-Install Portable Launcher & VM-less Strict Legacy Runner
 * Author: Ervin (2026) | License: MIT
 *
 * Usage:
 *   winbridge-run.exe [--os=win10|win11|native] [--simulate=6.1|6.3]
 *                     [--strict-os=win7|win81] [--patch-subsystem]
 *                     [--trace] <target.exe> [args...]
 */

#include <windows.h>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include "winbridge/wb_common.h"
#include "winbridge/wb_config.h"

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
        << L"                    [--strict-os=win7|win81] [--patch-subsystem] [--trace] <target.exe> [args...]\n";
}

/* Optional non-destructive PE Subsystem Version bypass (6.1) for Win7/8.1 without kernel driver */
static std::wstring CreateSubsystemPatchedCopy(const std::wstring& srcPath) {
    std::ifstream ifs(srcPath, std::ios::binary | std::ios::ate);
    if (!ifs) return srcPath;
    auto sz = ifs.tellg();
    if (sz < 128) return srcPath;
    ifs.seekg(0);
    std::vector<uint8_t> buf((size_t)sz);
    if (!ifs.read(reinterpret_cast<char*>(buf.data()), sz)) return srcPath;

    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(buf.data());
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return srcPath;
    size_t optOff = (size_t)dos->e_lfanew + 4 + sizeof(IMAGE_FILE_HEADER);
    if (optOff + 64 > buf.size()) return srcPath;

    uint16_t magic = *reinterpret_cast<uint16_t*>(buf.data() + optOff);
    if (magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        auto* opt = reinterpret_cast<IMAGE_OPTIONAL_HEADER64*>(buf.data() + optOff);
        if (opt->MajorSubsystemVersion > 6 || (opt->MajorSubsystemVersion == 6 && opt->MinorSubsystemVersion > 1)) {
            opt->MajorOperatingSystemVersion = 6; opt->MinorOperatingSystemVersion = 1;
            opt->MajorSubsystemVersion = 6;       opt->MinorSubsystemVersion = 1;
        }
    } else if (magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
        auto* opt = reinterpret_cast<IMAGE_OPTIONAL_HEADER32*>(buf.data() + optOff);
        if (opt->MajorSubsystemVersion > 6 || (opt->MajorSubsystemVersion == 6 && opt->MinorSubsystemVersion > 1)) {
            opt->MajorOperatingSystemVersion = 6; opt->MinorOperatingSystemVersion = 1;
            opt->MajorSubsystemVersion = 6;       opt->MinorSubsystemVersion = 1;
        }
    }

    wchar_t tmpDir[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tmpDir);
    std::wstring dst = std::wstring(tmpDir) + L"wb_subsys_" + std::to_wstring(GetCurrentProcessId()) + L".exe";
    std::ofstream ofs(dst, std::ios::binary);
    if (!ofs) return srcPath;
    ofs.write(reinterpret_cast<const char*>(buf.data()), (std::streamsize)buf.size());
    return dst;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) { PrintUsage(); return 1; }

    std::wstring targetOs = L"win10";
    std::wstring simulateOs;
    std::wstring strictOs;
    bool patchSubsys = false;
    bool trace = false;
    int targetIdx = -1;

    for (int i = 1; i < argc; ++i) {
        std::wstring arg = argv[i];
        if (arg == L"--help" || arg == L"-h") { PrintUsage(); return 0; }
        else if (arg.rfind(L"--os=", 0) == 0)        targetOs = arg.substr(5);
        else if (arg.rfind(L"--simulate=", 0) == 0)  simulateOs = arg.substr(11);
        else if (arg.rfind(L"--strict-os=", 0) == 0) strictOs = arg.substr(12);
        else if (arg == L"--patch-subsystem")        patchSubsys = true;
        else if (arg == L"--trace")                  trace = true;
        else { targetIdx = i; break; }
    }

    if (targetIdx < 0) { PrintUsage(); return 1; }

    std::wstring targetExe = argv[targetIdx];
    std::wstring launchExe = patchSubsys ? CreateSubsystemPatchedCopy(targetExe) : targetExe;

    std::wstring cmdLine = L"\"" + launchExe + L"\"";
    for (int i = targetIdx + 1; i < argc; ++i) {
        cmdLine += L" ";
        std::wstring a = argv[i];
        cmdLine += (a.find(L' ') != std::wstring::npos) ? (L"\"" + a + L"\"") : a;
    }

    std::wstring ownDir = GetOwnDirectory();
    SetEnvironmentVariableW(WB_ENV_TARGET_OS_W, targetOs.c_str());
    SetEnvironmentVariableW(WB_ENV_BIN_DIR_W, ownDir.c_str());
    if (!simulateOs.empty()) SetEnvironmentVariableW(WB_ENV_SIMULATE_HOST_W, simulateOs.c_str());
    if (!strictOs.empty())   SetEnvironmentVariableW(WB_ENV_STRICT_LEGACY_W, strictOs.c_str());
    if (trace)               SetEnvironmentVariableW(WB_ENV_TRACE_W, L"1");

    wchar_t curPath[32768] = {};
    GetEnvironmentVariableW(L"PATH", curPath, 32768);
    std::wstring newPath = ownDir + L";" + curPath;
    SetEnvironmentVariableW(L"PATH", newPath.c_str());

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

    if (!CreateProcessW(launchExe.c_str(), mutableCmd.data(), nullptr, nullptr, TRUE,
                        CREATE_SUSPENDED, nullptr, nullptr, &si, &pi)) {
        std::wcerr << L"[WinBridge] CreateProcessW failed (error " << GetLastError() << L")\n";
        return 3;
    }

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

    if (patchSubsys && launchExe != targetExe) {
        DeleteFileW(launchExe.c_str());
    }
    if (trace) {
        std::wcout << L"[WinBridge] Target process exited with code " << exitCode << L".\n";
    }
    return (int)exitCode;
}
