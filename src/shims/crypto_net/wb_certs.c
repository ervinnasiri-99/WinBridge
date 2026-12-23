/*
 * WinBridge — 2026 Root CA Store Audit, Pinned Root Sync & TLS 1.2/1.3 Schannel Helper
 * Author: Ervin (2026) | License: MIT
 */

#include <windows.h>
#include <wincrypt.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <string.h>
#include <stdio.h>
#include "winbridge/wb_certs.h"
#include "winbridge/wb_common.h"

int __cdecl WbInspectRootCaStore(WB_CERT_AUDIT* outAudit) {
    if (!outAudit) return 0;
    memset(outAudit, 0, sizeof(*outAudit));
    outAudit->tls13_capable = 1; /* WinBridge crypto/TLS shim present */

    HCERTSTORE hStore = CertOpenSystemStoreW(0, L"ROOT");
    if (hStore) {
        PCCERT_CONTEXT pCert = NULL;
        wchar_t nameBuf[256];
        while ((pCert = CertEnumCertificatesInStore(hStore, pCert)) != NULL) {
            outAudit->total_root_certs++;
            if (CertGetNameStringW(pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, NULL, nameBuf, 256) > 1) {
                if (wcsstr(nameBuf, L"ISRG Root X1"))            outAudit->has_isrg_root_x1 = 1;
                if (wcsstr(nameBuf, L"DigiCert Global Root G2")) outAudit->has_digicert_root_g2 = 1;
                if (wcsstr(nameBuf, L"GTS Root R1"))             outAudit->has_gts_root_r1 = 1;
                if (wcsstr(nameBuf, L"GlobalSign"))              outAudit->has_globalsign_r46 = 1;
            }
        }
        CertCloseStore(hStore, 0);
    }

    /* Inspect Schannel TLS 1.2 client enablement (critical on Windows 7 SP1) */
    DWORD enabled = 0;
    DWORD cb = sizeof(enabled);
    if (RegGetValueW(HKEY_LOCAL_MACHINE,
            L"SYSTEM\\CurrentControlSet\\Control\\SecurityProviders\\SCHANNEL\\Protocols\\TLS 1.2\\Client",
            L"Enabled", RRF_RT_REG_DWORD, NULL, &enabled, &cb) == ERROR_SUCCESS) {
        outAudit->tls12_schannel_enabled = (enabled != 0) ? 1 : 0;
    } else {
        /* Default enabled on Win8.1+, needs explicit KB3140245/reg key on Win7 SP1 */
        outAudit->tls12_schannel_enabled = (WbGetHostOs() != WB_HOST_WIN7_SP1) ? 1 : 0;
    }
    return 1;
}

int __cdecl WbConfigureTls12Defaults(void) {
    HKEY hKey = NULL;
    DWORD disp = 0;
    LONG st = RegCreateKeyExW(
        HKEY_LOCAL_MACHINE,
        L"SYSTEM\\CurrentControlSet\\Control\\SecurityProviders\\SCHANNEL\\Protocols\\TLS 1.2\\Client",
        0, NULL, 0, KEY_WRITE, NULL, &hKey, &disp
    );
    if (st != ERROR_SUCCESS) return 0;

    DWORD one = 1, zero = 0;
    RegSetValueExW(hKey, L"Enabled", 0, REG_DWORD, (const BYTE*)&one, sizeof(one));
    RegSetValueExW(hKey, L"DisabledByDefault", 0, REG_DWORD, (const BYTE*)&zero, sizeof(zero));
    RegCloseKey(hKey);

    /* Also enable DefaultSecureProtocols = TLS 1.1 + TLS 1.2 (0xA00) for WinHTTP */
    if (RegCreateKeyExW(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Internet Settings\\WinHttp",
            0, NULL, 0, KEY_WRITE, NULL, &hKey, &disp) == ERROR_SUCCESS) {
        DWORD protos = 0x00000A00u;
        RegSetValueExW(hKey, L"DefaultSecureProtocols", 0, REG_DWORD, (const BYTE*)&protos, sizeof(protos));
        RegCloseKey(hKey);
    }
    WbLogEvent(WB_LOG_INFO, "wb_certs", "Configured Schannel TLS 1.2 + WinHTTP DefaultSecureProtocols");
    return 1;
}

typedef struct WB_PINNED_ROOT_CA {
    const char*    name;
    const wchar_t* host;
    const wchar_t* path;
    const char*    sha256_hex;
} WB_PINNED_ROOT_CA;

/* Official 2026 Root CAs with pinned SHA-256 thumbprints (tamper-proof bootstrap) */
static const WB_PINNED_ROOT_CA g_PinnedRoots[] = {
    {
        "ISRG Root X1",
        L"letsencrypt.org",
        L"/certs/isrgrootx1.der",
        "96BCEC06264976F37460779ACF28C5A7CFE8A3C0AAE11A8FFCEE05C0BDDF08C6"
    },
    {
        "Google GTS Root R1",
        L"pki.goog",
        L"/repo/certs/gtsr1.der",
        "D947432ABDE7B7FA90FC2E6B59101B1280E0E1C7E4E40FA3C6887FFF57A7F4CF"
    },
    {
        "DigiCert Global Root G2",
        L"cacerts.digicert.com",
        L"/DigiCertGlobalRootG2.crt",
        "CB3CCBB76031E5E0138F8DD39A23F9DE47FFC35E43C1144CEA27D46A5AB1CB5F"
    }
};

