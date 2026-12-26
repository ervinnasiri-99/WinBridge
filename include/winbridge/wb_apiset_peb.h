#pragma once
/*
 * WinBridge v2.0 — In-Memory PEB->ApiSetMap Expander (Win7 v2 & Win8.1 v4)
 * Author: Ervin (2026) | License: MIT
 *
 * Synthesizes an expanded native-format API Set Schema table containing every
 * existing host entry PLUS all 891 Windows 10 ApiSet v6 contracts, and swaps
 * PEB->ApiSetMap inside a suspended child process before ntdll!LdrInitializeThunk
 * resolves static imports (eliminating 0xC0000135 for all Win10 api-ms-win-* DLLs).
 */

#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>

namespace winbridge {

/* Build a standalone ApiSetMap binary blob for schemaVer == 2 (Win7) or 4 (Win8.1).
 * If existingMap != nullptr, merges all existing native entries first (preserving
 * host overrides) and adds every missing Windows 10 contract from wb_apiset_v6_full.h. */
bool BuildExpandedApiSetMap(
    uint32_t schemaVer,
    const uint8_t* existingMap,
    size_t existingSize,
    std::vector<uint8_t>& outBuf,
    size_t* outTotalEntries = nullptr,
    size_t* outAddedEntries = nullptr
);

/* Verify binary-search lookup inside a serialized v2 or v4 ApiSetMap buffer. */
bool LookupApiSetInBuffer(
    const uint8_t* mapBuf,
    size_t mapSize,
    const wchar_t* apiSetDllOrContract,
    std::wstring& outHostDll
);

/* Read suspended target process's PEB->ApiSetMap, expand it with all missing Win10
 * contracts (no-op on native Win10/11 schema v6), allocate in remote process, and
 * atomically swap PEB->ApiSetMap before main thread resumes. */
bool ExpandRemotePebApiSetMap(
    HANDLE hProcess,
    bool trace,
    size_t* outAdded = nullptr
);

} // namespace winbridge
