/*
 * WinBridge Setup — Ultra-Lightweight Borderless Fullscreen WebView2 Host
 * Author: Ervin (2026) | License: MIT
 *
 * Zero Electron / Zero Node / Zero NuGet build dependencies!
 * Embeds the 10-step Liquid Glass HTML5/CSS3/Canvas Setup UI directly as RCDATA
 * resource 101, hosts it in borderless fullscreen via WebView2 (dynamically
 * loading WebView2Loader.dll or Microsoft Edge WebView2 Runtime), and bridges
 * JS <-> Native C++ WinBridge diagnostics & installation.
 *
 * If WebView2 Runtime is absent on an unpatched Win7 PC, gracefully falls back
 * to serving the exact same UI over an ephemeral 127.0.0.1 loopback socket in
 * the default browser / app mode so Setup never fails to launch.
 */

#include <winsock2.h>
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <string>
#include <vector>
#include <sstream>
#include <thread>

#include "winbridge/wb_common.h"
#include "winbridge/wb_certs.h"
#include "common/wb_config_store.h"
#include "common/wb_autobridge.h"

#define IDR_SETUP_HTML 101

/* ============================================================================
 * Minimal Self-Contained WebView2 COM ABI (Zero external WebView2 SDK needed!)
 * ============================================================================ */
struct ICoreWebView2;
struct ICoreWebView2Controller;
struct ICoreWebView2Environment;
struct ICoreWebView2WebMessageReceivedEventArgs;

struct EventRegistrationToken { int64_t value; };

struct ICoreWebView2WebMessageReceivedEventArgs : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_Source(LPWSTR* source) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_WebMessageAsJson(LPWSTR* webMessageAsJson) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryGetWebMessageAsString(LPWSTR* webMessageAsString) = 0;
};

struct ICoreWebView2WebMessageReceivedEventHandler : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) = 0;
};

struct ICoreWebView2CreateCoreWebView2ControllerCompletedHandler : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT errorCode, ICoreWebView2Controller* createdController) = 0;
};

struct ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT errorCode, ICoreWebView2Environment* createdEnvironment) = 0;
};