static int VerifyDerSha256(const BYTE* data, DWORD dataLen, const char* expectedHex) {
    BCRYPT_ALG_HANDLE hAlg = NULL;
    BCRYPT_HASH_HANDLE hHash = NULL;
    BYTE hash[32] = {0};
    int ok = 0;

    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, NULL, 0) == 0) {
        if (BCryptCreateHash(hAlg, &hHash, NULL, 0, NULL, 0, 0) == 0) {
            if (BCryptHashData(hHash, (PUCHAR)data, dataLen, 0) == 0 &&
                BCryptFinishHash(hHash, hash, sizeof(hash), 0) == 0) {
                char hex[65] = {0};
                for (int i = 0; i < 32; ++i) {
                    snprintf(hex + (i * 2), 3, "%02X", hash[i]);
                }
                if (_stricmp(hex, expectedHex) == 0) {
                    ok = 1;
                }
            }
            BCryptDestroyHash(hHash);
        }
        BCryptCloseAlgorithmProvider(hAlg, 0);
    }
    return ok;
}

static DWORD DownloadCertDer(const wchar_t* host, const wchar_t* path, BYTE* outBuf, DWORD maxLen) {
    HINTERNET hSession = WinHttpOpen(L"WinBridge-CertSync/0.3",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return 0;

    DWORD totalRead = 0;
    HINTERNET hConnect = WinHttpConnect(hSession, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (hConnect) {
        HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path, NULL,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        if (hRequest) {
            /* Legacy Win7/8.1 lacks these exact Root CAs to bootstrap HTTPS, so we allow
             * unknown CA ONLY here and cryptographically verify the exact pinned SHA-256
             * hash of the DER certificate before importing it into the Windows ROOT store. */
            DWORD secFlags = SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_CERT_DATE_INVALID;
            WinHttpSetOption(hRequest, WINHTTP_OPTION_SECURITY_FLAGS, &secFlags, sizeof(secFlags));

            DWORD protos = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_1;
            WinHttpSetOption(hSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &protos, sizeof(protos));

            if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                    WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                WinHttpReceiveResponse(hRequest, NULL)) {
                DWORD status = 0, statusSize = sizeof(status);
                WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                    WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX);
                if (status == 200) {
                    DWORD avail = 0;
                    while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                        if (totalRead + avail > maxLen) { totalRead = 0; break; }
                        DWORD got = 0;
                        if (!WinHttpReadData(hRequest, outBuf + totalRead, avail, &got)) {
                            totalRead = 0;
                            break;
                        }
                        totalRead += got;
                    }
                }
            }
            WinHttpCloseHandle(hRequest);
        }
        WinHttpCloseHandle(hConnect);
    }
    WinHttpCloseHandle(hSession);
    return totalRead;
}

int __cdecl WbSyncRootCaStore(int* outInstalledCount, int* outTlsConfigured) {
    int installed = 0;
    int tlsOk = WbConfigureTls12Defaults();

    /* Prefer LocalMachine\ROOT when elevated; fall back to CurrentUser\ROOT cleanly */
    HCERTSTORE hStore = CertOpenStore(
        CERT_STORE_PROV_SYSTEM_W, 0, 0,
        CERT_SYSTEM_STORE_LOCAL_MACHINE, L"ROOT"
    );
    if (!hStore) {
        hStore = CertOpenSystemStoreW(0, L"ROOT");
    }
    if (!hStore) {
        if (outInstalledCount) *outInstalledCount = 0;
        if (outTlsConfigured)  *outTlsConfigured = tlsOk;
        return 0;
    }

    BYTE derBuf[16384];
    size_t count = sizeof(g_PinnedRoots) / sizeof(g_PinnedRoots[0]);
    for (size_t i = 0; i < count; ++i) {
        DWORD derLen = DownloadCertDer(g_PinnedRoots[i].host, g_PinnedRoots[i].path, derBuf, sizeof(derBuf));
        if (derLen > 64 && VerifyDerSha256(derBuf, derLen, g_PinnedRoots[i].sha256_hex)) {
            if (CertAddEncodedCertificateToStore(
                    hStore, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING,
                    derBuf, derLen, CERT_STORE_ADD_REPLACE_EXISTING, NULL)) {
                installed++;
                WbLogEvent(WB_LOG_INFO, "wb_certs", "Pinned Root CA verified & installed into Windows ROOT store");
            }
        }
    }

    CertCloseStore(hStore, 0);
    if (outInstalledCount) *outInstalledCount = installed;
    if (outTlsConfigured)  *outTlsConfigured = tlsOk;
    return (installed > 0) ? 1 : 0;
}
