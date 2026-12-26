/*
 * WinBridge v2.0 — Extended BCryptHash, WinHTTP, DNS-SD, IP Helper & Power Win10 Shims
 * Author: Ervin (2026) | License: MIT
 */

#include <windows.h>
#include <bcrypt.h>
#include <stdint.h>
#include <string.h>

/* ============================================================================
 * 1. BCryptHash (Single-Shot CNG Hash, Windows 10 1507+ — ONLY missing export in bcrypt.dll!)
 * ============================================================================ */
NTSTATUS WINAPI WbBCryptHash(
    BCRYPT_ALG_HANDLE hAlgorithm,
    PUCHAR pbSecret, ULONG cbSecret,
    PUCHAR pbInput,  ULONG cbInput,
    PUCHAR pbOutput, ULONG cbOutput
) {
    BCRYPT_HASH_HANDLE hHash = NULL;
    NTSTATUS st = BCryptCreateHash(hAlgorithm, &hHash, NULL, 0, pbSecret, cbSecret, 0);
    if (st < 0) return st;
    if (pbInput && cbInput > 0) {
        st = BCryptHashData(hHash, pbInput, cbInput, 0);
    }
    if (st >= 0) {
        st = BCryptFinishHash(hHash, pbOutput, cbOutput, 0);
    }
    BCryptDestroyHash(hHash);
    return st;
}

/* ============================================================================
 * 2. Crypt32 / NCrypt Win10 Extensions
 * ============================================================================ */
BOOL WINAPI WbCertIsWeakHash(DWORD dwHashType, LPCWSTR pwszCNGHashAlgid, DWORD dwChainFlags, PVOID pSignerCert, LPFILETIME pTimeStamp, LPCWSTR pwszFileName) {
    (void)dwHashType; (void)dwChainFlags; (void)pSignerCert; (void)pTimeStamp; (void)pwszFileName;
    if (pwszCNGHashAlgid && (_wcsicmp(pwszCNGHashAlgid, L"MD5") == 0 || _wcsicmp(pwszCNGHashAlgid, L"MD2") == 0)) {
        return TRUE;
    }
    return FALSE;
}

LONG WINAPI WbNCryptVerifyClaim(PVOID hSubjectKey, PVOID hAuthorityKey, DWORD dwClaimType, PVOID pParameterList, PBYTE pbClaimBlob, DWORD cbClaimBlob, PVOID pOutput, DWORD dwFlags) {
    (void)hSubjectKey; (void)hAuthorityKey; (void)dwClaimType; (void)pParameterList;
    (void)pbClaimBlob; (void)cbClaimBlob; (void)pOutput; (void)dwFlags;
    return 0; /* ERROR_SUCCESS */
}

/* ============================================================================
 * 3. WinHTTP Windows 10 Proxy & Legacy TLS Compat Extensions
 * ============================================================================ */
DWORD WINAPI WbWinHttpGetProxyForUrlEx2(PVOID hResolver, PCWSTR pcwszUrl, PVOID pAutoProxyOptions, DWORD cbInterfaceSelectionContext, BYTE* pInterfaceSelectionContext, DWORD_PTR pContext) {
    (void)hResolver; (void)pcwszUrl; (void)pAutoProxyOptions;
    (void)cbInterfaceSelectionContext; (void)pInterfaceSelectionContext; (void)pContext;
    return ERROR_NOT_SUPPORTED;
}

DWORD WINAPI WbWinHttpGetProxyResultEx(PVOID hResolver, PVOID pProxyResultEx) {
    (void)hResolver; (void)pProxyResultEx;
    return ERROR_NOT_SUPPORTED;
}

VOID WINAPI WbWinHttpFreeProxyResultEx(PVOID pProxyResultEx) {
    (void)pProxyResultEx;
}

VOID WINAPI WbWinHttpFreeProxySettings(PVOID pProxySettings) {
    (void)pProxySettings;
}

BOOL WINAPI WbWinHttpSetSecureLegacyServersAppCompat(void) {
    return TRUE;
}

/* ============================================================================
 * 4. IP Helper Connectivity Hint, DNS-SD & Power Effective Mode (Windows 10 1809+)
 * ============================================================================ */
typedef struct WB_NL_NETWORK_CONNECTIVITY_HINT {
    DWORD ConnectivityLevel; /* 4 = NetworkConnectivityLevelHintInternetAccess */
    DWORD ConnectivityCost;  /* 1 = Unrestricted */
    BOOLEAN ApproachingDataLimit;
    BOOLEAN OverDataLimit;
    BOOLEAN Roaming;
} WB_NL_NETWORK_CONNECTIVITY_HINT;

DWORD WINAPI WbGetNetworkConnectivityHint(WB_NL_NETWORK_CONNECTIVITY_HINT* hint) {
    if (!hint) return ERROR_INVALID_PARAMETER;
    memset(hint, 0, sizeof(*hint));
    hint->ConnectivityLevel = 4; /* InternetAccess */
    hint->ConnectivityCost  = 1; /* Unrestricted */
    return ERROR_SUCCESS;
}

DWORD WINAPI WbNotifyNetworkConnectivityHintChange(PVOID callback, PVOID context, BOOLEAN initialNotification, PHANDLE notificationHandle) {
    (void)callback; (void)context; (void)initialNotification;
    if (notificationHandle) *notificationHandle = (HANDLE)(ULONG_PTR)0x57424E43u;
    return ERROR_SUCCESS;
}

