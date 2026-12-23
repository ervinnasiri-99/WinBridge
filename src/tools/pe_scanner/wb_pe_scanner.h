#pragma once
/*
 * WinBridge — Static PE32 / PE32+ Compatibility Scanner
 * Author: Ervin (2026) | License: MIT
 */

#include <string>
#include <vector>
#include <cstdint>

namespace winbridge {

enum class ImportStatus {
    NativeBoth,       /* Native on Windows 7 SP1 & Windows 8.1 */
    Win81NativeShim7, /* Native on Win8.1, emulated by WinBridge on Win7 (OS-Delta) */
    EmulatedBoth,     /* Emulated by WinBridge on both Win7 & Win8.1 */
    Missing           /* Not yet covered by WinBridge */
};

struct ScannedImport {
    std::string  dll_name;
    std::string  func_name;
    bool         delay_load = false;
    ImportStatus status     = ImportStatus::NativeBoth;
    std::string  provider;  /* Native DLL or wb_*.dll */
};

struct PeScanReport {
    bool        valid               = false;
    std::string error_message;
    std::wstring file_path;
    bool        is_64bit            = false;
    uint16_t    os_major            = 0;
    uint16_t    os_minor            = 0;
    uint16_t    subsystem_major     = 0;
    uint16_t    subsystem_minor     = 0;
    uint16_t    subsystem           = 0;
    bool        needs_win7_bypass   = false;
    bool        needs_win81_bypass  = false;

    size_t      total_imports       = 0;
    size_t      native_both_count   = 0;
    size_t      delta_win7_count    = 0;
    size_t      emulated_both_count = 0;
    size_t      missing_count       = 0;

    double      win7_score_pct      = 100.0;
    double      win81_score_pct     = 100.0;

    std::vector<ScannedImport> imports;
};

PeScanReport ScanPeFile(const std::wstring& path);
std::string  FormatPeScanReportText(const PeScanReport& report, bool turkish = false);
std::string  FormatPeScanReportJson(const PeScanReport& report);

} // namespace winbridge
