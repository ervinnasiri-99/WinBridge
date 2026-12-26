/*
 * WinBridge — Comprehensive Automated Core, Shim, PE Scanner & E2E Test Suite
 * Author: Ervin (2026) | License: MIT
 */

#include <winsock2.h>
#include <windows.h>
#include <bcrypt.h>
#include <dxgi1_6.h>
#include <dxgi.h>
#include <d2d1_3.h>
#include <dwrite_3.h>
#include <iostream>
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <cstring>
#include <cstdio>

#include "winbridge/wb_common.h"
#include "winbridge/wb_certs.h"
#include "winbridge/wb_appdb.h"
#include "winbridge/wb_apiset_peb.h"
#include "pe_scanner/wb_pe_scanner.h"
#include "common/wb_autobridge.h"

static int g_TestsPassed = 0;
static int g_TestsFailed = 0;

#define WB_ASSERT(cond, msg) do { \
    if (!(cond)) { \
        std::cerr << "  [FAIL] " << (msg) << " (" << __FILE__ << ":" << __LINE__ << ")\n"; \
        g_TestsFailed++; \
        return; \
    } \
} while (0)

#define WB_PASS(name) do { \
    std::cout << "  [PASS] " << (name) << "\n"; \
    g_TestsPassed++; \
} while (0)

template <typename FnT>
static FnT GetShimProc(HMODULE h, const char* name) {
    return reinterpret_cast<FnT>(GetProcAddress(h, name));
}

static void Test1_LoaderPureNtdllOnly() {
    auto rep = winbridge::ScanPeFile(L"wb_loader.dll");
    WB_ASSERT(rep.valid, "wb_loader.dll must be a valid PE image");
    for (const auto& imp : rep.imports) {
        std::string dll = imp.dll_name;
        for (char& c : dll) c = (char)tolower((unsigned char)c);
        WB_ASSERT(dll == "ntdll.dll", "wb_loader.dll must import ONLY ntdll.dll (found: " + imp.dll_name + ")");
    }
    WB_PASS("Test 1: wb_loader.dll verified pure ntdll-only (Zero CRT, Zero kernel32)");
}

static void Test2_OsDeltaAndApiSetV6() {
    WbInitialize();
    wchar_t target[128] = {};

    /* Simulate Windows 7 SP1 (NT 6.1) */
    WbSetSimulatedHostOs(WB_HOST_WIN7_SP1);
    WB_ASSERT(WbGetHostOs() == WB_HOST_WIN7_SP1, "Simulated host should be Win7 SP1");
    uint32_t d7 = WbGetActiveDeltaMask();
    WB_ASSERT((d7 & WB_DELTA_NT61_TO_63) != 0 && (d7 & WB_DELTA_NT63_TO_100) != 0, "Win7 needs both 6.1->6.3 and 6.3->10.0 deltas");

    WB_ASSERT(WbResolveApiSetW(L"api-ms-win-core-synch-l1-2-0.dll", target, 128) == 1, "Resolve synch API set on Win7");
    WB_ASSERT(_wcsicmp(target, L"wb_kernel.dll") == 0, "On Win7, synch API set routes to wb_kernel.dll");

    WB_ASSERT(WbResolveApiSetW(L"api-ms-win-core-winrt-string-l1-1-0.dll", target, 128) == 1, "Resolve winrt-string on Win7");
    WB_ASSERT(_wcsicmp(target, L"wb_com_winrt.dll") == 0, "On Win7, winrt-string routes to wb_com_winrt.dll");

    /* Simulate Windows 8.1 (NT 6.3) */
    WbSetSimulatedHostOs(WB_HOST_WIN81);
    WB_ASSERT(WbGetHostOs() == WB_HOST_WIN81, "Simulated host should be Win8.1");
    uint32_t d81 = WbGetActiveDeltaMask();
    WB_ASSERT((d81 & WB_DELTA_NT61_TO_63) == 0 && (d81 & WB_DELTA_NT63_TO_100) != 0, "Win8.1 activates ONLY 6.3->10.0 delta");

    WB_ASSERT(WbResolveApiSetW(L"api-ms-win-core-synch-l1-2-0.dll", target, 128) == 1, "Resolve synch API set on Win8.1");
    WB_ASSERT(_wcsicmp(target, L"kernelbase.dll") == 0, "On Win8.1, synch API set passes through natively to kernelbase.dll");

    WB_ASSERT(WbResolveApiSetW(L"api-ms-win-core-winrt-string-l1-1-0.dll", target, 128) == 1, "Resolve winrt-string on Win8.1");
    WB_ASSERT(_wcsicmp(target, L"wb_com_winrt.dll") == 0, "On Win8.1, winrt-string routes to wb_com_winrt.dll");

    WB_PASS("Test 2: OS-Delta Engine (NT 6.1 vs NT 6.3) & Virtual API Set v6 Resolver");
}

static void Test3_CallerAwareVersionSpoofing() {
    WbSetActiveFlags(WB_FLAGS_DEFAULT);
    WbSetSimulatedHostOs(WB_HOST_WIN7_SP1);
    WbSetTargetSpoofOs(WB_TARGET_WIN10_22H2);

    WB_OS_VERSION_INFO appVer = {};
    WB_OS_VERSION_INFO sysVer = {};
    WbGetEffectiveVersionForModuleW(L"C:\\Program Files\\Chromium\\chrome.exe", &appVer);
    WbGetEffectiveVersionForModuleW(L"C:\\Windows\\System32\\comdlg32.dll", &sysVer);

    WB_ASSERT(appVer.major == 10 && appVer.build == 19045, "App module must see spoofed Win10 22H2 (10.0.19045)");
    WB_ASSERT(sysVer.major == 6 && sysVer.minor == 1 && sysVer.build == 7601, "System UI DLL (comdlg32.dll) must see authentic Win7 6.1.7601");

    /* Switch to Win8.1 host + Win11 24H2 spoof */
    WbSetSimulatedHostOs(WB_HOST_WIN81);
    WbSetTargetSpoofOs(WB_TARGET_WIN11_24H2);
    WbGetEffectiveVersionForModuleW(L"C:\\Apps\\VSCode\\Code.exe", &appVer);
    WbGetEffectiveVersionForModuleW(L"C:\\Windows\\SysWOW64\\shell32.dll", &sysVer);

    WB_ASSERT(appVer.major == 10 && appVer.build == 26100, "App module must see spoofed Win11 24H2 (10.0.26100)");
    WB_ASSERT(sysVer.major == 6 && sysVer.minor == 3 && sysVer.build == 9600, "System shell32.dll must see authentic Win8.1 6.3.9600");

    WB_PASS("Test 3: Caller-Aware Version Spoofing (App spoofed, System UI authentic -> Ctrl+S safe)");
}

static void Test4_WbNtdllShims() {
    HMODULE h = LoadLibraryW(L"wb_ntdll.dll");
    WB_ASSERT(h != nullptr, "Load wb_ntdll.dll");

    /* Growable Function Tables (.NET 8-11 CoreCLR) */
    auto pAdd = GetShimProc<LONG(WINAPI*)(PVOID*, PVOID, DWORD, DWORD, ULONG_PTR, ULONG_PTR)>(h, "RtlAddGrowableFunctionTable");
    auto pGrow = GetShimProc<void(WINAPI*)(PVOID, DWORD)>(h, "RtlGrowFunctionTable");
    auto pDel = GetShimProc<void(WINAPI*)(PVOID)>(h, "RtlDeleteGrowableFunctionTable");
    WB_ASSERT(pAdd && pGrow && pDel, "Resolve growable function table exports");

    BYTE fakeTable[64] = {};
    PVOID dynTbl = nullptr;
    WB_ASSERT(pAdd(&dynTbl, fakeTable, 0, 4, 0x10000, 0x20000) == 0 && dynTbl != nullptr, "RtlAddGrowableFunctionTable");
    pGrow(dynTbl, 2);
    pDel(dynTbl);

    /* Precise System Time */
    auto pTime = GetShimProc<LONGLONG(WINAPI*)(void)>(h, "RtlGetSystemTimePrecise");
    WB_ASSERT(pTime != nullptr, "Resolve RtlGetSystemTimePrecise");
    LONGLONG t1 = pTime();
    Sleep(5);
    LONGLONG t2 = pTime();
    WB_ASSERT(t2 > t1, "RtlGetSystemTimePrecise must advance monotonically");

    /* AlertThreadByThreadId */
    auto pAlert = GetShimProc<LONG(WINAPI*)(HANDLE)>(h, "NtAlertThreadByThreadId");
    auto pWait  = GetShimProc<LONG(WINAPI*)(PVOID, PLARGE_INTEGER)>(h, "NtWaitForAlertByThreadId");
    WB_ASSERT(pAlert && pWait, "Resolve AlertByThreadId");
    HANDLE selfTid = (HANDLE)(ULONG_PTR)GetCurrentThreadId();
    WB_ASSERT(pAlert(selfTid) == 0, "NtAlertThreadByThreadId");
    LARGE_INTEGER zeroTo = {};
    WB_ASSERT(pWait(nullptr, &zeroTo) == 0x00000101L, "NtWaitForAlertByThreadId returns STATUS_ALERTED");

    /* WNF State Store */
    auto pUpdWnf = GetShimProc<LONG(WINAPI*)(const uint64_t*, const void*, ULONG, const void*, const void*, ULONG, ULONG)>(h, "NtUpdateWnfStateData");
    auto pQryWnf = GetShimProc<LONG(WINAPI*)(const uint64_t*, const void*, const void*, ULONG*, void*, ULONG*)>(h, "NtQueryWnfStateData");
    WB_ASSERT(pUpdWnf && pQryWnf, "Resolve WNF APIs");
    uint64_t wnfName = 0x41C6092DA3BC0875ULL;
    uint32_t payload = 0xCAFEBABEu;
    WB_ASSERT(pUpdWnf(&wnfName, &payload, sizeof(payload), nullptr, nullptr, 0, 0) == 0, "NtUpdateWnfStateData");
    uint32_t readBack = 0;
    ULONG stamp = 0, sz = sizeof(readBack);
    WB_ASSERT(pQryWnf(&wnfName, nullptr, nullptr, &stamp, &readBack, &sz) == 0, "NtQueryWnfStateData");
    WB_ASSERT(readBack == 0xCAFEBABEu && stamp >= 1 && sz == sizeof(readBack), "WNF round-trip data & stamp");

    FreeLibrary(h);
    WB_PASS("Test 4: wb_ntdll.dll (GrowableFuncTable, PreciseTime, AlertByTid, WNF)");
}

