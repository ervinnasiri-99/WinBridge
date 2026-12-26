#pragma once
/*
 * WinBridge v2.3 — Universal Auto-Bridge Engine (Zero-Config Automatic Interception)
 * Author: Ervin (2026) | License: MIT
 *
 * Automatically detects Win10/11-only executables (Subsystem >= 10.0 OR Win10-only
 * static imports) and registers reversible WinBridgeManaged IFEO Debugger hooks so
 * users can double-click Chrome, Edge, Brave, VS Code, Discord, Steam, or ANY new
 * 2026 app directly — zero System32 patching, zero manual Manager entry!
 */

#include <string>
#include <vector>
#include <cstdint>

namespace winbridge {

struct AutoBridgeCheckResult {
    bool         needs_winbridge = false;
    bool         is_gui_app      = true;
    uint16_t     subsys_major    = 0;
    uint16_t     subsys_minor    = 0;
    std::wstring reason;
};

struct AutoBridgeStats {
    bool     enabled          = false;
    bool     guard_running    = false;
    uint32_t managed_ifeo_cnt = 0;
};

bool IsProtectedSystemExecutable(const std::wstring& exeName, const std::wstring& fullPath);
AutoBridgeCheckResult AnalyzeExeForAutoBridge(const std::wstring& exePath);

bool RegisterAutoBridgeExe(const std::wstring& exeName, const std::wstring& winBridgeDir,
                           bool isGuiApp, const std::wstring& reason, std::wstring& outError,
                           const std::wstring& filterFullPath = L"");
bool UnregisterAutoBridgeExe(const std::wstring& exeName);

uint32_t EnableBuiltInAutoBridgeCatalog(const std::wstring& winBridgeDir);
uint32_t ScanDirectoryForAutoBridge(const std::wstring& rootDir, const std::wstring& winBridgeDir,
                                    int maxDepth = 4, std::vector<std::wstring>* outAdded = nullptr);
uint32_t ScanStandardInstallDirsForAutoBridge(const std::wstring& winBridgeDir,
                                              std::vector<std::wstring>* outAdded = nullptr);
uint32_t DisableAllAutoBridge();

bool SetAutoBridgeLogonGuard(const std::wstring& winBridgeDir, bool enable);
bool LaunchGuardProcess(const std::wstring& winBridgeDir);
void StopGuardProcess();
AutoBridgeStats QueryAutoBridgeStatus();

} // namespace winbridge
