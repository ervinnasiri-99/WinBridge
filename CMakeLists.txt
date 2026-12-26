cmake_minimum_required(VERSION 3.20)
project(WinBridge VERSION 2.3.1 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(WB_ARCH "x64")
else()
    set(WB_ARCH "x86")
endif()

message(STATUS "WinBridge v${PROJECT_VERSION} by Ervin — Target architecture: ${WB_ARCH}")

# Place all build artifacts neatly in build/<preset>/bin
set(WB_BIN_DIR "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${WB_BIN_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${WB_BIN_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
foreach(CFG Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER "${CFG}" CFG_UPPER)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${CFG_UPPER} "${WB_BIN_DIR}")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${CFG_UPPER} "${WB_BIN_DIR}")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${CFG_UPPER} "${CMAKE_BINARY_DIR}/lib")
endforeach()

# Static CRT for zero external runtime dependencies on fresh Win7/8.1 systems
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_definitions(
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _CRT_SECURE_NO_WARNINGS
        WINBRIDGE_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
        WINBRIDGE_VERSION_MINOR=${PROJECT_VERSION_MINOR}
        WINBRIDGE_VERSION_PATCH=${PROJECT_VERSION_PATCH}
    )
    add_compile_options(/W4 /utf-8 /permissive-)
endif()

include_directories("${CMAKE_SOURCE_DIR}/include")

# Helper macro for clean WinBridge shim DLLs
function(wb_add_shim target_name def_file)
    add_library(${target_name} SHARED ${ARGN} ${def_file})
    target_include_directories(${target_name} PRIVATE "${CMAKE_SOURCE_DIR}/include")
    set_target_properties(${target_name} PROPERTIES PREFIX "")
endfunction()

# =============================================================================
# 1. Early Native Core Loader (wb_loader.dll) — Pure ntdll-only, Zero CRT
# =============================================================================
add_library(wb_loader SHARED
    src/loader/wb_loader.c
    src/loader/wb_apiset_resolver.c
    src/loader/wb_hook_engine.c
    src/loader/wb_verspoof.c
    src/loader/wb_log.c
)
set_target_properties(wb_loader PROPERTIES PREFIX "")
if(MSVC)
    # Zero CRT, ntdll-only imports (safe for early IFEO VerifierDlls boot)
    target_compile_options(wb_loader PRIVATE /GS- /Oi-)
    target_link_options(wb_loader PRIVATE
        /NODEFAULTLIB
        /ENTRY:WbDllMainEntry
        /SUBSYSTEM:WINDOWS
    )
    target_link_libraries(wb_loader PRIVATE ntdll.lib)
endif()

# =============================================================================
# 2. Seven Modular Win10/11 Translation Shim DLLs
# =============================================================================
wb_add_shim(wb_ntdll src/shims/ntdll/wb_ntdll.def
    src/shims/ntdll/wb_ntdll.c
    src/shims/ntdll/wb_ntdll_v2.c
)
target_link_libraries(wb_ntdll PRIVATE ntdll.lib wb_loader)

wb_add_shim(wb_kernel src/shims/kernel/wb_kernel.def
    src/shims/kernel/wb_kernel.c
    src/shims/kernel/wb_kernel_v2.c
)
target_link_libraries(wb_kernel PRIVATE ntdll.lib kernel32.lib advapi32.lib shlwapi.lib wb_loader)

wb_add_shim(wb_user src/shims/user/wb_user.def
    src/shims/user/wb_user.c
    src/shims/user/wb_user_v2.c
)
target_link_libraries(wb_user PRIVATE user32.lib gdi32.lib dwmapi.lib wb_loader)

wb_add_shim(wb_com_winrt src/shims/com_winrt/wb_com_winrt.def
    src/shims/com_winrt/wb_com_winrt.c
    src/shims/com_winrt/wb_com_winrt_v2.c
)
target_link_libraries(wb_com_winrt PRIVATE ole32.lib oleaut32.lib uuid.lib shell32.lib advapi32.lib wb_loader)