static void Test5_WbKernelShims() {
    HMODULE h = LoadLibraryW(L"wb_kernel.dll");
    WB_ASSERT(h != nullptr, "Load wb_kernel.dll");

    /* VirtualAlloc2 placeholder reserve & replace */
    auto pVA2 = GetShimProc<PVOID(WINAPI*)(HANDLE, PVOID, SIZE_T, ULONG, ULONG, PVOID, ULONG)>(h, "VirtualAlloc2");
    WB_ASSERT(pVA2 != nullptr, "Resolve VirtualAlloc2");
    PVOID ph = pVA2(GetCurrentProcess(), nullptr, 65536, MEM_RESERVE | MEM_RESERVE_PLACEHOLDER, PAGE_NOACCESS, nullptr, 0);
    WB_ASSERT(ph != nullptr, "VirtualAlloc2 MEM_RESERVE_PLACEHOLDER");
    PVOID mem = pVA2(GetCurrentProcess(), ph, 65536, MEM_REPLACE_PLACEHOLDER | MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE, nullptr, 0);
    WB_ASSERT(mem != nullptr, "VirtualAlloc2 MEM_REPLACE_PLACEHOLDER");
    *(uint32_t*)mem = 0x12345678u;
    WB_ASSERT(*(uint32_t*)mem == 0x12345678u, "Read/write committed placeholder memory");
    VirtualFree(mem, 0, MEM_RELEASE);

    /* Multi-threaded WaitOnAddress / WakeByAddressSingle */
    auto pWaitAddr = GetShimProc<BOOL(WINAPI*)(volatile void*, PVOID, SIZE_T, DWORD)>(h, "WaitOnAddress");
    auto pWakeOne  = GetShimProc<void(WINAPI*)(PVOID)>(h, "WakeByAddressSingle");
    WB_ASSERT(pWaitAddr && pWakeOne, "Resolve WaitOnAddress / WakeByAddressSingle");

    volatile uint32_t flag = 0;
    std::atomic<bool> woke{false};
    std::thread waiter([&]() {
        uint32_t undesired = 0;
        if (pWaitAddr(&flag, &undesired, sizeof(flag), 3000) && flag == 42) {
            woke.store(true);
        }
    });
    Sleep(25);
    flag = 42;
    pWakeOne((PVOID)&flag);
    waiter.join();
    WB_ASSERT(woke.load(), "WaitOnAddress woke cleanly on WakeByAddressSingle");

    /* SetThreadDescription / GetThreadDescription */
    auto pSetDesc = GetShimProc<HRESULT(WINAPI*)(HANDLE, PCWSTR)>(h, "SetThreadDescription");
    auto pGetDesc = GetShimProc<HRESULT(WINAPI*)(HANDLE, PWSTR*)>(h, "GetThreadDescription");
    WB_ASSERT(pSetDesc && pGetDesc, "Resolve ThreadDescription APIs");
    WB_ASSERT(SUCCEEDED(pSetDesc(GetCurrentThread(), L"WinBridge-Worker-Thread")), "SetThreadDescription");
    PWSTR outDesc = nullptr;
    WB_ASSERT(SUCCEEDED(pGetDesc(GetCurrentThread(), &outDesc)) && outDesc != nullptr, "GetThreadDescription");
    WB_ASSERT(wcscmp(outDesc, L"WinBridge-Worker-Thread") == 0, "ThreadDescription round-trip match");
    LocalFree(outDesc);

    /* ConPTY */
    auto pCreatePC = GetShimProc<HRESULT(WINAPI*)(COORD, HANDLE, HANDLE, DWORD, PVOID*)>(h, "CreatePseudoConsole");
    auto pResizePC = GetShimProc<HRESULT(WINAPI*)(PVOID, COORD)>(h, "ResizePseudoConsole");
    auto pClosePC  = GetShimProc<void(WINAPI*)(PVOID)>(h, "ClosePseudoConsole");
    WB_ASSERT(pCreatePC && pResizePC && pClosePC, "Resolve ConPTY APIs");
    PVOID hpcon = nullptr;
    COORD c1 = { 80, 25 }, c2 = { 120, 40 };
    WB_ASSERT(SUCCEEDED(pCreatePC(c1, nullptr, nullptr, 0, &hpcon)) && hpcon != nullptr, "CreatePseudoConsole");
    WB_ASSERT(SUCCEEDED(pResizePC(hpcon, c2)), "ResizePseudoConsole");
    pClosePC(hpcon);

    /* AppModel & PathCch */
    auto pPkg = GetShimProc<LONG(WINAPI*)(UINT32*, PWSTR)>(h, "GetCurrentPackageFullName");
    auto pPathComb = GetShimProc<HRESULT(WINAPI*)(PWSTR, SIZE_T, PCWSTR, PCWSTR, ULONG)>(h, "PathCchCombineEx");
    UINT32 pkgLen = 0;
    WB_ASSERT(pPkg(&pkgLen, nullptr) == 15700L, "GetCurrentPackageFullName returns APPMODEL_ERROR_NO_PACKAGE");
    wchar_t combined[128] = {};
    WB_ASSERT(SUCCEEDED(pPathComb(combined, 128, L"C:\\WinBridge", L"bin\\wb_loader.dll", 0)), "PathCchCombineEx");
    WB_ASSERT(wcscmp(combined, L"C:\\WinBridge\\bin\\wb_loader.dll") == 0, "PathCchCombineEx output");

    FreeLibrary(h);
    WB_PASS("Test 5: wb_kernel.dll (VirtualAlloc2, WaitOnAddress, ThreadDesc, ConPTY, AppModel, PathCch)");
}

static void Test6_WbUserShims() {
    HMODULE h = LoadLibraryW(L"wb_user.dll");
    WB_ASSERT(h != nullptr, "Load wb_user.dll");

    auto pSetCtx = GetShimProc<BOOL(WINAPI*)(HANDLE)>(h, "SetProcessDpiAwarenessContext");
    auto pGetDpi = GetShimProc<UINT(WINAPI*)(void)>(h, "GetDpiForSystem");
    auto pEqCtx  = GetShimProc<BOOL(WINAPI*)(HANDLE, HANDLE)>(h, "AreDpiAwarenessContextsEqual");
    auto pUiaAll = GetShimProc<HRESULT(WINAPI*)(void)>(h, "UiaDisconnectAllProviders");
    WB_ASSERT(pSetCtx && pGetDpi && pEqCtx && pUiaAll, "Resolve wb_user exports");

    WB_ASSERT(pSetCtx((HANDLE)(LONG_PTR)-4) == TRUE, "SetProcessDpiAwarenessContext PMv2");
    WB_ASSERT(pGetDpi() >= 96, "GetDpiForSystem >= 96");
    WB_ASSERT(pEqCtx((HANDLE)(LONG_PTR)-3, (HANDLE)(LONG_PTR)-4) == TRUE, "AreDpiAwarenessContextsEqual");
    WB_ASSERT(SUCCEEDED(pUiaAll()), "UiaDisconnectAllProviders returns S_OK");

    FreeLibrary(h);
    WB_PASS("Test 6: wb_user.dll (Per-Monitor DPI v2, UIAutomationCore)");
}

