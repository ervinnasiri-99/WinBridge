/*
 * WinBridge — Per-App Profile & IFEO Registry Configuration Store
 * Author: Ervin (2026) | License: MIT
 */

#include "common/wb_config_store.h"
#include <windows.h>

namespace winbridge {

std::wstring ExtractBaseName(const std::wstring& fullPath) {
    size_t pos = fullPath.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? fullPath : fullPath.substr(pos + 1);
}

static std::wstring MakeProfileSubkey(const std::wstring& exeName) {
    return std::wstring(WB_REG_PROFILES_KEY_W) + L"\\" + exeName;
}

bool SaveAppProfile(const AppProfile& profile, bool registerIfeo, std::wstring& outError) {
    std::wstring name = profile.exe_name.empty() ? ExtractBaseName(profile.exe_path) : profile.exe_name;
    if (name.empty()) {
        outError = L"Invalid executable path";
        return false;
    }

    /* Store profile in HKCU\SOFTWARE\WinBridge\Profiles\<ExeName> (works without Admin!) */
    HKEY hKey = nullptr;
    LONG st = RegCreateKeyExW(HKEY_CURRENT_USER, MakeProfileSubkey(name).c_str(),
                              0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr);
    if (st != ERROR_SUCCESS) {
        outError = L"Failed to open HKCU WinBridge registry key";
        return false;
    }

    RegSetValueExW(hKey, L"ExePath", 0, REG_SZ,
                   reinterpret_cast<const BYTE*>(profile.exe_path.c_str()),
                   (DWORD)((profile.exe_path.size() + 1) * sizeof(wchar_t)));
    RegSetValueExW(hKey, L"TargetOs", 0, REG_DWORD,
                   reinterpret_cast<const BYTE*>(&profile.target_os), sizeof(DWORD));
    RegSetValueExW(hKey, L"Flags", 0, REG_DWORD,
                   reinterpret_cast<const BYTE*>(&profile.flags), sizeof(DWORD));
    DWORD ifeoFlag = registerIfeo ? 1u : 0u;
    RegSetValueExW(hKey, L"UseIfeo", 0, REG_DWORD,
                   reinterpret_cast<const BYTE*>(&ifeoFlag), sizeof(DWORD));
    RegCloseKey(hKey);

    /* Optionally register zero-System32 IFEO Debugger launcher in HKLM (requires elevation).
     * Using IFEO\Debugger -> winbridge-run.exe --ifeo-child avoids copying DLLs into System32,
     * prevents 0xC0000142 VerifierDlls failures, and automatically handles Subsystem 10.0 EXEs! */
    if (registerIfeo) {
        std::wstring ifeoPath = std::wstring(WB_REG_IFEO_KEY_W) + L"\\" + name;
        HKEY hIfeo = nullptr;
        st = RegCreateKeyExW(HKEY_LOCAL_MACHINE, ifeoPath.c_str(),
                             0, nullptr, 0, KEY_WRITE, nullptr, &hIfeo, nullptr);
        if (st == ERROR_SUCCESS) {
            wchar_t selfBuf[MAX_PATH] = {};
            GetModuleFileNameW(nullptr, selfBuf, MAX_PATH);
            std::wstring ownDir(selfBuf);
            size_t sl = ownDir.find_last_of(L"\\/");
            ownDir = (sl == std::wstring::npos) ? L"." : ownDir.substr(0, sl);
            std::wstring osArg = (profile.target_os == WB_TARGET_WIN11_24H2) ? L"--os=win11" : L"--os=win10";
            std::wstring dbgCmd = L"\"" + ownDir + L"\\winbridge-run.exe\" --ifeo-child " + osArg;

            /* Clean any legacy VerifierDlls keys first so they don't conflict */
            RegDeleteValueW(hIfeo, L"VerifierDlls");
            RegDeleteValueW(hIfeo, L"VerifierFlags");
            RegDeleteValueW(hIfeo, L"GlobalFlag");

            RegSetValueExW(hIfeo, L"Debugger", 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(dbgCmd.c_str()),
                           (DWORD)((dbgCmd.size() + 1) * sizeof(wchar_t)));
            RegCloseKey(hIfeo);
        } else {
            outError = L"Saved HKCU profile, but HKLM IFEO registration requires Administrator privileges (use winbridge-run.exe or run elevated).";
            return true;
        }
    }
    return true;
}

bool RemoveAppProfile(const std::wstring& exePathOrName, std::wstring& outError) {
    std::wstring name = ExtractBaseName(exePathOrName);
    if (name.empty()) {
        outError = L"Invalid executable name";
        return false;
    }

    RegDeleteTreeW(HKEY_CURRENT_USER, MakeProfileSubkey(name).c_str());

    std::wstring ifeoPath = std::wstring(WB_REG_IFEO_KEY_W) + L"\\" + name;
    HKEY hIfeo = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, ifeoPath.c_str(), 0, KEY_WRITE, &hIfeo) == ERROR_SUCCESS) {
        RegDeleteValueW(hIfeo, L"Debugger");
        RegDeleteValueW(hIfeo, L"VerifierDlls");
        RegDeleteValueW(hIfeo, L"VerifierFlags");
        RegDeleteValueW(hIfeo, L"GlobalFlag");
        RegCloseKey(hIfeo);
    }
    return true;
}

std::vector<AppProfile> ListAppProfiles() {
    std::vector<AppProfile> result;
    HKEY hRoot = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, WB_REG_PROFILES_KEY_W, 0, KEY_READ, &hRoot) != ERROR_SUCCESS) {
        return result;
    }

    wchar_t subName[256];
    for (DWORD idx = 0; ; ++idx) {
        DWORD nameLen = 256;
        LONG st = RegEnumKeyExW(hRoot, idx, subName, &nameLen, nullptr, nullptr, nullptr, nullptr);
        if (st != ERROR_SUCCESS) break;

        HKEY hSub = nullptr;
        if (RegOpenKeyExW(hRoot, subName, 0, KEY_READ, &hSub) == ERROR_SUCCESS) {
            AppProfile p;
            p.exe_name = subName;

            wchar_t pathBuf[WB_MAX_PROFILE_PATH] = {};
            DWORD cb = sizeof(pathBuf);
            if (RegQueryValueExW(hSub, L"ExePath", nullptr, nullptr, reinterpret_cast<BYTE*>(pathBuf), &cb) == ERROR_SUCCESS) {
                p.exe_path = pathBuf;
            }
            cb = sizeof(DWORD);
            RegQueryValueExW(hSub, L"TargetOs", nullptr, nullptr, reinterpret_cast<BYTE*>(&p.target_os), &cb);
            cb = sizeof(DWORD);
            RegQueryValueExW(hSub, L"Flags", nullptr, nullptr, reinterpret_cast<BYTE*>(&p.flags), &cb);
            DWORD ifeo = 0;
            cb = sizeof(DWORD);
            RegQueryValueExW(hSub, L"UseIfeo", nullptr, nullptr, reinterpret_cast<BYTE*>(&ifeo), &cb);
            p.use_ifeo = (ifeo != 0);

            result.push_back(std::move(p));
            RegCloseKey(hSub);
        }
    }

    RegCloseKey(hRoot);
    return result;
}

} // namespace winbridge
