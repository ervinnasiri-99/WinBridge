/*
 * WinBridge — 2026 Root CA Store Audit & TLS 1.2/1.3 Schannel Helper
 * Author: Ervin (2026) | License: MIT
 */

#include <windows.h>
#include <wincrypt.h>
#include <string.h>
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
                if (wcsstr(nameBuf, L"ISRG Root X1"))       outAudit->has_isrg_root_x1 = 1;
                if (wcsstr(nameBuf, L"DigiCert Global Root G2")) outAudit->has_digicert_root_g2 = 1;
                if (wcsstr(nameBuf, L"GTS Root R1"))        outAudit->has_gts_root_r1 = 1;
                if (wcsstr(nameBuf, L"GlobalSign"))         outAudit->has_globalsign_r46 = 1;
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