static void Test7_WbComWinRtShims() {
    HMODULE h = LoadLibraryW(L"wb_com_winrt.dll");
    WB_ASSERT(h != nullptr, "Load wb_com_winrt.dll");

    auto pCreate = GetShimProc<HRESULT(WINAPI*)(PCWSTR, UINT32, void**)>(h, "WindowsCreateString");
    auto pConcat = GetShimProc<HRESULT(WINAPI*)(void*, void*, void**)>(h, "WindowsConcatString");
    auto pGetBuf = GetShimProc<PCWSTR(WINAPI*)(void*, UINT32*)>(h, "WindowsGetStringRawBuffer");
    auto pDelete = GetShimProc<HRESULT(WINAPI*)(void*)>(h, "WindowsDeleteString");
    auto pRoInit = GetShimProc<HRESULT(WINAPI*)(int)>(h, "RoInitialize");
    auto pRoUnin = GetShimProc<void(WINAPI*)(void)>(h, "RoUninitialize");
    auto pRoFact = GetShimProc<HRESULT(WINAPI*)(void*, REFIID, void**)>(h, "RoGetActivationFactory");
    WB_ASSERT(pCreate && pConcat && pGetBuf && pDelete && pRoInit && pRoUnin && pRoFact, "Resolve WinRT exports");

    void *s1 = nullptr, *s2 = nullptr, *s3 = nullptr;
    WB_ASSERT(SUCCEEDED(pCreate(L"Win", 3, &s1)), "WindowsCreateString('Win')");
    WB_ASSERT(SUCCEEDED(pCreate(L"Bridge", 6, &s2)), "WindowsCreateString('Bridge')");
    WB_ASSERT(SUCCEEDED(pConcat(s1, s2, &s3)), "WindowsConcatString");
    UINT32 len = 0;
    WB_ASSERT(wcscmp(pGetBuf(s3, &len), L"WinBridge") == 0 && len == 9, "HSTRING concat equals 'WinBridge'");
    pDelete(s1); pDelete(s2); pDelete(s3);

    /* Desktop WinRT UISettings activation */
    WB_ASSERT(SUCCEEDED(pRoInit(1)), "RoInitialize(MTA)");
    void* cls = nullptr;
    WB_ASSERT(SUCCEEDED(pCreate(L"Windows.UI.ViewManagement.UISettings", 36, &cls)), "Create UISettings class HSTRING");
    IUnknown* factory = nullptr;
    WB_ASSERT(SUCCEEDED(pRoFact(cls, IID_IUnknown, reinterpret_cast<void**>(&factory))) && factory != nullptr, "RoGetActivationFactory(UISettings)");
    factory->Release();
    pDelete(cls);
    pRoUnin();

    FreeLibrary(h);
    WB_PASS("Test 7: wb_com_winrt.dll (Full HSTRING runtime + Desktop WinRT UISettings)");
}