wb_add_shim(wb_crypto_net src/shims/crypto_net/wb_crypto_net.def
    src/shims/crypto_net/wb_crypto_net.c
    src/shims/crypto_net/wb_crypto_net_v2.c
    src/shims/crypto_net/wb_afunix.c
    src/shims/crypto_net/wb_certs.c
)
target_link_libraries(wb_crypto_net PRIVATE bcrypt.lib crypt32.lib winhttp.lib ws2_32.lib advapi32.lib wb_loader)

wb_add_shim(wb_dx src/shims/dx/wb_dx.def
    src/shims/dx/wb_dx.c
    src/shims/dx/wb_dx_v2.c
    src/shims/dx/wb_dxgi_proxy.cpp
)
target_link_libraries(wb_dx PRIVATE dxgi.lib d3d11.lib ole32.lib uuid.lib wb_loader)

wb_add_shim(wb_d2d_dwrite src/shims/d2d_dwrite/wb_d2d_dwrite.def
    src/shims/d2d_dwrite/wb_d2d_dwrite.cpp
)
target_link_libraries(wb_d2d_dwrite PRIVATE d2d1.lib dwrite.lib ole32.lib uuid.lib wb_loader)

# =============================================================================
# 2b. Win10-Only Static Import Pure-Forwarder DLLs (bin/win10_shims/)
# Prevents 0xC0000135 (STATUS_DLL_NOT_FOUND) on Win7/8.1 without shadowing
# System32 on Windows 10/11 hosts.
# =============================================================================
set(WB_WIN10_SHIMS_DIR "${WB_BIN_DIR}/win10_shims")
function(wb_add_forwarder target_name dll_name target_dll)
    add_library(${target_name} SHARED src/shims/forwarders/wb_fwd_stub.c)
    set_target_properties(${target_name} PROPERTIES
        PREFIX ""
        OUTPUT_NAME "${dll_name}"
        RUNTIME_OUTPUT_DIRECTORY "${WB_WIN10_SHIMS_DIR}"
        LIBRARY_OUTPUT_DIRECTORY "${WB_WIN10_SHIMS_DIR}"
    )
    foreach(CFG Debug Release RelWithDebInfo MinSizeRel)
        string(TOUPPER "${CFG}" CFG_UPPER)
        set_target_properties(${target_name} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${CFG_UPPER} "${WB_WIN10_SHIMS_DIR}"
            LIBRARY_OUTPUT_DIRECTORY_${CFG_UPPER} "${WB_WIN10_SHIMS_DIR}"
        )
    endforeach()
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /GS-)
        set(FWD_OPTS /NODEFAULTLIB /ENTRY:WbFwdDllMain /SUBSYSTEM:WINDOWS)
        foreach(sym IN LISTS ARGN)
            if(sym MATCHES "^([^,]+),(@[0-9]+)$")
                set(sname "${CMAKE_MATCH_1}")
                set(sord "${CMAKE_MATCH_2}")
                list(APPEND FWD_OPTS "/EXPORT:${sname}=${target_dll}.${sname},${sord}")
            else()
                list(APPEND FWD_OPTS "/EXPORT:${sym}=${target_dll}.${sym}")
            endif()
        endforeach()
        target_link_options(${target_name} PRIVATE ${FWD_OPTS})
    endif()
    target_link_libraries(${target_name} PRIVATE ${target_dll})
endfunction()

