#pragma once
/*
 * WinBridge — 2026 Root CA Store & TLS 1.2/1.3 Schannel Audit API
 * Author: Ervin (2026) | License: MIT
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct WB_CERT_AUDIT {
    uint32_t total_root_certs;
    uint32_t has_isrg_root_x1;       /* Let's Encrypt ISRG Root X1 */
    uint32_t has_digicert_root_g2;   /* DigiCert Global Root G2 */
    uint32_t has_gts_root_r1;        /* Google Trust Services GTS Root R1 */
    uint32_t has_globalsign_r46;     /* GlobalSign Root R46 / R3 */
    uint32_t tls12_schannel_enabled; /* Registry DefaultSecureProtocols / TLS 1.2 */
    uint32_t tls13_capable;          /* WinBridge TLS bridge armed */
} WB_CERT_AUDIT;

int __cdecl WbInspectRootCaStore(WB_CERT_AUDIT* outAudit);
int __cdecl WbConfigureTls12Defaults(void);
int __cdecl WbSyncRootCaStore(int* outInstalledCount, int* outTlsConfigured);

#ifdef __cplusplus
}
#endif