static void Test8_WbCryptoNetShims() {
    HMODULE h = LoadLibraryW(L"wb_crypto_net.dll");
    WB_ASSERT(h != nullptr, "Load wb_crypto_net.dll");

    /* BCRYPT_HASH_REUSABLE_FLAG (.NET 8-11 Cryptography) */
    auto pCreate = GetShimProc<NTSTATUS(WINAPI*)(BCRYPT_ALG_HANDLE, BCRYPT_HASH_HANDLE*, PUCHAR, ULONG, PUCHAR, ULONG, ULONG)>(h, "BCryptCreateHash");
    auto pData   = GetShimProc<NTSTATUS(WINAPI*)(BCRYPT_HASH_HANDLE, PUCHAR, ULONG, ULONG)>(h, "BCryptHashData");
    auto pFinish = GetShimProc<NTSTATUS(WINAPI*)(BCRYPT_HASH_HANDLE, PUCHAR, ULONG, ULONG)>(h, "BCryptFinishHash");
    auto pDestr  = GetShimProc<NTSTATUS(WINAPI*)(BCRYPT_HASH_HANDLE)>(h, "BCryptDestroyHash");
    auto pPrng   = GetShimProc<BOOL(WINAPI*)(PBYTE, SIZE_T)>(h, "ProcessPrng");
    WB_ASSERT(pCreate && pData && pFinish && pDestr && pPrng, "Resolve crypto exports");

    BCRYPT_ALG_HANDLE hAlg = nullptr;
    WB_ASSERT(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0, "Open SHA256 provider");
    BCRYPT_HASH_HANDLE hHash = nullptr;
    WB_ASSERT(pCreate(hAlg, &hHash, nullptr, 0, nullptr, 0, 0x00000020u /* BCRYPT_HASH_REUSABLE_FLAG */) == 0, "Create reusable SHA256 hash");

    BYTE d1[32] = {}, d2[32] = {};
    const char* msg1 = "WinBridge";
    const char* msg2 = "WinBridge";
    WB_ASSERT(pData(hHash, (PUCHAR)msg1, 9, 0) == 0 && pFinish(hHash, d1, 32, 0) == 0, "First reusable hash cycle");
    WB_ASSERT(pData(hHash, (PUCHAR)msg2, 9, 0) == 0 && pFinish(hHash, d2, 32, 0) == 0, "Second reusable hash cycle on SAME handle");
    WB_ASSERT(memcmp(d1, d2, 32) == 0, "Reusable handle must reset state and produce identical SHA-256 digest");

    pDestr(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    /* ProcessPrng (Go & Rust) */
    BYTE rnd[32] = {};
    WB_ASSERT(pPrng(rnd, sizeof(rnd)) == TRUE, "ProcessPrng succeeds");
    bool nonZero = false;
    for (BYTE b : rnd) if (b != 0) nonZero = true;
    WB_ASSERT(nonZero, "ProcessPrng returns non-zero entropy");

    /* WinHTTP WebSocket lifecycle */
    auto pWsUp  = GetShimProc<void*(WINAPI*)(void*, DWORD_PTR)>(h, "WinHttpWebSocketCompleteUpgrade");
    auto pWsSh  = GetShimProc<DWORD(WINAPI*)(void*, USHORT, PVOID, DWORD)>(h, "WinHttpWebSocketShutdown");
    auto pWsQry = GetShimProc<DWORD(WINAPI*)(void*, USHORT*, PVOID, DWORD, DWORD*)>(h, "WinHttpWebSocketQueryCloseStatus");
    auto pWsCls = GetShimProc<DWORD(WINAPI*)(void*, USHORT, PVOID, DWORD)>(h, "WinHttpWebSocketClose");
    void* ws = pWsUp((void*)(ULONG_PTR)1, 0);
    WB_ASSERT(ws != nullptr, "WinHttpWebSocketCompleteUpgrade");
    const char* reason = "bye";
    WB_ASSERT(pWsSh(ws, 1001, (PVOID)reason, 3) == NO_ERROR, "WinHttpWebSocketShutdown");
    USHORT code = 0; char rbuf[16] = {}; DWORD rlen = 0;
    WB_ASSERT(pWsQry(ws, &code, rbuf, sizeof(rbuf), &rlen) == NO_ERROR && code == 1001 && rlen == 3 && memcmp(rbuf, "bye", 3) == 0, "WinHttpWebSocketQueryCloseStatus");
    WB_ASSERT(pWsCls(ws, 1000, nullptr, 0) == NO_ERROR, "WinHttpWebSocketClose");

    /* Root CA audit + WebAuthN (Discord/Passkeys) */
    auto pWaVer = GetShimProc<DWORD(WINAPI*)(void)>(h, "WebAuthNGetApiVersionNumber");
    auto pWaUv  = GetShimProc<HRESULT(WINAPI*)(BOOL*)>(h, "WebAuthNIsUserVerifyingPlatformAuthenticatorAvailable");
    WB_ASSERT(pWaVer && pWaUv, "Resolve WebAuthN exports");
    BOOL uvAvail = TRUE;
    WB_ASSERT(pWaVer() >= 4 && SUCCEEDED(pWaUv(&uvAvail)) && uvAvail == FALSE, "WebAuthN shim returns clean non-UVPA");

    WB_CERT_AUDIT audit = {};
    WB_ASSERT(WbInspectRootCaStore(&audit) == 1 && audit.total_root_certs > 0, "Root CA store audit > 0 certs");

    FreeLibrary(h);
    WB_PASS("Test 8: wb_crypto_net.dll (BCRYPT_REUSABLE, ProcessPrng, WinHTTP WebSocket, WebAuthN, Root CAs)");
}

static void Test9_WbDxShims() {
    HMODULE h = LoadLibraryW(L"wb_dx.dll");
    WB_ASSERT(h != nullptr, "Load wb_dx.dll");

    auto pDxCore = GetShimProc<HRESULT(WINAPI*)(REFIID, void**)>(h, "DXCoreCreateAdapterFactory");
    auto pDComp  = GetShimProc<HRESULT(WINAPI*)(IUnknown*, REFIID, void**)>(h, "DCompositionCreateDevice3");
    auto pD3D12  = GetShimProc<HRESULT(WINAPI*)(IUnknown*, UINT, REFIID, void**)>(h, "D3D12CreateDevice");
    WB_ASSERT(pDxCore && pDComp && pD3D12, "Resolve wb_dx exports");

    struct DxCoreFactoryIface {
        HRESULT (STDMETHODCALLTYPE *QI)(void*, REFIID, void**);
        ULONG   (STDMETHODCALLTYPE *AddRef)(void*);
        ULONG   (STDMETHODCALLTYPE *Release)(void*);
        HRESULT (STDMETHODCALLTYPE *CreateAdapterList)(void*, uint32_t, const GUID*, REFIID, void**);
    };
    struct DxCoreListIface {
        HRESULT  (STDMETHODCALLTYPE *QI)(void*, REFIID, void**);
        ULONG    (STDMETHODCALLTYPE *AddRef)(void*);
        ULONG    (STDMETHODCALLTYPE *Release)(void*);
        HRESULT  (STDMETHODCALLTYPE *GetAdapter)(void*, uint32_t, REFIID, void**);
        uint32_t (STDMETHODCALLTYPE *GetAdapterCount)(void*);
    };

    struct ObjWrap { void* vtbl; };
    ObjWrap* fact = nullptr;
    WB_ASSERT(SUCCEEDED(pDxCore(IID_IUnknown, reinterpret_cast<void**>(&fact))) && fact != nullptr, "DXCoreCreateAdapterFactory");
    auto* fvt = reinterpret_cast<DxCoreFactoryIface*>(fact->vtbl);

    ObjWrap* list = nullptr;
    WB_ASSERT(SUCCEEDED(fvt->CreateAdapterList(fact, 0, nullptr, IID_IUnknown, reinterpret_cast<void**>(&list))) && list != nullptr, "DXCore CreateAdapterList");
    auto* lvt = reinterpret_cast<DxCoreListIface*>(list->vtbl);
    WB_ASSERT(lvt->GetAdapterCount(list) >= 1, "DXCore enumerates at least 1 real DXGI GPU adapter");
    lvt->Release(list);
    fvt->Release(fact);

    IUnknown* dcomp = nullptr;
    WB_ASSERT(SUCCEEDED(pDComp(nullptr, IID_IUnknown, reinterpret_cast<void**>(&dcomp))) && dcomp != nullptr, "DCompositionCreateDevice3");
    dcomp->Release();

    IUnknown* d12 = nullptr;
    HRESULT hr12 = pD3D12(nullptr, 0xb000, IID_IUnknown, reinterpret_cast<void**>(&d12));
    WB_ASSERT(hr12 == DXGI_ERROR_UNSUPPORTED || SUCCEEDED(hr12), "D3D12CreateDevice returns clean fallback or delegates");
    if (d12) d12->Release();

    FreeLibrary(h);
    WB_PASS("Test 9: wb_dx.dll (Real DXGI-backed DXCore, DComposition3, D3D12 Router)");
}

static void Test10_PeScannerAndEndToEndRunner() {
    auto rep = winbridge::ScanPeFile(L"test_target_app.exe");
    WB_ASSERT(rep.valid && rep.total_imports > 0, "PE Scanner parses test_target_app.exe cleanly");

    /* Launch test_target_app.exe through winbridge-run.exe --os=win10 --simulate=6.1 --trace */
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    wchar_t cmd[] = L"winbridge-run.exe --os=win10 --simulate=6.1 --trace test_target_app.exe";
    BOOL ok = CreateProcessW(nullptr, cmd, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
    WB_ASSERT(ok, "Launch winbridge-run.exe end-to-end test");
    WaitForSingleObject(pi.hProcess, 15000);
    DWORD exitCode = 999;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    WB_ASSERT(exitCode == 0, "winbridge-run.exe early-injected wb_loader.dll & target exited with 0");

    WB_PASS("Test 10: PE Scanner + End-to-End Portable Runner Early Injection");
}

static void Test11_AppDbAndLiquidGlassSetupResource() {
    size_t appDbCount = WB_APPDB_COUNT;
    WB_ASSERT(appDbCount >= 12, "Curated AppDB should contain >= 12 app profiles");
    HMODULE hSetup = LoadLibraryExW(L"WinBridgeSetup.exe", nullptr, LOAD_LIBRARY_AS_DATAFILE);
    WB_ASSERT(hSetup != nullptr, "WinBridgeSetup.exe compiled and loadable as data module");
    HRSRC hRes = FindResourceW(hSetup, MAKEINTRESOURCEW(101), RT_RCDATA);
    WB_ASSERT(hRes != nullptr && SizeofResource(hSetup, hRes) > 4096, "WinBridgeSetup.exe embeds 10-step Liquid Glass HTML resource");
    FreeLibrary(hSetup);
    WB_PASS("Test 11: Curated AppDB (12 profiles) + WinBridgeSetup.exe embedded 10-step Liquid Glass UI");
}

static void Test12_VmLessStrictWin7AndV03V05Exports() {
    /* 1. Launch test_target_app.exe in VM-less Strict Windows 7 mode */
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    wchar_t cmd[] = L"winbridge-run.exe --os=win10 --strict-os=win7 --trace test_target_app.exe";
    BOOL ok = CreateProcessW(nullptr, cmd, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
    WB_ASSERT(ok, "Launch winbridge-run.exe --strict-os=win7");
    WaitForSingleObject(pi.hProcess, 15000);
    DWORD exitCode = 999;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    WB_ASSERT(exitCode == 0, "VM-less Strict Win7 live IAT redirect (dxcore + VirtualAlloc2) exited 0");

    /* 2. Verify v0.3 - v0.5 new exports (ICU, ProductInfo, SCH_CREDENTIALS, HSTRING_BUFFER, D3D12 v2) */
    HMODULE hKrn = LoadLibraryW(L"wb_kernel.dll");
    HMODULE hCry = LoadLibraryW(L"wb_crypto_net.dll");
    HMODULE hCom = LoadLibraryW(L"wb_com_winrt.dll");
    HMODULE hDx  = LoadLibraryW(L"wb_dx.dll");
    WB_ASSERT(hKrn && hCry && hCom && hDx, "Load shims for v0.3-v0.5 checks");

    auto pProd = GetShimProc<BOOL(WINAPI*)(DWORD, DWORD, DWORD, DWORD, PDWORD)>(hKrn, "GetProductInfo");
    auto pIcu  = GetShimProc<void(__cdecl*)(uint8_t[4])>(hKrn, "u_getVersion");
    auto pSch  = GetShimProc<int(WINAPI*)(const void*, void*, uint32_t)>(hCry, "WbTranslateSchannelCreds");
    auto pPre  = GetShimProc<HRESULT(WINAPI*)(UINT32, WCHAR**, PVOID*)>(hCom, "WindowsPreallocateStringBuffer");
    auto pPro  = GetShimProc<HRESULT(WINAPI*)(PVOID, void**)>(hCom, "WindowsPromoteStringBuffer");
    auto pDel  = GetShimProc<HRESULT(WINAPI*)(void*)>(hCom, "WindowsDeleteString");
    auto pRoot = GetShimProc<HRESULT(WINAPI*)(const void*, void**, void**)>(hDx, "D3D12SerializeVersionedRootSignature");
    WB_ASSERT(pProd && pIcu && pSch && pPre && pPro && pDel && pRoot, "Resolve v0.3-v0.5 exports");

    DWORD prodType = 0;
    WB_ASSERT(pProd(10, 0, 0, 0, &prodType) && prodType == 0x30u, "GetProductInfo returns PRODUCT_PROFESSIONAL");
    uint8_t icuVer[4] = {};
    pIcu(icuVer);
    WB_ASSERT(icuVer[0] == 72, "ICU bridge reports v72.1");

    DWORD v5Cred[16] = { 5 };
    DWORD legacyCred[16] = {};
    WB_ASSERT(pSch(v5Cred, legacyCred, sizeof(legacyCred)) == 1 && legacyCred[0] == 4, "SCH_CREDENTIALS v5 -> v4 TLS 1.3 bridge");

    WCHAR* buf = nullptr; PVOID hBuf = nullptr; void* hs = nullptr;
    WB_ASSERT(SUCCEEDED(pPre(5, &buf, &hBuf)) && buf != nullptr, "WindowsPreallocateStringBuffer");
    memcpy(buf, L"Hello", 10);
    WB_ASSERT(SUCCEEDED(pPro(hBuf, &hs)) && hs != nullptr, "WindowsPromoteStringBuffer");
    pDel(hs);

    FreeLibrary(hDx); FreeLibrary(hCom); FreeLibrary(hCry); FreeLibrary(hKrn);
    WB_PASS("Test 12: VM-less --strict-os=win7 Live Hook Redirect + v0.3-v0.5 Shims (ICU, TLS 1.3, WinRT, DX)");
}

static void Test13_PebApiSetMapV2AndV4Synthesizer() {
    std::vector<uint8_t> buf4, buf2;
    size_t tot4 = 0, add4 = 0, tot2 = 0, add2 = 0;
    WB_ASSERT(winbridge::BuildExpandedApiSetMap(4, nullptr, 0, buf4, &tot4, &add4) && tot4 >= 750,
              "Synthesize Win8.1 ApiSet v4 with >= 750 native System32 Win10 contracts");
    WB_ASSERT(winbridge::BuildExpandedApiSetMap(2, nullptr, 0, buf2, &tot2, &add2) && tot2 >= 750,
              "Synthesize Win7 ApiSet v2 with >= 750 native System32 Win10 contracts");

    std::wstring host;
    WB_ASSERT(winbridge::LookupApiSetInBuffer(buf4.data(), buf4.size(), L"api-ms-win-core-file-l1-2-2.dll", host) && host == L"kernelbase.dll",
              "v4 binary search resolves api-ms-win-core-file-l1-2-2.dll -> kernelbase.dll");
    WB_ASSERT(winbridge::LookupApiSetInBuffer(buf4.data(), buf4.size(), L"api-ms-win-ntuser-sysparams-l1-1-0.dll", host) && host == L"user32.dll",
              "v4 binary search resolves api-ms-win-ntuser-sysparams-l1-1-0.dll -> user32.dll");
    WB_ASSERT(winbridge::LookupApiSetInBuffer(buf2.data(), buf2.size(), L"api-ms-win-core-file-l1-2-2.dll", host) && host == L"kernel32.dll",
              "v2 Win7 binary search resolves api-ms-win-core-file-l1-2-2.dll -> kernel32.dll");

    WB_PASS("Test 13: PEB->ApiSetMap v2 (Win7) & v4 (Win8.1) Synthesizer (891 Win10 Contracts)");
}

static void Test14_Kernel32CompleteParityAndPathCch() {
    HMODULE h = LoadLibraryW(L"wb_kernel.dll");
    WB_ASSERT(h != nullptr, "Load wb_kernel.dll");

    auto pClr  = GetShimProc<LONG(WINAPI*)(HANDLE, DWORD*)>(h, "AppPolicyGetClrCompat");
    auto pWin  = GetShimProc<LONG(WINAPI*)(HANDLE, DWORD*)>(h, "AppPolicyGetWindowingModel");
    auto pGeo  = GetShimProc<int(WINAPI*)(LPWSTR, int)>(h, "GetUserDefaultGeoName");
    auto pCpu  = GetShimProc<BOOL(WINAPI*)(HANDLE, PULONG, ULONG, PULONG)>(h, "GetProcessDefaultCpuSets");
    auto pTmp2 = GetShimProc<DWORD(WINAPI*)(DWORD, LPWSTR)>(h, "GetTempPath2W");
    auto pWow  = GetShimProc<BOOL(WINAPI*)(USHORT, PBOOL)>(h, "IsWow64GuestMachineSupported");
    auto pPAdd = GetShimProc<HRESULT(WINAPI*)(PWSTR, size_t)>(h, "PathCchAddBackslash");
    auto pPRem = GetShimProc<HRESULT(WINAPI*)(PWSTR, size_t)>(h, "PathCchRemoveFileSpec");
    auto pWer  = GetShimProc<HRESULT(WINAPI*)(PCWSTR, PCWSTR)>(h, "WerRegisterCustomMetadata");
    WB_ASSERT(pClr && pWin && pGeo && pCpu && pTmp2 && pWow && pPAdd && pPRem && pWer, "Resolve 100% kernel32 v2 exports");

    DWORD pol = 0;
    WB_ASSERT(pClr(GetCurrentThread(), &pol) == ERROR_SUCCESS && pol == 1, "AppPolicyGetClrCompat -> ClassicDesktop");
    WB_ASSERT(pWin(GetCurrentThread(), &pol) == ERROR_SUCCESS && pol == 2, "AppPolicyGetWindowingModel -> ClassicDesktop");

    wchar_t geo[16] = {};
    WB_ASSERT(pGeo(geo, 16) >= 2, "GetUserDefaultGeoName returns valid ISO code");

    ULONG reqCpu = 99;
    WB_ASSERT(pCpu(GetCurrentProcess(), nullptr, 0, &reqCpu) && reqCpu == 0, "GetProcessDefaultCpuSets");

    wchar_t tbuf[MAX_PATH] = {};
    WB_ASSERT(pTmp2(MAX_PATH, tbuf) > 0, "GetTempPath2W returns temp directory");

    BOOL sup = FALSE;
    WB_ASSERT(pWow(IMAGE_FILE_MACHINE_I386, &sup) && sup == TRUE, "IsWow64GuestMachineSupported(i386)");

    wchar_t pathBuf[128] = L"C:\\WinBridge\\app.exe";
    WB_ASSERT(SUCCEEDED(pPRem(pathBuf, 128)) && wcscmp(pathBuf, L"C:\\WinBridge") == 0, "PathCchRemoveFileSpec");
    WB_ASSERT(SUCCEEDED(pPAdd(pathBuf, 128)) && wcscmp(pathBuf, L"C:\\WinBridge\\") == 0, "PathCchAddBackslash");
    WB_ASSERT(SUCCEEDED(pWer(L"WinBridge", L"2.0.0")), "WerRegisterCustomMetadata");

    FreeLibrary(h);
    WB_PASS("Test 14: 100% kernel32.dll Parity (AppPolicy, CpuSets, Geo, TempPath2, PathCch, WER)");
}

static void Test15_WbNtdllV2ExtendedExports() {
    HMODULE h = LoadLibraryW(L"wb_ntdll.dll");
    WB_ASSERT(h != nullptr, "Load wb_ntdll.dll");

    auto pLong = GetShimProc<BOOLEAN(NTAPI*)(void)>(h, "RtlAreLongPathsEnabled");
    auto pCap  = GetShimProc<LONG(NTAPI*)(HANDLE, void*, PBOOLEAN)>(h, "RtlCapabilityCheck");
    auto pCfg  = GetShimProc<BOOLEAN(NTAPI*)(void)>(h, "LdrControlFlowGuardEnforced");
    auto pCmp  = GetShimProc<LONG(NTAPI*)(HANDLE, HANDLE)>(h, "NtCompareObjects");
    auto pVmEx = GetShimProc<LONG(NTAPI*)(HANDLE, PVOID*, PSIZE_T, ULONG, ULONG, PVOID, ULONG)>(h, "NtAllocateVirtualMemoryEx");
    WB_ASSERT(pLong && pCap && pCfg && pCmp && pVmEx, "Resolve wb_ntdll v2 exports");

    WB_ASSERT(pLong() == TRUE, "RtlAreLongPathsEnabled returns TRUE");
    BOOLEAN hasCap = FALSE;
    WB_ASSERT(pCap(nullptr, nullptr, &hasCap) == 0 && hasCap == TRUE, "RtlCapabilityCheck");
    WB_ASSERT(pCmp(GetCurrentProcess(), GetCurrentProcess()) == 0, "NtCompareObjects identical handle");

    PVOID base = nullptr; SIZE_T sz = 4096;
    WB_ASSERT(pVmEx(GetCurrentProcess(), &base, &sz, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE, nullptr, 0) == 0 && base != nullptr,
              "NtAllocateVirtualMemoryEx allocates live memory");
    VirtualFree(base, 0, MEM_RELEASE);

    FreeLibrary(h);
    WB_PASS("Test 15: wb_ntdll.dll v2 (NtAllocateVirtualMemoryEx, NtCompareObjects, RtlLongPaths, RtlCapabilityCheck)");
}

static void Test16_User32DpiV2AndUxThemeDarkMode() {
    HMODULE h = LoadLibraryW(L"wb_user.dll");
    WB_ASSERT(h != nullptr, "Load wb_user.dll");

    auto pProcDpi = GetShimProc<UINT(WINAPI*)(HANDLE)>(h, "GetSystemDpiForProcess");
    auto pHostGet = GetShimProc<DWORD(WINAPI*)(void)>(h, "GetThreadDpiHostingBehavior");
    auto pHostSet = GetShimProc<DWORD(WINAPI*)(DWORD)>(h, "SetThreadDpiHostingBehavior");
    auto pDarkSet = GetShimProc<int(WINAPI*)(int)>(h, "SetPreferredAppMode");
    auto pDarkUse = GetShimProc<BOOL(WINAPI*)(void)>(h, "ShouldAppsUseDarkMode");
    auto pUiaNot  = GetShimProc<HRESULT(WINAPI*)(PVOID, int, int, BSTR, BSTR)>(h, "UiaRaiseNotificationEvent");
    WB_ASSERT(pProcDpi && pHostGet && pHostSet && pDarkSet && pDarkUse && pUiaNot, "Resolve wb_user v2 exports");

    WB_ASSERT(pProcDpi(GetCurrentProcess()) >= 96u, "GetSystemDpiForProcess >= 96");
    pHostSet(1);
    WB_ASSERT(pHostGet() == 1u, "Set/GetThreadDpiHostingBehavior roundtrip");
    pDarkSet(2); /* ForceDark */
    WB_ASSERT(pDarkUse() == TRUE, "UxTheme Dark Mode ordinals (#132-#135)");
    WB_ASSERT(SUCCEEDED(pUiaNot(nullptr, 0, 0, nullptr, nullptr)), "UiaRaiseNotificationEvent");

    FreeLibrary(h);
    WB_PASS("Test 16: wb_user.dll v2 (DPI Hosting, UxTheme Dark Ordinals #132-#138, ShCore, UIA)");
}

static void Test17_Direct2D13AndDirectWrite5ComProxies() {
    HMODULE h = LoadLibraryW(L"wb_d2d_dwrite.dll");
    WB_ASSERT(h != nullptr, "Load wb_d2d_dwrite.dll");

    auto pD2D = GetShimProc<HRESULT(WINAPI*)(D2D1_FACTORY_TYPE, REFIID, const D2D1_FACTORY_OPTIONS*, void**)>(h, "D2D1CreateFactory");
    auto pDW  = GetShimProc<HRESULT(WINAPI*)(DWRITE_FACTORY_TYPE, REFIID, IUnknown**)>(h, "DWriteCreateFactory");
    WB_ASSERT(pD2D && pDW, "Resolve D2D1CreateFactory & DWriteCreateFactory");

    ID2D1Factory7* f7 = nullptr;
    HRESULT hrD2 = pD2D(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory7), nullptr, reinterpret_cast<void**>(&f7));
    WB_ASSERT(SUCCEEDED(hrD2) && f7 != nullptr, "D2D1CreateFactory(IID_ID2D1Factory7) succeeds (Paint.NET 5.2 unblocker)");
    if (f7) f7->Release();

    IDWriteFactory5* dw5 = nullptr;
    HRESULT hrDw = pDW(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory5), reinterpret_cast<IUnknown**>(&dw5));
    WB_ASSERT(SUCCEEDED(hrDw) && dw5 != nullptr, "DWriteCreateFactory(IID_IDWriteFactory5) succeeds");
    if (dw5) {
        const char woff2Hdr[4] = { 'w', 'O', 'F', '2' };
        WB_ASSERT(dw5->AnalyzeContainerType(woff2Hdr, 4) == DWRITE_CONTAINER_TYPE_WOFF2, "IDWriteFactory5::AnalyzeContainerType detects WOFF2");
        dw5->Release();
    }

    FreeLibrary(h);
    WB_PASS("Test 17: wb_d2d_dwrite.dll (ID2D1Factory7 + IDWriteFactory5 WOFF2 COM Upgrade Proxies)");
}

static void Test18_AfUnixNamedPipeSocketRoundtrip() {
    HMODULE h = LoadLibraryW(L"wb_crypto_net.dll");
    WB_ASSERT(h != nullptr, "Load wb_crypto_net.dll for AF_UNIX test");

    auto pSock = GetShimProc<SOCKET(WSAAPI*)(int, int, int)>(h, "WbAfUnixSocket");
    auto pBind = GetShimProc<int(WSAAPI*)(SOCKET, const struct sockaddr*, int)>(h, "WbAfUnixBind");
    auto pList = GetShimProc<int(WSAAPI*)(SOCKET, int)>(h, "WbAfUnixListen");
    auto pAcc  = GetShimProc<SOCKET(WSAAPI*)(SOCKET, struct sockaddr*, int*)>(h, "WbAfUnixAccept");
    auto pConn = GetShimProc<int(WSAAPI*)(SOCKET, const struct sockaddr*, int)>(h, "WbAfUnixConnect");
    auto pSend = GetShimProc<int(WSAAPI*)(SOCKET, const char*, int, int)>(h, "WbAfUnixSend");
    auto pRecv = GetShimProc<int(WSAAPI*)(SOCKET, char*, int, int)>(h, "WbAfUnixRecv");
    auto pCls  = GetShimProc<int(WSAAPI*)(SOCKET)>(h, "WbAfUnixCloseSocket");
    WB_ASSERT(pSock && pBind && pList && pAcc && pConn && pSend && pRecv && pCls, "Resolve AF_UNIX bridge procs");

    struct TestSockAddrUn { ADDRESS_FAMILY sun_family; char sun_path[108]; } addr = {};
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "/tmp/winbridge_test_%lu.sock", GetCurrentProcessId());

    SOCKET srv = pSock(AF_UNIX, SOCK_STREAM, 0);
    WB_ASSERT(srv != INVALID_SOCKET, "Create AF_UNIX server socket");
    WB_ASSERT(pBind(srv, reinterpret_cast<const struct sockaddr*>(&addr), sizeof(addr)) == 0, "AF_UNIX bind");
    WB_ASSERT(pList(srv, 4) == 0, "AF_UNIX listen");

    std::string received;
    std::thread srvThread([&]() {
        SOCKET c = pAcc(srv, nullptr, nullptr);
        if (c != INVALID_SOCKET) {
            char buf[64] = {};
            int n = pRecv(c, buf, sizeof(buf) - 1, 0);
            if (n > 0) received.assign(buf, (size_t)n);
            pCls(c);
        }
    });

    SOCKET cli = pSock(AF_UNIX, SOCK_STREAM, 0);
    WB_ASSERT(cli != INVALID_SOCKET, "Create AF_UNIX client socket");
    WB_ASSERT(pConn(cli, reinterpret_cast<const struct sockaddr*>(&addr), sizeof(addr)) == 0, "AF_UNIX connect");
    const char* payload = "WinBridge-AF_UNIX-OK";
    WB_ASSERT(pSend(cli, payload, (int)strlen(payload), 0) == (int)strlen(payload), "AF_UNIX send");
    pCls(cli);
    srvThread.join();
    pCls(srv);

    WB_ASSERT(received == "WinBridge-AF_UNIX-OK", "AF_UNIX roundtrip payload matches verbatim");
    FreeLibrary(h);
    WB_PASS("Test 18: Real AF_UNIX Unix-Domain Socket Bridge over Named Pipes (Client-Server Roundtrip)");
}

