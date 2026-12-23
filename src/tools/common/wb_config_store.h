#pragma once
/*
 * WinBridge — Per-App Profile & IFEO Registry Configuration Store
 * Author: Ervin (2026) | License: MIT
 */

#include <string>
#include <vector>
#include <cstdint>
#include "winbridge/wb_common.h"
#include "winbridge/wb_config.h"

namespace winbridge {

struct AppProfile {
    std::wstring exe_path;
    std::wstring exe_name;
    uint32_t     target_os = WB_TARGET_WIN10_22H2;
    uint32_t     flags     = WB_FLAGS_DEFAULT;
    bool         use_ifeo  = false;
};

std::wstring ExtractBaseName(const std::wstring& fullPath);
bool         SaveAppProfile(const AppProfile& profile, bool registerIfeo, std::wstring& outError);
bool         RemoveAppProfile(const std::wstring& exePathOrName, std::wstring& outError);
std::vector<AppProfile> ListAppProfiles();

} // namespace winbridge