wb_add_forwarder(wb_fwd_dxcore    dxcore    wb_dx
    DXCoreCreateAdapterFactory
)
wb_add_forwarder(wb_fwd_d3d12     d3d12     wb_dx
    "D3D12CreateDevice,@101"
    "D3D12GetDebugInterface,@102"
    D3D12GetInterface
    D3D12SerializeRootSignature
    D3D12SerializeVersionedRootSignature
    D3D12CreateRootSignatureDeserializer
    D3D12CreateVersionedRootSignatureDeserializer
    D3D12EnableExperimentalFeatures
)
wb_add_forwarder(wb_fwd_coremsg   CoreMessaging wb_com_winrt
    CreateDispatcherQueueController
)
wb_add_forwarder(wb_fwd_realtime  api-ms-win-core-realtime-l1-1-1 wb_kernel
    QueryInterruptTime
    QueryInterruptTimePrecise
    QueryUnbiasedInterruptTimePrecise
)
wb_add_forwarder(wb_fwd_webauthn  webauthn  wb_crypto_net
    WebAuthNGetApiVersionNumber
    WebAuthNIsUserVerifyingPlatformAuthenticatorAvailable
    WebAuthNGetErrorName
)
wb_add_forwarder(wb_fwd_icu       icu       wb_kernel
    u_getVersion
    uloc_getDefault
    ucnv_getDefaultName
)
wb_add_forwarder(wb_fwd_icuuc     icuuc     wb_kernel
    ucnv_open
    ucnv_close
    ucnv_reset
    UCNV_TO_U_CALLBACK_SUBSTITUTE
    UCNV_FROM_U_CALLBACK_SUBSTITUTE
    ucnv_getMaxCharSize
    ucnv_getName
    ucnv_getToUCallBack
    ucnv_getFromUCallBack
    ucnv_setToUCallBack
    ucnv_setFromUCallBack
    ucnv_cbToUWriteUChars
    ucnv_cbFromUWriteUChars
    ucnv_toUCountPending
    ucnv_fromUCountPending
    ucnv_getStandardName
    ucnv_getAvailableName
    ucnv_countAvailable
    ucnv_toUnicode
    ucnv_fromUnicode
)
wb_add_forwarder(wb_fwd_xaudio2_9 xaudio2_9 wb_dx
    XAudio2Create
    XAudio2CreateWithVersionInfo
    CreateAudioVolumeMeter
    CreateAudioReverb
    CreateFX
)
wb_add_forwarder(wb_fwd_version   api-ms-win-core-version-l1-1-1 version
    GetFileVersionInfoExW
    GetFileVersionInfoSizeExW
    GetFileVersionInfoW
    GetFileVersionInfoSizeW
    VerQueryValueW
    VerFindFileW
)
wb_add_forwarder(wb_fwd_libldr    api-ms-win-core-libraryloader-l1-2-1 kernel32
    FindResourceW
    FindResourceExW
    LoadResource
    LockResource
    SizeofResource
    LoadLibraryW
    LoadLibraryA
    LoadLibraryExW
    LoadLibraryExA
    FreeLibrary
    GetModuleHandleW
    GetModuleHandleA
    GetModuleFileNameW
    GetProcAddress
)
wb_add_forwarder(wb_fwd_heapl2    api-ms-win-core-heap-l2-1-0 kernel32
    LocalAlloc
    LocalFree
    LocalReAlloc
    LocalLock
    LocalUnlock
    LocalSize
    LocalFlags
    GlobalAlloc
    GlobalFree
)
wb_add_forwarder(wb_fwd_k32ansi   api-ms-win-core-kernel32-legacy-ansi-l1-1-0 kernel32
    lstrcpynA
    lstrlenA
    lstrcmpA
    lstrcmpiA
    lstrcpyA
    lstrcatA
    OpenFile
    SetVolumeLabelA
    SetDllDirectoryA
)
wb_add_forwarder(wb_fwd_secsysfn  api-ms-win-security-systemfunctions-l1-1-0 advapi32
    SystemFunction036
    SystemFunction040
    SystemFunction041
)
wb_add_forwarder(wb_fwd_sysparams api-ms-win-ntuser-sysparams-l1-1-0 user32
    SystemParametersInfoW
    SystemParametersInfoA
    GetSystemMetrics
    DisplayConfigGetDeviceInfo
    GetDisplayConfigBufferSizes
    QueryDisplayConfig
    ChangeDisplaySettingsExW
    EnumDisplayDevicesW
    EnumDisplaySettingsExW
    EnumDisplaySettingsW
    GetMonitorInfoW
    MonitorFromPoint
    MonitorFromRect
    MonitorFromWindow
    EnumDisplayMonitors
)
wb_add_forwarder(wb_fwd_file122   api-ms-win-core-file-l1-2-2 kernel32
    AreFileApisANSI
    FindFirstFileNameW
    FindNextFileNameW
    GetTempPathW
    GetVolumeInformationA
    SetFileApisToANSI
    SetFileApisToOEM
    GetCompressedFileSizeW
)
# Standalone Win10-only non-ApiSet DLLs (v2.0 — 25 total in win10_shims/)
wb_add_forwarder(wb_fwd_win32u    win32u    wb_user
    GetDpiForSystem
    GetDpiForWindow
    GetAwarenessFromDpiAwarenessContext
    GetThreadDpiAwarenessContext
    GetWindowDpiAwarenessContext
    SetProcessDpiAwarenessContext
    SetThreadDpiAwarenessContext
    IsValidDpiAwarenessContext
    AreDpiAwarenessContextsEqual
    GetDpiAwarenessContextForProcess
    GetSystemDpiForProcess
    GetThreadDpiHostingBehavior
    SetThreadDpiHostingBehavior
)
wb_add_forwarder(wb_fwd_d3d12core d3d12core wb_dx
    D3D12CreateDevice
    D3D12GetInterface
    D3D12GetDebugInterface
    D3D12SerializeRootSignature
    D3D12SerializeVersionedRootSignature
    D3D12CreateRootSignatureDeserializer
    D3D12CreateVersionedRootSignatureDeserializer
)
wb_add_forwarder(wb_fwd_icuin     icuin     wb_kernel
    u_getVersion
    uloc_getDefault
    ucnv_getDefaultName
)
wb_add_forwarder(wb_fwd_wintypes  WinTypes  wb_com_winrt
    RoResolveNamespace
    RoGetMetaDataFile
    RoParseTypeName
    WindowsCreateString
    WindowsDeleteString
)
wb_add_forwarder(wb_fwd_coreui    CoreUIComponents wb_com_winrt
    CreateDispatcherQueueController
    RoGetActivationFactory
)
wb_add_forwarder(wb_fwd_twinapi   twinapi.appcore wb_com_winrt
    RoGetActivationFactory
    RoActivateInstance
)
wb_add_forwarder(wb_fwd_kappcore  kernel.appcore wb_kernel
    GetCurrentPackageFullName
    GetCurrentPackageFamilyName
    GetCurrentPackageId
    AppPolicyGetProcessTerminationMethod
    AppPolicyGetThreadInitializationType
    AppPolicyGetWindowingModel
    AppPolicyGetClrCompat
)
wb_add_forwarder(wb_fwd_amsi      amsi      wb_crypto_net
    AmsiInitialize
    AmsiUninitialize
    AmsiOpenSession
    AmsiCloseSession
    AmsiScanBuffer
    AmsiScanString
)
wb_add_forwarder(wb_fwd_wldp      wldp      wb_crypto_net
    WldpQueryDynamicCodeTrust
    WldpIsClassInApprovedList
)
wb_add_forwarder(wb_fwd_edputil   edputil   wb_crypto_net
    EdpGetContextForWindow
    EdpFreeContext
)
# Proton/DXVK-class Gaming & Terminal Win10 DLLs (v2.1 — 31 total in win10_shims/)
wb_add_forwarder(wb_fwd_conpty    conpty    wb_kernel
    CreatePseudoConsole
    ResizePseudoConsole
    ClosePseudoConsole
)
wb_add_forwarder(wb_fwd_xa29red   xaudio2_9redist wb_dx
    XAudio2Create
    XAudio2CreateWithVersionInfo
    CreateAudioVolumeMeter
    CreateAudioReverb
    CreateFX
)
wb_add_forwarder(wb_fwd_xinput14  xinput1_4 wb_dx
    XInputGetState
    XInputSetState
    XInputGetCapabilities
    XInputEnable
    XInputGetBatteryInformation
    XInputGetKeystroke
    XInputGetAudioDeviceIds
)
wb_add_forwarder(wb_fwd_xinputuap XInputUap wb_dx
    XInputGetState
    XInputSetState
    XInputGetCapabilities
    XInputEnable
    XInputGetBatteryInformation
    XInputGetKeystroke
    XInputGetAudioDeviceIds
)
wb_add_forwarder(wb_fwd_gameinput GameInput wb_dx
    GameInputCreate
)
wb_add_forwarder(wb_fwd_dstorage  dstorage  wb_dx
    DStorageGetFactory
    DStorageSetConfiguration
    DStorageSetConfiguration1
    DStorageCreateCompressionCodec
)