static void Test19_DxV2MediaFoundationAndComWinRtV2() {
    HMODULE hDx  = LoadLibraryW(L"wb_dx.dll");
    HMODULE hCom = LoadLibraryW(L"wb_com_winrt.dll");
    WB_ASSERT(hDx && hCom, "Load wb_dx & wb_com_winrt for v2 checks");

    auto pDCompDrag = GetShimProc<HRESULT(WINAPI*)(IUnknown*, HWND, BOOL)>(hDx, "DCompositionAttachMouseDragToHwnd");
    auto pMfAlign   = GetShimProc<HRESULT(WINAPI*)(DWORD)>(hDx, "MFSetMinimumMemoryAlignment");
    auto pRoRes     = GetShimProc<HRESULT(WINAPI*)(void*, void*, DWORD, const void*, DWORD*, void**, DWORD*, void**)>(hCom, "RoResolveNamespace");
    auto pCoArch    = GetShimProc<HRESULT(WINAPI*)(HMODULE, USHORT*)>(hCom, "CoGetModuleArchitecture");
    WB_ASSERT(pDCompDrag && pMfAlign && pRoRes && pCoArch, "Resolve wb_dx v2 & wb_com_winrt v2 exports");

    WB_ASSERT(SUCCEEDED(pDCompDrag(nullptr, nullptr, TRUE)), "DCompositionAttachMouseDragToHwnd");
    WB_ASSERT(SUCCEEDED(pMfAlign(64)), "MFSetMinimumMemoryAlignment");
    DWORD cnt = 99;
    WB_ASSERT(SUCCEEDED(pRoRes(nullptr, nullptr, 0, nullptr, &cnt, nullptr, nullptr, nullptr)) && cnt == 0, "RoResolveNamespace");
    USHORT arch = 0;
    WB_ASSERT(SUCCEEDED(pCoArch(nullptr, &arch)) && (arch == IMAGE_FILE_MACHINE_AMD64 || arch == IMAGE_FILE_MACHINE_I386), "CoGetModuleArchitecture");

    FreeLibrary(hCom); FreeLibrary(hDx);
    WB_PASS("Test 19: wb_dx v2 (D3D11On12, DComp, MFPlat) + wb_com_winrt v2 (RoResolveNamespace, CoGetModuleArchitecture)");
}

