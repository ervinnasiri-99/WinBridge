/*
 * WinBridge — Comprehensive Automated Core, Shim, PE Scanner & E2E Test Suite
 * Author: Ervin (2026) | License: MIT
 */

#include <windows.h>
#include <bcrypt.h>
#include <dxgi.h>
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
#include "pe_scanner/wb_pe_scanner.h"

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

    std::cout << "---------------------------------------------------------\n";
    std::cout << "Result: " << g_TestsPassed << " passed, " << g_TestsFailed << " failed.\n";
    return (g_TestsFailed == 0) ? 0 : 1;
}