# =============================================================================
# 3. Optional PatchGuard-Safe Companion Kernel Driver (winbridge.sys)
# =============================================================================
find_path(WDK_KM_INCLUDE_DIR
    NAMES ntddk.h
    PATHS
        "C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/km"
        "C:/Program Files (x86)/Windows Kits/10/Include/10.0.22621.0/km"
        "C:/Program Files (x86)/Windows Kits/10/Include/10.0.19041.0/km"
)

if(WDK_KM_INCLUDE_DIR)
    get_filename_component(WDK_VER_DIR "${WDK_KM_INCLUDE_DIR}" DIRECTORY)
    get_filename_component(WDK_VER "${WDK_VER_DIR}" NAME)
    set(WDK_KM_LIB_DIR "C:/Program Files (x86)/Windows Kits/10/Lib/${WDK_VER}/km/${WB_ARCH}")
endif()

if(WDK_KM_INCLUDE_DIR AND EXISTS "${WDK_KM_LIB_DIR}/ntoskrnl.lib")
    message(STATUS "WDK detected at ${WDK_KM_INCLUDE_DIR} (${WB_ARCH}) — building production winbridge.sys")

    add_executable(winbridge_drv src/driver/winbridge_drv.c)
    set_target_properties(winbridge_drv PROPERTIES
        OUTPUT_NAME "winbridge"
        SUFFIX ".sys"
    )
    target_include_directories(winbridge_drv PRIVATE "${WDK_KM_INCLUDE_DIR}" "${CMAKE_SOURCE_DIR}/include")
    if(WB_ARCH STREQUAL "x64")
        target_compile_definitions(winbridge_drv PRIVATE WB_HAS_WDK=1 _AMD64_ AMD64)
        target_compile_options(winbridge_drv PRIVATE /kernel /GS- /W4)
    else()
        target_compile_definitions(winbridge_drv PRIVATE WB_HAS_WDK=1 _X86_ i386)
        target_compile_options(winbridge_drv PRIVATE /kernel /Gz /GS- /W4)
    endif()
    target_link_options(winbridge_drv PRIVATE
        /DRIVER /NODEFAULTLIB /SUBSYSTEM:NATIVE /ENTRY:DriverEntry /INTEGRITYCHECK /MANIFEST:NO
    )
    target_link_libraries(winbridge_drv PRIVATE "${WDK_KM_LIB_DIR}/ntoskrnl.lib" "${WDK_KM_LIB_DIR}/hal.lib")