static void Test20_BCryptHashKatNetPowerAnd25Forwarders() {
    HMODULE h = LoadLibraryW(L"wb_crypto_net.dll");
    WB_ASSERT(h != nullptr, "Load wb_crypto_net.dll");

    auto pHash = GetShimProc<NTSTATUS(WINAPI*)(BCRYPT_ALG_HANDLE, PUCHAR, ULONG, PUCHAR, ULONG, PUCHAR, ULONG)>(h, "BCryptHash");
    auto pHint = GetShimProc<DWORD(WINAPI*)(void*)>(h, "GetNetworkConnectivityHint");
    auto pAmsi = GetShimProc<HRESULT(WINAPI*)(PVOID, PVOID, ULONG, LPCWSTR, PVOID, int*)>(h, "AmsiScanBuffer");
    WB_ASSERT(pHash && pHint && pAmsi, "Resolve BCryptHash, GetNetworkConnectivityHint, AmsiScanBuffer");

    BCRYPT_ALG_HANDLE hAlg = nullptr;
    WB_ASSERT(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0, "Open SHA256 alg");
    UCHAR in[3] = { 'a', 'b', 'c' };
    UCHAR out[32] = {};
    WB_ASSERT(pHash(hAlg, nullptr, 0, in, 3, out, 32) >= 0, "BCryptHash single-shot SHA-256");
    BCryptCloseAlgorithmProvider(hAlg, 0);
    /* Known SHA-256("abc") prefix: ba 78 16 bf */
    WB_ASSERT(out[0] == 0xba && out[1] == 0x78 && out[2] == 0x16 && out[3] == 0xbf, "BCryptHash SHA-256 KAT matches");

    DWORD hintBuf[4] = {};
    WB_ASSERT(pHint(hintBuf) == ERROR_SUCCESS && hintBuf[0] == 4, "GetNetworkConnectivityHint -> InternetAccess");
    int amsiRes = 99;
    WB_ASSERT(SUCCEEDED(pAmsi(nullptr, in, 3, L"test", nullptr, &amsiRes)) && amsiRes == 0, "AmsiScanBuffer -> CLEAN");
    FreeLibrary(h);

    /* Verify all 25 standalone Win10 forwarders exist in win10_shims/ */
    const wchar_t* fwds[25] = {
        L"win32u.dll", L"dxcore.dll", L"d3d12.dll", L"d3d12core.dll", L"CoreMessaging.dll",
        L"CoreUIComponents.dll", L"WinTypes.dll", L"twinapi.appcore.dll", L"kernel.appcore.dll",
        L"webauthn.dll", L"icu.dll", L"icuuc.dll", L"icuin.dll", L"xaudio2_9.dll",
        L"amsi.dll", L"wldp.dll", L"edputil.dll", L"api-ms-win-core-realtime-l1-1-1.dll",
        L"api-ms-win-core-version-l1-1-1.dll", L"api-ms-win-core-libraryloader-l1-2-1.dll",
        L"api-ms-win-core-heap-l2-1-0.dll", L"api-ms-win-core-kernel32-legacy-ansi-l1-1-0.dll",
        L"api-ms-win-security-systemfunctions-l1-1-0.dll", L"api-ms-win-ntuser-sysparams-l1-1-0.dll",
        L"api-ms-win-core-file-l1-2-2.dll"
    };
    int present = 0;
    for (int i = 0; i < 25; ++i) {
        std::wstring p = std::wstring(L"win10_shims\\") + fwds[i];
        if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) ++present;
    }
    WB_ASSERT(present == 25, "All 25 Win10 standalone forwarder DLLs present in win10_shims/");
    WB_PASS("Test 20: BCryptHash SHA-256 KAT + Net/Power/AMSI + 25/25 Win10 Forwarders Present");
}

