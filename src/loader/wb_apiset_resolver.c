/*
 * WinBridge — Virtual Windows 10/11 API Set Schema v6 Resolver
 * Author: Ervin (2026) | License: MIT
 *
 * Strips -lX-Y-Z contract version suffixes and resolves api-ms-win-* /
 * ext-ms-win-* imports using the active OS-Delta mode (Win7 vs Win8.1).
 */

#include "wb_loader_internal.h"
#include "winbridge/wb_apiset_v6_full.h"

static void WbNormalizeApiSetName(const wchar_t* input, wchar_t* outNorm, size_t outChars) {
    size_t i = 0;
    size_t len = WbWcsLen(input);
    while (i < len && i + 1 < outChars) {
        outNorm[i] = WbToLowerW(input[i]);
        ++i;
    }
    outNorm[i] = L'\0';

    /* Strip trailing ".dll" if present */
    if (i > 4 && WbWcsICmp(outNorm + i - 4, L".dll") == 0) {
        outNorm[i - 4] = L'\0';
        i -= 4;
    }

    /* Strip trailing "-l<major>-<minor>-<rev>" contract suffix (scan backwards for "-l") */
    for (size_t pos = i; pos > 2; --pos) {
        if (outNorm[pos - 2] == L'-' && outNorm[pos - 1] == L'l' &&
            outNorm[pos] >= L'0' && outNorm[pos] <= L'9') {
            outNorm[pos - 2] = L'\0';
            break;
        }
    }
}

WB_LOADER_API int __stdcall WbResolveApiSetW(const wchar_t* apiSetName, wchar_t* outTargetDll, uint32_t outChars) {
    if (!apiSetName || !outTargetDll || outChars == 0) return 0;

    if (WbWcsNICmp(apiSetName, L"api-ms-", 7) != 0 &&
        WbWcsNICmp(apiSetName, L"ext-ms-", 7) != 0) {
        return 0;
    }

    uint32_t deltaMask = WbGetActiveDeltaMask();
    int useWin7Map = (deltaMask & WB_DELTA_NT61_TO_63) != 0;

    /* 1. Exact binary search across all 891 empirical Windows 10 ApiSet v6 contracts */
    wchar_t fullClean[160];
    size_t flen = 0;
    while (apiSetName[flen] != L'\0' && flen + 1 < 160) {
        fullClean[flen] = WbToLowerW(apiSetName[flen]);
        ++flen;
    }
    fullClean[flen] = L'\0';
    if (flen > 4 && WbWcsICmp(fullClean + flen - 4, L".dll") == 0) {
        fullClean[flen - 4] = L'\0';
    }
    {
        int lo = 0, hi = (int)WB_APISET_V6_FULL_COUNT - 1;
        while (lo <= hi) {
            int mid = lo + (hi - lo) / 2;
            int cmp = WbWcsICmp(fullClean, g_WbApiSetV6Full[mid].name);
            if (cmp == 0) {
                WbWcsCopy(outTargetDll, outChars, useWin7Map ? g_WbApiSetV6Full[mid].win7_target : g_WbApiSetV6Full[mid].win81_target);
                return 1;
            }
            if (cmp < 0) hi = mid - 1;
            else lo = mid + 1;
        }
    }

    /* 2. Fallback: longest-prefix match (covers future Win11 -l2-x-x contract bumps) */
    wchar_t norm[160];
    WbNormalizeApiSetName(apiSetName, norm, 160);

    /* Longest-prefix match so specific sets (e.g., api-ms-win-core-winrt-string) win over api-ms-win-core-winrt */
    const WB_APISET_ENTRY* best = NULL;
    size_t bestLen = 0;

    for (size_t i = 0; i < WB_APISET_TABLE_COUNT; ++i) {
        const wchar_t* pfx = g_WbApiSetTable[i].prefix;
        size_t pfxLen = WbWcsLen(pfx);
        if (WbWcsNICmp(norm, pfx, pfxLen) == 0 && pfxLen > bestLen) {
            best = &g_WbApiSetTable[i];
            bestLen = pfxLen;
        }
    }

    if (!best) return 0;

    const wchar_t* chosen = useWin7Map ? best->win7_target : best->win81_target;
    WbWcsCopy(outTargetDll, outChars, chosen);
    return 1;
}

WB_LOADER_API int __stdcall WbQueryApiSetPresenceW(const wchar_t* apiSetName) {
    wchar_t resolved[128];
    return WbResolveApiSetW(apiSetName, resolved, 128);
}