else()
    message(STATUS "WDK not installed — building winbridge_drv_verify object with /kernel + km_compat.h ABI verification")
    add_library(winbridge_drv_verify OBJECT src/driver/winbridge_drv.c)
    target_include_directories(winbridge_drv_verify PRIVATE "${CMAKE_SOURCE_DIR}/include")
    target_compile_definitions(winbridge_drv_verify PRIVATE WB_HAS_WDK=0)
    if(MSVC)
        target_compile_options(winbridge_drv_verify PRIVATE /kernel /GS- /W4)
    endif()
endif()

# Copy INF alongside binaries
configure_file(src/driver/winbridge.inf "${WB_BIN_DIR}/winbridge.inf" COPYONLY)

# =============================================================================
# 4. Shared Tools Static Library (PE Compatibility Scanner + Config Registry)
# =============================================================================
add_library(wb_tools_common STATIC
    src/tools/pe_scanner/wb_pe_scanner.cpp
    src/tools/common/wb_config_store.cpp
    src/tools/common/wb_apiset_peb.cpp
    src/tools/common/wb_autobridge.cpp
)
target_include_directories(wb_tools_common PUBLIC "${CMAKE_SOURCE_DIR}/include" "${CMAKE_SOURCE_DIR}/src/tools")
target_link_libraries(wb_tools_common PUBLIC advapi32.lib shlwapi.lib)