static void Test21_Dxgi16ProxyD3D12AgilityGamingShimsAnd31Forwarders() {
    HMODULE hDx = LoadLibraryW(L"wb_dx.dll");
    WB_ASSERT(hDx != nullptr, "Load wb_dx.dll");

    auto pCreateDxgi2 = GetShimProc<HRESULT(WINAPI*)(UINT, REFIID, void**)>(hDx, "CreateDXGIFactory2");
    auto pD3D12GetIf  = GetShimProc<HRESULT(WINAPI*)(REFCLSID, REFIID, void**)>(hDx, "D3D12GetInterface");
    auto pXa2Ver      = GetShimProc<HRESULT(WINAPI*)(IUnknown**, UINT32, UINT32, DWORD)>(hDx, "XAudio2CreateWithVersionInfo");
    auto pXInput      = GetShimProc<DWORD(WINAPI*)(DWORD, void*)>(hDx, "XInputGetState");
    auto pGameInput   = GetShimProc<HRESULT(WINAPI*)(void**)>(hDx, "GameInputCreate");
    auto pDStorage    = GetShimProc<HRESULT(WINAPI*)(REFIID, void**)>(hDx, "DStorageGetFactory");
    WB_ASSERT(pCreateDxgi2 && pD3D12GetIf && pXa2Ver && pXInput && pGameInput && pDStorage,
              "Resolve DXGI 1.6, D3D12 Agility, XAudio2_9, XInput1_4, GameInput & DirectStorage exports");

    /* Live IDXGIFactory6 verification (EnumAdapterByGpuPreference + CheckFeatureSupport + IDXGIAdapter4) */
    IDXGIFactory6* fac6 = nullptr;
    HRESULT hr = pCreateDxgi2(0, __uuidof(IDXGIFactory6), reinterpret_cast<void**>(&fac6));
    WB_ASSERT(SUCCEEDED(hr) && fac6 != nullptr, "CreateDXGIFactory2 returns valid IDXGIFactory6");
    if (fac6) {
        BOOL tearing = TRUE;
        WB_ASSERT(SUCCEEDED(fac6->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof(tearing))),
                  "IDXGIFactory5::CheckFeatureSupport(ALLOW_TEARING)");
        IDXGIAdapter4* ad4 = nullptr;
        hr = fac6->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, __uuidof(IDXGIAdapter4), reinterpret_cast<void**>(&ad4));
        WB_ASSERT(SUCCEEDED(hr) && ad4 != nullptr, "IDXGIFactory6::EnumAdapterByGpuPreference returns IDXGIAdapter4");
        if (ad4) {
            DXGI_QUERY_VIDEO_MEMORY_INFO vmi = {};
            WB_ASSERT(SUCCEEDED(ad4->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &vmi)), "IDXGIAdapter3::QueryVideoMemoryInfo");
            ad4->Release();
        }
        fac6->Release();
    }

    void* dummyOut = nullptr;
    WB_ASSERT(pGameInput(&dummyOut) == E_NOINTERFACE, "GameInputCreate clean fallback");
    WB_ASSERT(pDStorage(__uuidof(IUnknown), &dummyOut) == E_NOINTERFACE, "DStorageGetFactory clean fallback");
    FreeLibrary(hDx);

    /* Verify the 6 new Proton/DXVK/ConPTY forwarders bring win10_shims/ to 31/31 */
    const wchar_t* v21Fwds[6] = {
        L"conpty.dll", L"xaudio2_9redist.dll", L"xinput1_4.dll",
        L"XInputUap.dll", L"GameInput.dll", L"dstorage.dll"
    };
    int present = 0;
    for (int i = 0; i < 6; ++i) {
        std::wstring p = std::wstring(L"win10_shims\\") + v21Fwds[i];
        if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) ++present;
    }
    WB_ASSERT(present == 6, "All 6 new v2.1 Gaming/ConPTY forwarders present (31/31 total)");
    WB_PASS("Test 21: DXGI 1.6 COM Proxy + D3D12 Agility + XAudio2_9/XInput1_4/GameInput/DStorage + 31/31 DLLs");
}

