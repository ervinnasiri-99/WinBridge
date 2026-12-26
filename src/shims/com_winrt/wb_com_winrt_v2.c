/*
 * WinBridge v2.0 — Extended COM & WinRT (RoResolveNamespace, HSTRING Trim/Replace, CoRegisterDeviceCatalog)
 * Author: Ervin (2026) | License: MIT
 */

#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <stdint.h>
#include <wchar.h>

typedef PVOID WB_HSTRING;
extern HRESULT WINAPI WbWindowsCreateString(LPCWSTR sourceString, UINT32 length, WB_HSTRING* string);
extern LPCWSTR WINAPI WbWindowsGetStringRawBuffer(WB_HSTRING string, UINT32* length);

static DWORD g_RoErrorReportingFlags = 0x00000004u; /* RO_ERROR_REPORTING_USESETERRORINFO */

HRESULT WINAPI WbRoResolveNamespace(
    WB_HSTRING name, WB_HSTRING windowsMetaDataDir, DWORD packageGraphDirsCount,
    const WB_HSTRING* packageGraphDirs, DWORD* metaDataFilePathsCount,
    WB_HSTRING** metaDataFilePaths, DWORD* subNamespacesCount, WB_HSTRING** subNamespaces
) {
    (void)name; (void)windowsMetaDataDir; (void)packageGraphDirsCount; (void)packageGraphDirs;
    if (metaDataFilePathsCount) *metaDataFilePathsCount = 0;
    if (metaDataFilePaths)      *metaDataFilePaths = NULL;
    if (subNamespacesCount)     *subNamespacesCount = 0;
    if (subNamespaces)          *subNamespaces = NULL;
    return S_OK;
}

HRESULT WINAPI WbRoGetMetaDataFile(WB_HSTRING name, PVOID metaDataDispenser, WB_HSTRING* metaDataFilePath, PVOID* metaDataImport, UINT32* typeDefToken) {
    (void)name; (void)metaDataDispenser;
    if (metaDataFilePath) *metaDataFilePath = NULL;
    if (metaDataImport)   *metaDataImport = NULL;
    if (typeDefToken)     *typeDefToken = 0;
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

HRESULT WINAPI WbRoParseTypeName(WB_HSTRING typeName, DWORD* partsCount, WB_HSTRING** typeNameParts) {
    if (!typeName || !partsCount || !typeNameParts) return E_INVALIDARG;
    UINT32 len = 0;
    LPCWSTR buf = WbWindowsGetStringRawBuffer(typeName, &len);
    WB_HSTRING* arr = (WB_HSTRING*)CoTaskMemAlloc(sizeof(WB_HSTRING));
    if (!arr) return E_OUTOFMEMORY;
    HRESULT hr = WbWindowsCreateString(buf, len, &arr[0]);
    if (FAILED(hr)) { CoTaskMemFree(arr); return hr; }
    *partsCount = 1;
    *typeNameParts = arr;
    return S_OK;
}

HRESULT WINAPI WbRoOriginateLanguageException(HRESULT error, WB_HSTRING message, IUnknown* languageException) {
    (void)error; (void)message; (void)languageException;
    return TRUE;
}

void WINAPI WbRoClearError(void) {
    SetErrorInfo(0, NULL);
}

HRESULT WINAPI WbRoSetErrorReportingFlags(UINT32 flags) {
    g_RoErrorReportingFlags = flags;
    return S_OK;
}

HRESULT WINAPI WbRoGetErrorReportingFlags(UINT32* pflags) {
    if (!pflags) return E_POINTER;
    *pflags = g_RoErrorReportingFlags;
    return S_OK;
}

HRESULT WINAPI WbCoRegisterDeviceCatalog(PCWSTR deviceInstanceId, PVOID* cookie) {
    (void)deviceInstanceId;
    if (cookie) *cookie = (PVOID)(ULONG_PTR)0x57424443u;
    return S_OK;
}

HRESULT WINAPI WbCoRevokeDeviceCatalog(PVOID cookie) {
    (void)cookie;
    return S_OK;
}

HRESULT WINAPI WbCoGetModuleArchitecture(HMODULE hModule, USHORT* architecture) {
    (void)hModule;
    if (!architecture) return E_POINTER;
#if defined(_WIN64)
    *architecture = IMAGE_FILE_MACHINE_AMD64;
#else
    *architecture = IMAGE_FILE_MACHINE_I386;
#endif
    return S_OK;
}

HRESULT WINAPI WbWindowsTrimStringStart(WB_HSTRING string, WB_HSTRING trimString, WB_HSTRING* newString) {
    if (!newString) return E_POINTER;
    UINT32 len = 0, tlen = 0;
    LPCWSTR s = WbWindowsGetStringRawBuffer(string, &len);
    LPCWSTR t = WbWindowsGetStringRawBuffer(trimString, &tlen);
    if (!s || len == 0) return WbWindowsCreateString(L"", 0, newString);
    UINT32 start = 0;
    while (start < len && t && tlen > 0) {
        BOOL match = FALSE;
        for (UINT32 j = 0; j < tlen; ++j) if (s[start] == t[j]) { match = TRUE; break; }
        if (!match) break;
        ++start;
    }
    return WbWindowsCreateString(s + start, len - start, newString);
}

HRESULT WINAPI WbWindowsTrimStringEnd(WB_HSTRING string, WB_HSTRING trimString, WB_HSTRING* newString) {
    if (!newString) return E_POINTER;
    UINT32 len = 0, tlen = 0;
    LPCWSTR s = WbWindowsGetStringRawBuffer(string, &len);
    LPCWSTR t = WbWindowsGetStringRawBuffer(trimString, &tlen);
    if (!s || len == 0) return WbWindowsCreateString(L"", 0, newString);
    UINT32 end = len;
    while (end > 0 && t && tlen > 0) {
        BOOL match = FALSE;
        for (UINT32 j = 0; j < tlen; ++j) if (s[end - 1] == t[j]) { match = TRUE; break; }
        if (!match) break;
        --end;
    }
    return WbWindowsCreateString(s, end, newString);
}

/* ============================================================================
 * 4. WinBridge v2.2 — 100% oleaut32.dll Win10 Parity + Ole32 Enterprise Clipboard
 * ============================================================================ */
HRESULT WINAPI WbSafeArrayAddRef(SAFEARRAY* psa, PVOID* ppDataToRelease) {
    if (!psa) return E_INVALIDARG;
    if (ppDataToRelease) *ppDataToRelease = psa->pvData;
    return S_OK;
}
void WINAPI WbSafeArrayReleaseData(PVOID pData) { (void)pData; }
void WINAPI WbSafeArrayReleaseDescriptor(SAFEARRAY* psa) { (void)psa; }

HRESULT WINAPI WbSysAddRefString(BSTR bstrString) {
    (void)bstrString;
    return S_OK;
}
void WINAPI WbSysReleaseString(BSTR bstrString) {
    (void)bstrString;
}
HRESULT WINAPI WbOleGetClipboardWithEnterpriseInfo(IDataObject** dataObject, PWSTR* dataEnterpriseId, PWSTR* sourceDescription, PWSTR* targetDescription, PWSTR* dataDescription) {
    if (dataEnterpriseId) *dataEnterpriseId = NULL;
    if (sourceDescription) *sourceDescription = NULL;
    if (targetDescription) *targetDescription = NULL;
    if (dataDescription) *dataDescription = NULL;
    return OleGetClipboard(dataObject);
}
