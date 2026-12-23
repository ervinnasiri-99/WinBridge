/*
 * WinBridge — Zero-Install Portable Launcher (winbridge-run.exe)
 * Author: Ervin (2026) | License: MIT
 *
 * Launches any target executable suspended, injects wb_loader.dll before the
 * application entry point runs, configures OS-Delta / target spoof profile,
 * and propagates the exact child exit code.
 */

#include <windows.h>
#include <iostream>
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
        << L"  winbridge-run.exe [--os=win10|win11|native] [--simulate=6.1|6.3] [--trace] <target.exe> [args...]\n";
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        PrintUsage();
        return 1;
    }

    std::wstring targetOs = L"win10";
    std::wstring simulateOs;
    bool trace = false;
    int targetIdx = -1;

    for (int i = 1; i < argc; ++i) {
        std::wstring arg = argv[i];
        if (arg == L"--help" || arg == L"-h") {
            PrintUsage();
            return 0;
        } else if (arg.rfind(L"--os=", 0) == 0) {
            targetOs = arg.substr(5);
        } else if (arg.rfind(L"--simulate=", 0) == 0) {
            simulateOs = arg.substr(11);
        } else if (arg == L"--trace") {
            trace = true;
        } else {
            targetIdx = i;
            break;
        }
    }

    if (targetIdx < 0) {
        PrintUsage();
        return 1;
    }

    std::wstring targetExe = argv[targetIdx];
    std::wstring cmdLine   = L"\"" + targetExe + L"\"";
    for (int i = targetIdx + 1; i < argc; ++i) {
        cmdLine += L" ";
        std::wstring a = argv[i];
        if (a.find(L' ') != std::wstring::npos) {
            cmdLine += L"\"" + a + L"\"";
        } else {
            cmdLine += a;
        }
    }

    /* Configure child-inherited WinBridge environment */
    SetEnvironmentVariableW(WB_ENV_TARGET_OS_W, targetOs.c_str());
    if (!simulateOs.empty()) {
        SetEnvironmentVariableW(WB_ENV_SIMULATE_HOST_W, simulateOs.c_str());
    }
    if (trace) {
        SetEnvironmentVariableW(WB_ENV_TRACE_W, L"1");
    }

    /* Ensure WinBridge bin directory is first in child PATH so shims resolve cleanly */
    std::wstring ownDir = GetOwnDirectory();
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
        std::wcout << L"[WinBridge] Launching: " << targetExe << L"\n";
        std::wcout << L"[WinBridge] Target Spoof: " << targetOs;
        if (!simulateOs.empty()) std::wcout << L" | Simulated Host: NT " << simulateOs;
        std::wcout << L"\n";
        std::wcout << L"[WinBridge] Early Loader: " << loaderPath << L"\n";
    }

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};

    std::vector<wchar_t> mutableCmd(cmdLine.begin(), cmdLine.end());
    mutableCmd.push_back(L'\0');

    if (!CreateProcessW(
            targetExe.c_str(),
            mutableCmd.data(),
            nullptr, nullptr, TRUE,
            CREATE_SUSPENDED,
            nullptr, nullptr, &si, &pi)) {
        DWORD err = GetLastError();
        std::wcerr << L"[WinBridge] CreateProcessW failed (error " << err << L")\n";
        return 3;
    }

    /* Early inject wb_loader.dll before target entry point executes */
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

    if (trace) {
        std::wcout << L"[WinBridge] Target process exited with code " << exitCode << L".\n";
    }
    return (int)exitCode;
}