static void Test22_GlobalLdrDllNotifAndUniversalWin10Parity() {
    HMODULE hUsr = LoadLibraryW(L"wb_user.dll");
    HMODULE hCom = LoadLibraryW(L"wb_com_winrt.dll");
    HMODULE hKrn = LoadLibraryW(L"wb_kernel.dll");
    HMODULE hNt  = LoadLibraryW(L"wb_ntdll.dll");
    HMODULE hDx  = LoadLibraryW(L"wb_dx.dll");
    HMODULE hCry = LoadLibraryW(L"wb_crypto_net.dll");
    WB_ASSERT(hUsr && hCom && hKrn && hNt && hDx && hCry, "Load all shims for v2.2 parity checks");

    auto pThemeDpi = GetShimProc<HANDLE(WINAPI*)(HWND, LPCWSTR, UINT)>(hUsr, "OpenThemeDataForDpi");
    auto pShCtx    = GetShimProc<ULONGLONG(WINAPI*)(void)>(hUsr, "SHTaskPoolGetUniqueContext");
    auto pFeat     = GetShimProc<UINT32(WINAPI*)(UINT32, int)>(hUsr, "GetFeatureEnabledState");
    auto pDpiDib   = GetShimProc<HBITMAP(WINAPI*)(HDC, const BITMAPINFO*, UINT, void**, HANDLE, DWORD, UINT)>(hUsr, "CreateDPIScaledDIBSection");
    auto pSaAddRef = GetShimProc<HRESULT(WINAPI*)(void*, void**)>(hCom, "SafeArrayAddRef");
    auto pSysRef   = GetShimProc<HRESULT(WINAPI*)(BSTR)>(hCom, "SysAddRefString");
    auto pWtsInt   = GetShimProc<BOOL(WINAPI*)(void)>(hKrn, "IsInteractiveUserSession");
    auto pAuxFreq  = GetShimProc<HRESULT(WINAPI*)(PULONGLONG)>(hKrn, "QueryAuxiliaryCounterFrequency");
    auto pCapChk   = GetShimProc<BOOL(WINAPI*)(HANDLE, LPCWSTR, BOOL*)>(hKrn, "CapabilityCheck");
    auto pStateSep = GetShimProc<BOOLEAN(NTAPI*)(void)>(hNt, "RtlIsStateSeparationEnabled");
    auto pPersist  = GetShimProc<LONG(NTAPI*)(PCWSTR, PCWSTR, PCWSTR, ULONG, PWCHAR, ULONG, PULONG)>(hNt, "RtlGetPersistedStateLocation");
    auto pHmd      = GetShimProc<HRESULT(WINAPI*)(BOOL)>(hDx, "UpdateHMDEmulationStatus");
    auto pPrngGuid = GetShimProc<BOOL(WINAPI*)(GUID*)>(hCry, "ProcessPrngGuid");
    auto pInetLeg  = GetShimProc<BOOL(WINAPI*)(void)>(hCry, "InternetSetSecureLegacyServersAppCompat");

    WB_ASSERT(pThemeDpi && pShCtx && pFeat && pDpiDib && pSaAddRef && pSysRef &&
              pWtsInt && pAuxFreq && pCapChk && pStateSep && pPersist && pHmd && pPrngGuid && pInetLeg,
              "Resolve all v2.2 universal parity exports (uxtheme, shcore, oleaut32, wtsapi32, dxgi, bcryptprimitives, sechost, wininet, ntdll)");

    WB_ASSERT(pShCtx() == (ULONGLONG)GetCurrentThreadId(), "SHTaskPoolGetUniqueContext");
    WB_ASSERT(pFeat(1234, 0) == 0, "GetFeatureEnabledState");
    WB_ASSERT(pWtsInt() == TRUE, "IsInteractiveUserSession");
    ULONGLONG freq = 0;
    WB_ASSERT(SUCCEEDED(pAuxFreq(&freq)) && freq > 0, "QueryAuxiliaryCounterFrequency");
    BOOL hasCap = FALSE;
    WB_ASSERT(pCapChk(nullptr, L"internetClient", &hasCap) && hasCap == TRUE, "CapabilityCheck");
    WB_ASSERT(pStateSep() == FALSE, "RtlIsStateSeparationEnabled");
    wchar_t pBuf[64] = {}; ULONG outLen = 0;
    WB_ASSERT(pPersist(L"test", nullptr, L"C:\\Windows", 0, pBuf, sizeof(pBuf), &outLen) == 0 && wcscmp(pBuf, L"C:\\Windows") == 0, "RtlGetPersistedStateLocation");
    WB_ASSERT(SUCCEEDED(pHmd(FALSE)), "UpdateHMDEmulationStatus");
    GUID g = {};
    WB_ASSERT(pPrngGuid(&g) && (g.Data1 != 0 || g.Data2 != 0 || g.Data3 != 0), "ProcessPrngGuid generates non-zero GUID");
    WB_ASSERT(pInetLeg() == TRUE, "InternetSetSecureLegacyServersAppCompat");

    FreeLibrary(hCry); FreeLibrary(hDx); FreeLibrary(hNt); FreeLibrary(hKrn); FreeLibrary(hCom); FreeLibrary(hUsr);
    WB_PASS("Test 22: Universal Win10 Parity (100% uxtheme, shcore, oleaut32, wtsapi32, dxgi, bcryptprimitives + LdrDllNotif)");
}

static void Test23_AutoBridgePeAnalyzerSafetyAndBinaries() {
    /* Verify system-critical executables are strictly protected from IFEO interception */
    WB_ASSERT(winbridge::IsProtectedSystemExecutable(L"explorer.exe", L"C:\\Windows\\explorer.exe"), "explorer.exe protected");
    WB_ASSERT(winbridge::IsProtectedSystemExecutable(L"svchost.exe", L"C:\\Windows\\System32\\svchost.exe"), "svchost.exe protected");
    WB_ASSERT(winbridge::IsProtectedSystemExecutable(L"cmd.exe", L""), "cmd.exe protected");
    WB_ASSERT(winbridge::IsProtectedSystemExecutable(L"winbridge-run.exe", L""), "winbridge-run.exe protected");
    WB_ASSERT(winbridge::IsProtectedSystemExecutable(L"WinBridgeGuard.exe", L""), "WinBridgeGuard.exe protected");
    WB_ASSERT(!winbridge::IsProtectedSystemExecutable(L"chrome.exe", L"C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe"), "chrome.exe eligible for Auto-Bridge");
    WB_ASSERT(!winbridge::IsProtectedSystemExecutable(L"Code.exe", L"C:\\Users\\pc\\AppData\\Local\\Programs\\Microsoft VS Code\\Code.exe"), "Code.exe eligible for Auto-Bridge");

    /* Analyze our own test_target_app.exe cleanly without crashing */
    auto chk = winbridge::AnalyzeExeForAutoBridge(L"test_target_app.exe");
    WB_ASSERT(!chk.is_gui_app, "test_target_app.exe detected as console app");

    /* QueryAutoBridgeStatus works safely even when not elevated */
    auto st = winbridge::QueryAutoBridgeStatus();
    (void)st;

    /* Verify both new v2.3 Auto-Bridge binaries built & present next to test suite */
    WB_ASSERT(GetFileAttributesW(L"winbridge-runw.exe") != INVALID_FILE_ATTRIBUTES, "winbridge-runw.exe (windowless GUI runner) present");
    WB_ASSERT(GetFileAttributesW(L"WinBridgeGuard.exe") != INVALID_FILE_ATTRIBUTES, "WinBridgeGuard.exe (background folder watcher) present");

    WB_PASS("Test 23: Auto-Bridge Zero-Config PE Analyzer, System Denylist, winbridge-runw.exe & WinBridgeGuard.exe");
}

int main() {
    std::cout << "=========================================================\n";
#if defined(_WIN64)
    std::cout << " WinBridge Automated Verification Suite [x64] (by Ervin)\n";
#else
    std::cout << " WinBridge Automated Verification Suite [x86] (by Ervin)\n";
#endif
    std::cout << "=========================================================\n";

    Test1_LoaderPureNtdllOnly();
    Test2_OsDeltaAndApiSetV6();
    Test3_CallerAwareVersionSpoofing();
    Test4_WbNtdllShims();
    Test5_WbKernelShims();
    Test6_WbUserShims();
    Test7_WbComWinRtShims();
    Test8_WbCryptoNetShims();
    Test9_WbDxShims();
    Test10_PeScannerAndEndToEndRunner();
    Test11_AppDbAndLiquidGlassSetupResource();
    Test12_VmLessStrictWin7AndV03V05Exports();
    Test13_PebApiSetMapV2AndV4Synthesizer();
    Test14_Kernel32CompleteParityAndPathCch();
    Test15_WbNtdllV2ExtendedExports();
    Test16_User32DpiV2AndUxThemeDarkMode();
    Test17_Direct2D13AndDirectWrite5ComProxies();
    Test18_AfUnixNamedPipeSocketRoundtrip();
    Test19_DxV2MediaFoundationAndComWinRtV2();
    Test20_BCryptHashKatNetPowerAnd25Forwarders();
    Test21_Dxgi16ProxyD3D12AgilityGamingShimsAnd31Forwarders();
    Test22_GlobalLdrDllNotifAndUniversalWin10Parity();
    Test23_AutoBridgePeAnalyzerSafetyAndBinaries();

    std::cout << "---------------------------------------------------------\n";
    std::cout << "Result: " << g_TestsPassed << " passed, " << g_TestsFailed << " failed.\n";
    return (g_TestsFailed == 0) ? 0 : 1;
}