# =============================================================================
# 5. Native Tools: Portable Runner, CLI, Zero-Bloat Win32 GUI, Shell Extension
# =============================================================================
add_executable(winbridge-run src/tools/runner/winbridge_run.cpp)
target_link_libraries(winbridge-run PRIVATE wb_tools_common wb_loader advapi32.lib shell32.lib)

add_executable(winbridge-runw WIN32 src/tools/runner/winbridge_run.cpp)
target_compile_definitions(winbridge-runw PRIVATE WB_WINDOWLESS_RUNNER=1)
target_link_libraries(winbridge-runw PRIVATE wb_tools_common wb_loader advapi32.lib shell32.lib)

add_executable(WinBridgeGuard WIN32 src/tools/guard/winbridge_guard.cpp)
target_link_libraries(WinBridgeGuard PRIVATE wb_tools_common advapi32.lib)

add_executable(winbridge-cli src/tools/cli/winbridge_cli.cpp)
target_link_libraries(winbridge-cli PRIVATE wb_tools_common wb_loader wb_crypto_net advapi32.lib shell32.lib)

add_executable(WinBridgeMgr WIN32
    src/tools/gui/winbridge_mgr.cpp
    src/tools/gui/winbridge_mgr.rc
)
target_link_libraries(WinBridgeMgr PRIVATE
    wb_tools_common wb_loader wb_crypto_net
    comctl32.lib comdlg32.lib shell32.lib advapi32.lib gdi32.lib gdiplus.lib dwmapi.lib user32.lib
)

# 10-Step Fullscreen Liquid Glass Setup Wizard (Ultra-Lightweight Native WebView2 Host)
add_executable(WinBridgeSetup WIN32
    src/tools/setup/winbridge_setup.cpp
    src/tools/setup/winbridge_setup.rc
)
target_link_libraries(WinBridgeSetup PRIVATE
    wb_tools_common wb_loader wb_crypto_net
    ole32.lib uuid.lib shell32.lib advapi32.lib user32.lib gdi32.lib ws2_32.lib shlwapi.lib
)

add_library(wb_shellex SHARED
    src/tools/shellex/wb_shellex.cpp
    src/tools/shellex/wb_shellex.def
)
set_target_properties(wb_shellex PROPERTIES PREFIX "")
target_link_libraries(wb_shellex PRIVATE wb_tools_common comctl32.lib shell32.lib ole32.lib uuid.lib advapi32.lib user32.lib)

# =============================================================================
# 6. Automated Verification & Test Suite
# =============================================================================
enable_testing()

add_executable(test_target_app tests/test_target_app.cpp)
target_link_libraries(test_target_app PRIVATE kernel32.lib ntdll.lib)

add_executable(test_winbridge_core tests/test_winbridge_core.cpp)
target_link_libraries(test_winbridge_core PRIVATE
    wb_tools_common wb_loader wb_ntdll wb_kernel wb_user wb_com_winrt wb_crypto_net wb_dx wb_d2d_dwrite
    ntdll.lib kernel32.lib user32.lib ole32.lib bcrypt.lib dxgi.lib d2d1.lib dwrite.lib ws2_32.lib
)
add_dependencies(test_winbridge_core test_target_app winbridge-run winbridge-runw WinBridgeGuard winbridge-cli WinBridgeSetup)

add_test(NAME WinBridgeCoreAndEndToEnd COMMAND test_winbridge_core)
set_tests_properties(WinBridgeCoreAndEndToEnd PROPERTIES WORKING_DIRECTORY "${WB_BIN_DIR}")