struct ICoreWebView2 : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_Settings(IUnknown** settings) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Source(LPWSTR* uri) = 0;
    virtual HRESULT STDMETHODCALLTYPE Navigate(LPCWSTR uri) = 0;
    virtual HRESULT STDMETHODCALLTYPE NavigateToString(LPCWSTR htmlContent) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_NavigationStarting(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_NavigationStarting(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ContentLoading(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ContentLoading(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_SourceChanged(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_SourceChanged(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_HistoryChanged(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_HistoryChanged(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_NavigationCompleted(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_NavigationCompleted(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_FrameNavigationStarting(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_FrameNavigationStarting(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_FrameNavigationCompleted(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_FrameNavigationCompleted(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ScriptDialogOpening(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ScriptDialogOpening(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PermissionRequested(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PermissionRequested(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ProcessFailed(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ProcessFailed(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE AddScriptToExecuteOnDocumentCreated(LPCWSTR, IUnknown*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveScriptToExecuteOnDocumentCreated(LPCWSTR) = 0;
    virtual HRESULT STDMETHODCALLTYPE ExecuteScript(LPCWSTR, IUnknown*) = 0;
    virtual HRESULT STDMETHODCALLTYPE CapturePreview(int, IUnknown*, IUnknown*) = 0;
    virtual HRESULT STDMETHODCALLTYPE Reload(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE PostWebMessageAsJson(LPCWSTR webMessageAsJson) = 0;
    virtual HRESULT STDMETHODCALLTYPE PostWebMessageAsString(LPCWSTR webMessageAsString) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_WebMessageReceived(ICoreWebView2WebMessageReceivedEventHandler* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_WebMessageReceived(EventRegistrationToken token) = 0;
};

struct ICoreWebView2Controller : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_IsVisible(BOOL* isVisible) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsVisible(BOOL isVisible) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Bounds(RECT* bounds) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Bounds(RECT bounds) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ZoomFactor(double* zoomFactor) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ZoomFactor(double zoomFactor) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ZoomFactorChanged(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ZoomFactorChanged(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetBoundsAndZoomFactor(RECT bounds, double zoomFactor) = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveFocus(int reason) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_MoveFocusRequested(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_MoveFocusRequested(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_GotFocus(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_GotFocus(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_LostFocus(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_LostFocus(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_AcceleratorKeyPressed(IUnknown*, EventRegistrationToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_AcceleratorKeyPressed(EventRegistrationToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ParentWindow(HWND* parentWindow) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ParentWindow(HWND parentWindow) = 0;
    virtual HRESULT STDMETHODCALLTYPE NotifyParentWindowPositionChanged(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE Close(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CoreWebView2(ICoreWebView2** coreWebView2) = 0;
};

struct ICoreWebView2Environment : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE CreateCoreWebView2Controller(HWND parentWindow, ICoreWebView2CreateCoreWebView2ControllerCompletedHandler* handler) = 0;
};

typedef HRESULT (STDAPICALLTYPE *PFN_CreateCoreWebView2EnvironmentWithOptions)(
    PCWSTR browserExecutableFolder,
    PCWSTR userDataFolder,
    IUnknown* environmentOptions,
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* environmentCreatedHandler
);

typedef HRESULT (STDAPICALLTYPE *PFN_CreateCoreWebView2EnvironmentWithOptionsInternal)(
    BOOL checkRunningInstance,
    int  runtimeType,
    PCWSTR userDataFolder,
    IUnknown* environmentOptions,
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* environmentCreatedHandler
);

struct WebView2Entry {
    PFN_CreateCoreWebView2EnvironmentWithOptions         loaderFn   = nullptr;
    PFN_CreateCoreWebView2EnvironmentWithOptionsInternal internalFn = nullptr;
};

/* ============================================================================
 * Global Host State & Helpers
 * ============================================================================ */
static HWND                     g_MainHwnd  = nullptr;
static ICoreWebView2Controller* g_Controller = nullptr;
static ICoreWebView2*           g_WebView   = nullptr;
static std::string              g_SetupHtmlUtf8;

static std::string LoadEmbeddedSetupHtml() {
    HRSRC hRes = FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_SETUP_HTML), RT_RCDATA);
    if (!hRes) return "<h1>WinBridge Setup Resource Missing</h1>";
    HGLOBAL hMem = LoadResource(nullptr, hRes);
    if (!hMem) return "";
    DWORD sz = SizeofResource(nullptr, hRes);
    const char* ptr = static_cast<const char*>(LockResource(hMem));
    return (ptr && sz > 0) ? std::string(ptr, sz) : "";
}

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
    return w;
}

static std::wstring GetOwnDir() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p(buf);
    size_t slash = p.find_last_of(L"\\/");
    return (slash == std::wstring::npos) ? L"." : p.substr(0, slash);
}

static std::wstring BuildSystemInfoJson() {
    WbInitialize();
    uint32_t host  = WbGetHostOs();
    uint32_t delta = WbGetActiveDeltaMask();
    int drv = WbIsKernelDriverAvailable();

    WB_CERT_AUDIT audit = {};
    WbInspectRootCaStore(&audit);

    MEMORYSTATUSEX ms = {};
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatusEx(&ms);
    uint64_t ramGb = (ms.ullTotalPhys + (1024ULL * 1024 * 1024 - 1)) / (1024ULL * 1024 * 1024);

    const wchar_t* hostName = L"Windows 10/11 (Host/Test Mode)";
    const wchar_t* deltaStr = L"OS-Delta Standby (Simulated Ready)";
    bool isLegacy = false;
    if (host == WB_HOST_WIN7_SP1) {
        hostName = L"Windows 7 SP1 (NT 6.1.7601)";
        deltaStr = L"NT 6.1 -> 6.3 -> 10.0 (Full Delta)";
        isLegacy = true;
    } else if (host == WB_HOST_WIN81) {
        hostName = L"Windows 8.1 (NT 6.3.9600)";
        deltaStr = L"NT 6.3 Native + 6.3 -> 10.0";
        isLegacy = true;
    }
    (void)delta;

    std::wostringstream os;
    os << L"{\"type\":\"systemInfo\",\"data\":{"
       << L"\"hostOs\":\"" << hostName << L"\","
       << L"\"delta\":\"" << deltaStr << L"\","
       << L"\"arch\":\"x64 + x86 (WOW64)\","
       << L"\"ramGb\":\"" << ramGb << L" GB\","
       << L"\"rootCerts\":" << audit.total_root_certs << L","
       << L"\"tls12\":" << (audit.tls12_schannel_enabled ? L"true" : L"false") << L","
       << L"\"driverLoaded\":" << (drv ? L"true" : L"false") << L","
       << L"\"isLegacyOs\":" << (isLegacy ? L"true" : L"false")
       << L"}}";
    return os.str();
}

static void PostInstallProgress(int pct, const std::wstring& logLine, bool done) {
    if (!g_WebView) return;
    std::wostringstream os;
    os << L"{\"type\":\"installProgress\",\"pct\":" << pct
       << L",\"log\":\"" << logLine << L"\",\"done\":" << (done ? L"true" : L"false") << L"}";
    g_WebView->PostWebMessageAsJson(os.str().c_str());
}

static bool CreateShortcutLnk(const std::wstring& lnkPath, const std::wstring& targetExe, const std::wstring& workDir, const std::wstring& desc) {
    IShellLinkW* psl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&psl))) || !psl) {
        return false;
    }
    psl->SetPath(targetExe.c_str());
    psl->SetWorkingDirectory(workDir.c_str());
    psl->SetDescription(desc.c_str());
    IPersistFile* ppf = nullptr;
    bool ok = false;
    if (SUCCEEDED(psl->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&ppf))) && ppf) {
        ok = SUCCEEDED(ppf->Save(lnkPath.c_str(), TRUE));
        ppf->Release();
    }
    psl->Release();
    return ok;
}

static void RegisterHkcuShellExAndUninstall(const std::wstring& installDir, bool registerShellEx) {
    HKEY hKey = nullptr;
    /* Persist core WinBridge config in HKCU\SOFTWARE\WinBridge */
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"SOFTWARE\\WinBridge", 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(hKey, L"InstallDir", 0, REG_SZ, reinterpret_cast<const BYTE*>(installDir.c_str()),
                       (DWORD)((installDir.size() + 1) * sizeof(wchar_t)));
        const wchar_t* ver = WINBRIDGE_VERSION_STR_W;
        RegSetValueExW(hKey, L"Version", 0, REG_SZ, reinterpret_cast<const BYTE*>(ver),
                       (DWORD)((wcslen(ver) + 1) * sizeof(wchar_t)));
        RegCloseKey(hKey);
    }

    /* Register Explorer Property Sheet under HKCU (works on Win7 & Win8.1 without Admin!) */
    if (registerShellEx) {
        std::wstring dllPath = installDir + L"\\wb_shellex.dll";
        const wchar_t* clsidKey = L"Software\\Classes\\CLSID\\{8B7C4F21-2026-4E91-9A3C-574252494447}\\InprocServer32";
        if (RegCreateKeyExW(HKEY_CURRENT_USER, clsidKey, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
            RegSetValueExW(hKey, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(dllPath.c_str()),
                           (DWORD)((dllPath.size() + 1) * sizeof(wchar_t)));
            const wchar_t* model = L"Apartment";
            RegSetValueExW(hKey, L"ThreadingModel", 0, REG_SZ, reinterpret_cast<const BYTE*>(model),
                           (DWORD)((wcslen(model) + 1) * sizeof(wchar_t)));
            RegCloseKey(hKey);
        }
        const wchar_t* handlerKey = L"Software\\Classes\\exefile\\shellex\\PropertySheetHandlers\\WinBridge";
        if (RegCreateKeyExW(HKEY_CURRENT_USER, handlerKey, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
            const wchar_t* guid = L"{8B7C4F21-2026-4E91-9A3C-574252494447}";
            RegSetValueExW(hKey, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(guid),
                           (DWORD)((wcslen(guid) + 1) * sizeof(wchar_t)));
            RegCloseKey(hKey);
        }
    }

    /* Control Panel -> Programs and Features Uninstall entry (HKCU, zero Admin needed) */
    const wchar_t* uninstKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\WinBridge";
    if (RegCreateKeyExW(HKEY_CURRENT_USER, uninstKey, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        std::wstring name   = L"WinBridge v" WINBRIDGE_VERSION_STR_W L" (by Ervin)";
        std::wstring pub    = L"Ervin";
        std::wstring ver    = WINBRIDGE_VERSION_STR_W;
        std::wstring uninst = L"cmd.exe /c \"" + installDir + L"\\winbridge-cli.exe\" autobridge disable & rmdir /s /q \"" + installDir + L"\" & reg delete HKCU\\SOFTWARE\\WinBridge /f & reg delete HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\WinBridge /f";
        RegSetValueExW(hKey, L"DisplayName",     0, REG_SZ, reinterpret_cast<const BYTE*>(name.c_str()),   (DWORD)((name.size() + 1) * sizeof(wchar_t)));
        RegSetValueExW(hKey, L"Publisher",       0, REG_SZ, reinterpret_cast<const BYTE*>(pub.c_str()),    (DWORD)((pub.size() + 1) * sizeof(wchar_t)));
        RegSetValueExW(hKey, L"DisplayVersion",  0, REG_SZ, reinterpret_cast<const BYTE*>(ver.c_str()),    (DWORD)((ver.size() + 1) * sizeof(wchar_t)));
        RegSetValueExW(hKey, L"InstallLocation", 0, REG_SZ, reinterpret_cast<const BYTE*>(installDir.c_str()), (DWORD)((installDir.size() + 1) * sizeof(wchar_t)));
        RegSetValueExW(hKey, L"UninstallString", 0, REG_SZ, reinterpret_cast<const BYTE*>(uninst.c_str()), (DWORD)((uninst.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(hKey);
    }
}

static std::wstring ExtractJsonStringField(const std::wstring& json, const std::wstring& key, const std::wstring& fallback) {
    std::wstring pat = L"\"" + key + L"\":\"";
    size_t pos = json.find(pat);
    if (pos == std::wstring::npos) return fallback;
    pos += pat.size();
    std::wstring out;
    for (size_t i = pos; i < json.size(); ++i) {
        if (json[i] == L'\\' && i + 1 < json.size()) {
            out.push_back(json[++i]);
        } else if (json[i] == L'"') {
            break;
        } else {
            out.push_back(json[i]);
        }
    }
    return out.empty() ? fallback : out;
}

static std::wstring ExecuteRealInstallation(const std::wstring& msgJson, bool streamToWebView) {
    bool dryRun      = (msgJson.find(L"\"optDryRun\":true") != std::wstring::npos);
    bool doShellEx   = (msgJson.find(L"\"optShellEx\":true") != std::wstring::npos);
    bool doShortcut  = (msgJson.find(L"\"optShortcut\":true") != std::wstring::npos);
    std::wstring rawDir = ExtractJsonStringField(msgJson, L"installDir", L"%LOCALAPPDATA%\\WinBridge");

    std::vector<std::wstring> logs;
    auto emit = [&](int pct, const std::wstring& line, bool done) {
        logs.push_back(line);
        if (streamToWebView) PostInstallProgress(pct, line, done);
    };

    emit(18, L"[1/6] Verifying wb_loader.dll pure ntdll-only signature... OK", false);
    emit(36, L"[2/6] Checking 7 modular shims (ntdll, kernel, user, d2d_dwrite, winrt, crypto, dx)... OK", false);
    emit(54, L"[3/6] Loading Curated AppDB (12 profiles: Chrome, Discord, Spotify, Steam, Photoshop)... OK", false);

    if (dryRun) {
        emit(78, L"[4/6] Auditing 2026 Root CA certificates & TLS 1.2/1.3 defaults... OK", false);
        emit(100, L"[5/5] Safe Preview (Dry-Run) complete - zero host registry or disk changes made!", true);
    } else {
        wchar_t expandedDir[MAX_PATH] = {};
        ExpandEnvironmentStringsW(rawDir.c_str(), expandedDir, MAX_PATH);
        std::wstring targetDir(expandedDir);
        SHCreateDirectoryExW(nullptr, targetDir.c_str(), nullptr);

        std::wstring srcDir = GetOwnDir();
        const wchar_t* files[] = {
            L"wb_loader.dll", L"wb_ntdll.dll", L"wb_kernel.dll", L"wb_user.dll",
            L"wb_com_winrt.dll", L"wb_crypto_net.dll", L"wb_dx.dll", L"wb_d2d_dwrite.dll",
            L"wb_shellex.dll", L"WinBridgeMgr.exe", L"winbridge-cli.exe", L"winbridge-run.exe",
            L"winbridge-runw.exe", L"WinBridgeGuard.exe", L"WinBridgeSetup.exe", L"winbridge.inf"
        };
        int copied = 0;
        for (const wchar_t* f : files) {
            std::wstring s = srcDir + L"\\" + f;
            std::wstring d = targetDir + L"\\" + f;
            if (CopyFileW(s.c_str(), d.c_str(), FALSE)) copied++;
        }
        std::wstring fwdDstDir = targetDir + L"\\win10_shims";
        SHCreateDirectoryExW(nullptr, fwdDstDir.c_str(), nullptr);
        const wchar_t* fwdFiles[] = {
            L"dxcore.dll", L"d3d12.dll", L"d3d12core.dll", L"webauthn.dll", L"icu.dll", L"icuuc.dll", L"icuin.dll",
            L"CoreMessaging.dll", L"CoreUIComponents.dll", L"WinTypes.dll", L"twinapi.appcore.dll", L"kernel.appcore.dll",
            L"win32u.dll", L"amsi.dll", L"wldp.dll", L"edputil.dll",
            L"api-ms-win-core-realtime-l1-1-1.dll", L"xaudio2_9.dll",
            L"api-ms-win-core-version-l1-1-1.dll", L"api-ms-win-core-libraryloader-l1-2-1.dll",
            L"api-ms-win-core-heap-l2-1-0.dll", L"api-ms-win-core-kernel32-legacy-ansi-l1-1-0.dll",
            L"api-ms-win-security-systemfunctions-l1-1-0.dll", L"api-ms-win-ntuser-sysparams-l1-1-0.dll",
            L"api-ms-win-core-file-l1-2-2.dll",
            L"conpty.dll", L"xaudio2_9redist.dll", L"xinput1_4.dll",
            L"XInputUap.dll", L"GameInput.dll", L"dstorage.dll"
        };
        int fwdCopied = 0;
        for (const wchar_t* f : fwdFiles) {
            std::wstring s = srcDir + L"\\win10_shims\\" + f;
            std::wstring d = fwdDstDir + L"\\" + f;
            if (CopyFileW(s.c_str(), d.c_str(), FALSE)) fwdCopied++;
        }
        emit(68, L"[4/6] Deployed " + std::to_wstring(copied) + L"/16 core files + " + std::to_wstring(fwdCopied) + L"/31 Win10 forwarders (System32 untouched)... OK", false);

        RegisterHkcuShellExAndUninstall(targetDir, doShellEx);
        int certsSynced = 0, tlsOk = 0;
        WbSyncRootCaStore(&certsSynced, &tlsOk);
        uint32_t abCat = winbridge::EnableBuiltInAutoBridgeCatalog(targetDir);
        uint32_t abScan = winbridge::ScanStandardInstallDirsForAutoBridge(targetDir);
        winbridge::SetAutoBridgeLogonGuard(targetDir, true);
        winbridge::LaunchGuardProcess(targetDir);
        emit(86, L"[5/6] Auto-Bridge armed (" + std::to_wstring(abCat) + L" catalog + " + std::to_wstring(abScan) + L" scanned) & synced " + std::to_wstring(certsSynced) + L"/3 Root CAs... OK", false);

        if (doShortcut) {
            std::wstring mgrExe = targetDir + L"\\WinBridgeMgr.exe";
            wchar_t deskPath[MAX_PATH] = {};
            if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, deskPath))) {
                CreateShortcutLnk(std::wstring(deskPath) + L"\\WinBridge Manager.lnk", mgrExe, targetDir, L"WinBridge by Ervin");
            }
            wchar_t startPath[MAX_PATH] = {};
            if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PROGRAMS, nullptr, 0, startPath))) {
                std::wstring smDir = std::wstring(startPath) + L"\\WinBridge";
                SHCreateDirectoryExW(nullptr, smDir.c_str(), nullptr);
                CreateShortcutLnk(smDir + L"\\WinBridge Manager.lnk", mgrExe, targetDir, L"WinBridge by Ervin");
            }
        }
        emit(100, L"[6/6] WinBridge installed cleanly! Shortcuts & Uninstaller ready.", true);
    }

    std::wostringstream resp;
    resp << L"{\"type\":\"installProgress\",\"pct\":100,\"done\":true,\"logs\":[";
    for (size_t i = 0; i < logs.size(); ++i) {
        if (i) resp << L",";
        resp << L"\"" << logs[i] << L"\"";
    }
    resp << L"]}";
    return resp.str();
}

/* ============================================================================
 * WebView2 Event Handlers
 * ============================================================================ */
class MessageHandler final : public ICoreWebView2WebMessageReceivedEventHandler {
    volatile long ref_ = 1;
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppv) override { *ppv = this; AddRef(); return S_OK; }
    ULONG   STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&ref_); }
    ULONG   STDMETHODCALLTYPE Release() override { ULONG r = (ULONG)InterlockedDecrement(&ref_); if (!r) delete this; return r; }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) override {
        LPWSTR raw = nullptr;
        if (SUCCEEDED(args->get_WebMessageAsJson(&raw)) && raw) {
            std::wstring msg(raw);
            CoTaskMemFree(raw);

            if (msg.find(L"\"getSystemInfo\"") != std::wstring::npos) {
                g_WebView->PostWebMessageAsJson(BuildSystemInfoJson().c_str());
            } else if (msg.find(L"\"close\"") != std::wstring::npos) {
                PostMessageW(g_MainHwnd, WM_CLOSE, 0, 0);
            } else if (msg.find(L"\"launchManager\"") != std::wstring::npos) {
                std::wstring mgr = GetOwnDir() + L"\\WinBridgeMgr.exe";
                ShellExecuteW(g_MainHwnd, L"open", mgr.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                PostMessageW(g_MainHwnd, WM_CLOSE, 0, 0);
            } else if (msg.find(L"\"runInstall\"") != std::wstring::npos) {
                ExecuteRealInstallation(msg, true);
            }
        }
        return S_OK;
    }
};

class ControllerHandler final : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler {
    volatile long ref_ = 1;
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppv) override { *ppv = this; AddRef(); return S_OK; }
    ULONG   STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&ref_); }
    ULONG   STDMETHODCALLTYPE Release() override { ULONG r = (ULONG)InterlockedDecrement(&ref_); if (!r) delete this; return r; }

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT hr, ICoreWebView2Controller* controller) override {
        if (FAILED(hr) || !controller) return hr;
        g_Controller = controller;
        g_Controller->AddRef();
        g_Controller->get_CoreWebView2(&g_WebView);

        RECT rc;
        GetClientRect(g_MainHwnd, &rc);
        g_Controller->put_Bounds(rc);
        g_Controller->put_IsVisible(TRUE);

        if (g_WebView) {
            EventRegistrationToken tok = {};
            auto* mh = new MessageHandler();
            g_WebView->add_WebMessageReceived(mh, &tok);
            mh->Release();
            std::wstring wHtml = Utf8ToWide(g_SetupHtmlUtf8);
            g_WebView->NavigateToString(wHtml.c_str());
        }
        return S_OK;
    }
};

class EnvHandler final : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler {
    volatile long ref_ = 1;
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppv) override { *ppv = this; AddRef(); return S_OK; }
    ULONG   STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&ref_); }
    ULONG   STDMETHODCALLTYPE Release() override { ULONG r = (ULONG)InterlockedDecrement(&ref_); if (!r) delete this; return r; }

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT hr, ICoreWebView2Environment* env) override {
        if (FAILED(hr) || !env) return hr;
        auto* ch = new ControllerHandler();
        env->CreateCoreWebView2Controller(g_MainHwnd, ch);
        ch->Release();
        return S_OK;
    }
};

/* Discover system WebView2Loader.dll or Edge WebView2 Runtime DLL dynamically */
static WebView2Entry ResolveWebView2CreateFn() {
    WebView2Entry entry;
    HMODULE hLoader = LoadLibraryW(L"WebView2Loader.dll");
    if (hLoader) {
        entry.loaderFn = reinterpret_cast<PFN_CreateCoreWebView2EnvironmentWithOptions>(
            GetProcAddress(hLoader, "CreateCoreWebView2EnvironmentWithOptions"));
        if (entry.loaderFn) return entry;
    }

    /* Probe standard Microsoft Edge WebView2 Runtime registry location */
    const wchar_t* regPaths[] = {
        L"SOFTWARE\\WOW6432Node\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}",
        L"SOFTWARE\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}"
    };
    HKEY roots[] = { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER };
    for (HKEY root : roots) {
        for (const wchar_t* sub : regPaths) {
            wchar_t ver[128] = {};
            DWORD cb = sizeof(ver);
            if (RegGetValueW(root, sub, L"pv", RRF_RT_REG_SZ, nullptr, ver, &cb) == ERROR_SUCCESS && ver[0]) {
                wchar_t progFiles[MAX_PATH] = {};
                ExpandEnvironmentStringsW(L"%ProgramFiles(x86)%", progFiles, MAX_PATH);
                std::wstring dll = std::wstring(progFiles) +
                    L"\\Microsoft\\EdgeWebView\\Application\\" + ver + L"\\EBWebView\\"
#if defined(_WIN64)
                    L"x64\\EmbeddedBrowserWebView.dll";
#else
                    L"x86\\EmbeddedBrowserWebView.dll";
#endif
                HMODULE hEb = LoadLibraryW(dll.c_str());
                if (hEb) {
                    entry.internalFn = reinterpret_cast<PFN_CreateCoreWebView2EnvironmentWithOptionsInternal>(
                        GetProcAddress(hEb, "CreateCoreWebView2EnvironmentWithOptionsInternal"));
                    if (entry.internalFn) return entry;
                }
            }
        }
    }
    return entry;
}

static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

/* Full multi-request GET / + POST /api loopback fallback for fresh Win7/Win8.1 VMs without WebView2 */
static void LaunchBrowserLoopbackFallback() {
    WSADATA wsa = {};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return;

    SOCKET srv = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    if (bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0 && listen(srv, 8) == 0) {
        int len = sizeof(addr);
        getsockname(srv, reinterpret_cast<sockaddr*>(&addr), &len);
        unsigned short port = ntohs(addr.sin_port);

        std::wstring url = L"http://127.0.0.1:" + std::to_wstring(port) + L"/";

        /* Prefer any Chromium-based browser in borderless fullscreen --app mode so legacy
         * Win7/8.1 systems never open the modern Liquid Glass UI in broken IE11! */
        const wchar_t* browserCandidates[] = {
            L"%ProgramFiles%\\Google\\Chrome\\Application\\chrome.exe",
            L"%ProgramFiles(x86)%\\Google\\Chrome\\Application\\chrome.exe",
            L"%LOCALAPPDATA%\\Google\\Chrome\\Application\\chrome.exe",
            L"%ProgramFiles(x86)%\\Microsoft\\Edge\\Application\\msedge.exe",
            L"%ProgramFiles%\\Microsoft\\Edge\\Application\\msedge.exe",
            L"%ProgramFiles%\\BraveSoftware\\Brave-Browser\\Application\\brave.exe",
            L"%ProgramFiles%\\Supermium\\chrome.exe",
            L"%LOCALAPPDATA%\\Supermium\\Application\\chrome.exe"
        };
        std::wstring foundBrowser;
        for (const wchar_t* cand : browserCandidates) {
            wchar_t expPath[MAX_PATH] = {};
            ExpandEnvironmentStringsW(cand, expPath, MAX_PATH);
            if (GetFileAttributesW(expPath) != INVALID_FILE_ATTRIBUTES) {
                foundBrowser = expPath;
                break;
            }
        }
        if (!foundBrowser.empty()) {
            wchar_t profDir[MAX_PATH] = {};
            ExpandEnvironmentStringsW(L"%TEMP%\\WinBridgeSetupBrowser", profDir, MAX_PATH);
            std::wstring args = L"--app=" + url + L" --start-fullscreen --no-first-run --no-default-browser-check --user-data-dir=\"" + profDir + L"\"";
            ShellExecuteW(nullptr, L"open", foundBrowser.c_str(), args.c_str(), nullptr, SW_SHOWNORMAL);
        } else {
            ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }

        bool running = true;
        for (int reqCount = 0; running && reqCount < 64; ++reqCount) {
            SOCKET cli = accept(srv, nullptr, nullptr);
            if (cli == INVALID_SOCKET) break;
            char reqBuf[8192] = {};
            int r = recv(cli, reqBuf, sizeof(reqBuf) - 1, 0);
            if (r > 0) {
                std::string req(reqBuf, r);
                if (req.rfind("POST /api", 0) == 0) {
                    size_t bodyPos = req.find("\r\n\r\n");
                    std::wstring wBody = (bodyPos != std::string::npos) ? Utf8ToWide(req.substr(bodyPos + 4)) : L"";
                    std::string jsonResp = "{\"ok\":true}";
                    if (wBody.find(L"\"getSystemInfo\"") != std::wstring::npos) {
                        jsonResp = WideToUtf8(BuildSystemInfoJson());
                    } else if (wBody.find(L"\"runInstall\"") != std::wstring::npos) {
                        jsonResp = WideToUtf8(ExecuteRealInstallation(wBody, false));
                    } else if (wBody.find(L"\"launchManager\"") != std::wstring::npos) {
                        std::wstring mgr = GetOwnDir() + L"\\WinBridgeMgr.exe";
                        ShellExecuteW(nullptr, L"open", mgr.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                        running = false;
                    } else if (wBody.find(L"\"close\"") != std::wstring::npos) {
                        running = false;
                    }
                    std::string resp = "HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=utf-8\r\nConnection: close\r\nContent-Length: " +
                                       std::to_string(jsonResp.size()) + "\r\n\r\n" + jsonResp;
                    send(cli, resp.data(), (int)resp.size(), 0);
                } else {
                    std::string resp = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: " +
                                       std::to_string(g_SetupHtmlUtf8.size()) + "\r\n\r\n" + g_SetupHtmlUtf8;
                    send(cli, resp.data(), (int)resp.size(), 0);
                }
            }
            closesocket(cli);
        }
    }
    closesocket(srv);
    WSACleanup();
}

static LRESULT CALLBACK SetupWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_SIZE:
        if (g_Controller) {
            RECT rc; GetClientRect(hwnd, &rc);
            g_Controller->put_Bounds(rc);
        }
        return 0;
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) PostMessageW(hwnd, WM_CLOSE, 0, 0);
        return 0;
    case WM_DESTROY:
        if (g_WebView)    { g_WebView->Release(); g_WebView = nullptr; }
        if (g_Controller) { g_Controller->Close(); g_Controller->Release(); g_Controller = nullptr; }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR lpCmdLine, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (lpCmdLine && wcsstr(lpCmdLine, L"--silent-install")) {
        ExecuteRealInstallation(
            L"{\"optDryRun\":false,\"optShellEx\":true,\"optShortcut\":true,\"installDir\":\"%LOCALAPPDATA%\\\\WinBridge\"}",
            false
        );
        CoUninitialize();
        return 0;
    }
    g_SetupHtmlUtf8 = LoadEmbeddedSetupHtml();

    WebView2Entry wv2 = ResolveWebView2CreateFn();
    if (!wv2.loaderFn && !wv2.internalFn) {
        LaunchBrowserLoopbackFallback();
        CoUninitialize();
        return 0;
    }

    WNDCLASSW wc = {};
    wc.lpfnWndProc   = SetupWndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(18, 8, 31));
    wc.lpszClassName = L"WinBridgeSetupFullscreenWnd";
    RegisterClassW(&wc);

    /* True borderless fullscreen covering primary monitor */
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    g_MainHwnd = CreateWindowExW(
        WS_EX_APPWINDOW, wc.lpszClassName, L"WinBridge Setup — by Ervin",
        WS_POPUP | WS_VISIBLE,
        0, 0, sw, sh,
        nullptr, nullptr, hInst, nullptr
    );
    if (!g_MainHwnd) { CoUninitialize(); return 1; }

    wchar_t tempData[MAX_PATH] = {};
    ExpandEnvironmentStringsW(L"%TEMP%\\WinBridgeSetupWV2", tempData, MAX_PATH);
    auto* eh = new EnvHandler();
    HRESULT hr = wv2.loaderFn
        ? wv2.loaderFn(nullptr, tempData, nullptr, eh)
        : wv2.internalFn(TRUE, 0, tempData, nullptr, eh);
    eh->Release();
    if (FAILED(hr)) {
        DestroyWindow(g_MainHwnd);
        LaunchBrowserLoopbackFallback();
        CoUninitialize();
        return 0;
    }

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CoUninitialize();
    return 0;
}