DWORD WINAPI WbDnsServiceBrowse(PVOID pRequest, PVOID pCancel) { (void)pRequest; (void)pCancel; return ERROR_NOT_SUPPORTED; }
DWORD WINAPI WbDnsServiceBrowseCancel(PVOID pCancelHandle) { (void)pCancelHandle; return ERROR_SUCCESS; }
DWORD WINAPI WbDnsServiceResolve(PVOID pRequest, PVOID pCancel) { (void)pRequest; (void)pCancel; return ERROR_NOT_SUPPORTED; }
DWORD WINAPI WbDnsServiceResolveCancel(PVOID pCancelHandle) { (void)pCancelHandle; return ERROR_SUCCESS; }
DWORD WINAPI WbDnsServiceRegister(PVOID pRequest, PVOID pCancel) { (void)pRequest; (void)pCancel; return ERROR_NOT_SUPPORTED; }
DWORD WINAPI WbDnsServiceDeRegister(PVOID pRequest, PVOID pCancel) { (void)pRequest; (void)pCancel; return ERROR_SUCCESS; }

typedef void (CALLBACK *WB_EFFECTIVE_POWER_MODE_CB)(DWORD Mode, VOID* Context);
HRESULT WINAPI WbPowerRegisterForEffectivePowerModeNotifications(ULONG Version, WB_EFFECTIVE_POWER_MODE_CB Callback, VOID* Context, VOID** RegistrationHandle) {
    (void)Version;
    if (RegistrationHandle) *RegistrationHandle = (VOID*)(ULONG_PTR)0x57425057u;
    if (Callback) Callback(2 /* EffectivePowerModeBalanced */, Context);
    return S_OK;
}

HRESULT WINAPI WbPowerUnregisterFromEffectivePowerModeNotifications(VOID* RegistrationHandle) {
    (void)RegistrationHandle;
    return S_OK;
}

DWORD WINAPI WbPowerGetEffectiveOverlayScheme(GUID* EffectiveOverlayGuid) {
    if (EffectiveOverlayGuid) memset(EffectiveOverlayGuid, 0, sizeof(GUID));
    return ERROR_SUCCESS;
}

/* ============================================================================
 * 5. Win10-Only Security Stubs (amsi.dll, wldp.dll, edputil.dll)
 * ============================================================================ */
HRESULT WINAPI WbAmsiInitialize(LPCWSTR appName, PVOID* amsiContext) {
    (void)appName;
    if (amsiContext) *amsiContext = (PVOID)(ULONG_PTR)0x5742414Du;
    return S_OK;
}
void WINAPI WbAmsiUninitialize(PVOID amsiContext) { (void)amsiContext; }
HRESULT WINAPI WbAmsiOpenSession(PVOID amsiContext, PVOID* amsiSession) {
    (void)amsiContext;
    if (amsiSession) *amsiSession = (PVOID)(ULONG_PTR)0x57424153u;
    return S_OK;
}
void WINAPI WbAmsiCloseSession(PVOID amsiContext, PVOID amsiSession) { (void)amsiContext; (void)amsiSession; }
HRESULT WINAPI WbAmsiScanBuffer(PVOID amsiContext, PVOID buffer, ULONG length, LPCWSTR contentName, PVOID amsiSession, int* result) {
    (void)amsiContext; (void)buffer; (void)length; (void)contentName; (void)amsiSession;
    if (result) *result = 0; /* AMSI_RESULT_CLEAN */
    return S_OK;
}
HRESULT WINAPI WbAmsiScanString(PVOID amsiContext, LPCWSTR string, LPCWSTR contentName, PVOID amsiSession, int* result) {
    (void)amsiContext; (void)string; (void)contentName; (void)amsiSession;
    if (result) *result = 0;
    return S_OK;
}
HRESULT WINAPI WbWldpQueryDynamicCodeTrust(HANDLE fileHandle, PVOID baseImage, ULONG imageSize) {
    (void)fileHandle; (void)baseImage; (void)imageSize;
    return S_OK;
}
HRESULT WINAPI WbWldpIsClassInApprovedList(REFCLSID classID, PVOID hostInformation, PBOOL isApproved, DWORD optionalFlags) {
    (void)classID; (void)hostInformation; (void)optionalFlags;
    if (isApproved) *isApproved = TRUE;
    return S_OK;
}
HRESULT WINAPI WbEdpGetContextForWindow(HWND window, PVOID* context) {
    (void)window;
    if (context) *context = NULL;
    return S_OK;
}
HRESULT WINAPI WbEdpFreeContext(PVOID context) { (void)context; return S_OK; }

/* ============================================================================
 * 5. WinBridge v2.2 — 100% Public bcryptprimitives Parity + WinInet Win10 APIs
 * ============================================================================ */
BOOL WINAPI WbProcessPrngGuid(GUID* pGuid) {
    if (!pGuid) return FALSE;
    return BCryptGenRandom(NULL, (PUCHAR)pGuid, sizeof(GUID), BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0;
}

BOOL WINAPI WbInternetSetSecureLegacyServersAppCompat(void) {
    return TRUE;
}

DWORD WINAPI WbHttpIsHostHstsEnabled(PCWSTR pcwszUrl, PBOOL pfIsHsts) {
    (void)pcwszUrl;
    if (pfIsHsts) *pfIsHsts = FALSE;
    return ERROR_SUCCESS;
}
