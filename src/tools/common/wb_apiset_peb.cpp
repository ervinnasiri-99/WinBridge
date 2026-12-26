/*
 * WinBridge v2.0 — In-Memory PEB->ApiSetMap Expander (Win7 v2 & Win8.1 v4)
 * Author: Ervin (2026) | License: MIT
 */

#include "winbridge/wb_apiset_peb.h"
#include "winbridge/wb_apiset_v6_full.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <map>

namespace winbridge {

#pragma pack(push, 1)
/* Windows 7 SP1 (NT 6.1) — ApiSet Schema v2 */
struct API_SET_VALUE_ENTRY_V2 {
    uint32_t NameOffset;
    uint32_t NameLength;
    uint32_t ValueOffset;
    uint32_t ValueLength;
};
struct API_SET_VALUE_ARRAY_V2 {
    uint32_t Count;
    /* followed by API_SET_VALUE_ENTRY_V2[Count] */
};
struct API_SET_NAMESPACE_ENTRY_V2 {
    uint32_t NameOffset;
    uint32_t NameLength;
    uint32_t DataOffset;
};
struct API_SET_NAMESPACE_ARRAY_V2 {
    uint32_t Version; /* 2 */
    uint32_t Count;
    /* followed by API_SET_NAMESPACE_ENTRY_V2[Count] */
};

/* Windows 8.1 (NT 6.3) — ApiSet Schema v4 */
struct API_SET_VALUE_ENTRY_V4 {
    uint32_t Flags;
    uint32_t NameOffset;
    uint32_t NameLength;
    uint32_t ValueOffset;
    uint32_t ValueLength;
};
struct API_SET_VALUE_ARRAY_V4 {
    uint32_t Flags;
    uint32_t Count;
    /* followed by API_SET_VALUE_ENTRY_V4[Count] */
};
struct API_SET_NAMESPACE_ENTRY_V4 {
    uint32_t Flags;
    uint32_t NameOffset;
    uint32_t NameLength;
    uint32_t AliasOffset;
    uint32_t AliasLength;
    uint32_t DataOffset;
};
struct API_SET_NAMESPACE_ARRAY_V4 {
    uint32_t Version; /* 4 */
    uint32_t Size;
    uint32_t Flags;
    uint32_t Count;
    /* followed by API_SET_NAMESPACE_ENTRY_V4[Count] */
};
#pragma pack(pop)

struct ValuePair {
    uint32_t     flags = 0;
    std::wstring aliasName; /* usually empty (default entry) */
    std::wstring hostValue; /* e.g. L"kernelbase.dll" */
};

struct ApiSetEntry {
    uint32_t               flags = 1; /* 1=sealed */
    std::wstring           strippedName; /* without "api-" / "ext-" and without ".dll" */
    std::wstring           aliasBase;    /* strippedName without trailing "-<rev>" */
    uint32_t               valFlags = 0;
    std::vector<ValuePair> values;
};

static std::wstring ToLowerW(std::wstring s) {
    for (auto& c : s) {
        if (c >= L'A' && c <= L'Z') c = (wchar_t)(c + (L'a' - L'A'));
    }
    return s;
}

static std::wstring StripPrefixAndDll(const std::wstring& raw) {
    std::wstring s = ToLowerW(raw);
    if (s.size() > 4 && s.compare(s.size() - 4, 4, L".dll") == 0) {
        s.resize(s.size() - 4);
    }
    if (s.rfind(L"api-", 0) == 0 || s.rfind(L"ext-", 0) == 0) {
        s = s.substr(4);
    }
    return s;
}

static std::wstring ComputeAliasBase(const std::wstring& stripped) {
    size_t dash = stripped.find_last_of(L'-');
    if (dash != std::wstring::npos && dash > 0) {
        return stripped.substr(0, dash);
    }
    return stripped;
}

static bool WcsLessCaseInsensitive(const std::wstring& a, const std::wstring& b) {
    size_t n = (a.size() < b.size()) ? a.size() : b.size();
    for (size_t i = 0; i < n; ++i) {
        wchar_t ca = (a[i] >= L'A' && a[i] <= L'Z') ? (wchar_t)(a[i] + 32) : a[i];
        wchar_t cb = (b[i] >= L'A' && b[i] <= L'Z') ? (wchar_t)(b[i] + 32) : b[i];
        if (ca != cb) return ca < cb;
    }
    return a.size() < b.size();
}

static void ParseExistingV4(const uint8_t* buf, size_t sz, std::map<std::wstring, ApiSetEntry>& outMap) {
    if (!buf || sz < sizeof(API_SET_NAMESPACE_ARRAY_V4)) return;
    const auto* hdr = reinterpret_cast<const API_SET_NAMESPACE_ARRAY_V4*>(buf);
    if (hdr->Version != 4) return;
    const auto* ents = reinterpret_cast<const API_SET_NAMESPACE_ENTRY_V4*>(buf + sizeof(API_SET_NAMESPACE_ARRAY_V4));
    for (uint32_t i = 0; i < hdr->Count; ++i) {
        if (sizeof(API_SET_NAMESPACE_ARRAY_V4) + (i + 1) * sizeof(API_SET_NAMESPACE_ENTRY_V4) > sz) break;
        const auto& e = ents[i];
        if (e.NameOffset + e.NameLength > sz) continue;
        ApiSetEntry item;
        item.flags = e.Flags;
        item.strippedName = ToLowerW(std::wstring(reinterpret_cast<const wchar_t*>(buf + e.NameOffset), e.NameLength / 2));
        if (e.AliasLength > 0 && e.AliasOffset + e.AliasLength <= sz) {
            item.aliasBase = ToLowerW(std::wstring(reinterpret_cast<const wchar_t*>(buf + e.AliasOffset), e.AliasLength / 2));
        } else {
            item.aliasBase = ComputeAliasBase(item.strippedName);
        }
        if (e.DataOffset + sizeof(API_SET_VALUE_ARRAY_V4) <= sz) {
            const auto* va = reinterpret_cast<const API_SET_VALUE_ARRAY_V4*>(buf + e.DataOffset);
            item.valFlags = va->Flags;
            const auto* ve = reinterpret_cast<const API_SET_VALUE_ENTRY_V4*>(buf + e.DataOffset + sizeof(API_SET_VALUE_ARRAY_V4));
            for (uint32_t j = 0; j < va->Count; ++j) {
                if (e.DataOffset + sizeof(API_SET_VALUE_ARRAY_V4) + (j + 1) * sizeof(API_SET_VALUE_ENTRY_V4) > sz) break;
                ValuePair vp;
                vp.flags = ve[j].Flags;
                if (ve[j].NameLength > 0 && ve[j].NameOffset + ve[j].NameLength <= sz) {
                    vp.aliasName.assign(reinterpret_cast<const wchar_t*>(buf + ve[j].NameOffset), ve[j].NameLength / 2);
                }
                if (ve[j].ValueLength > 0 && ve[j].ValueOffset + ve[j].ValueLength <= sz) {
                    vp.hostValue.assign(reinterpret_cast<const wchar_t*>(buf + ve[j].ValueOffset), ve[j].ValueLength / 2);
                }
                item.values.push_back(std::move(vp));
            }
        }
        outMap[item.strippedName] = std::move(item);
    }
}

static void ParseExistingV2(const uint8_t* buf, size_t sz, std::map<std::wstring, ApiSetEntry>& outMap) {
    if (!buf || sz < sizeof(API_SET_NAMESPACE_ARRAY_V2)) return;
    const auto* hdr = reinterpret_cast<const API_SET_NAMESPACE_ARRAY_V2*>(buf);
    if (hdr->Version != 2) return;
    const auto* ents = reinterpret_cast<const API_SET_NAMESPACE_ENTRY_V2*>(buf + sizeof(API_SET_NAMESPACE_ARRAY_V2));
    for (uint32_t i = 0; i < hdr->Count; ++i) {
        if (sizeof(API_SET_NAMESPACE_ARRAY_V2) + (i + 1) * sizeof(API_SET_NAMESPACE_ENTRY_V2) > sz) break;
        const auto& e = ents[i];
        if (e.NameOffset + e.NameLength > sz) continue;
        ApiSetEntry item;
        item.strippedName = ToLowerW(std::wstring(reinterpret_cast<const wchar_t*>(buf + e.NameOffset), e.NameLength / 2));
        item.aliasBase = ComputeAliasBase(item.strippedName);
        if (e.DataOffset + sizeof(API_SET_VALUE_ARRAY_V2) <= sz) {
            const auto* va = reinterpret_cast<const API_SET_VALUE_ARRAY_V2*>(buf + e.DataOffset);
            const auto* ve = reinterpret_cast<const API_SET_VALUE_ENTRY_V2*>(buf + e.DataOffset + sizeof(API_SET_VALUE_ARRAY_V2));
            for (uint32_t j = 0; j < va->Count; ++j) {
                if (e.DataOffset + sizeof(API_SET_VALUE_ARRAY_V2) + (j + 1) * sizeof(API_SET_VALUE_ENTRY_V2) > sz) break;
                ValuePair vp;
                if (ve[j].NameLength > 0 && ve[j].NameOffset + ve[j].NameLength <= sz) {
                    vp.aliasName.assign(reinterpret_cast<const wchar_t*>(buf + ve[j].NameOffset), ve[j].NameLength / 2);
                }
                if (ve[j].ValueLength > 0 && ve[j].ValueOffset + ve[j].ValueLength <= sz) {
                    vp.hostValue.assign(reinterpret_cast<const wchar_t*>(buf + ve[j].ValueOffset), ve[j].ValueLength / 2);
                }
                item.values.push_back(std::move(vp));
            }
        }
        outMap[item.strippedName] = std::move(item);
    }
}

static uint32_t AppendWStr(std::vector<uint8_t>& buf, const std::wstring& s) {
    /* Align to 4 bytes for clean Windows ntdll access */
    while (buf.size() & 3) buf.push_back(0);
    uint32_t off = (uint32_t)buf.size();
    if (!s.empty()) {
        size_t bytes = s.size() * sizeof(wchar_t);
        buf.resize(off + bytes);
        std::memcpy(buf.data() + off, s.data(), bytes);
    }
    /* NUL terminator padding (not counted in Length, matches Windows apisetschema.dll) */
    buf.push_back(0); buf.push_back(0);
    return off;
}

bool BuildExpandedApiSetMap(
    uint32_t schemaVer,
    const uint8_t* existingMap,
    size_t existingSize,
    std::vector<uint8_t>& outBuf,
    size_t* outTotalEntries,
    size_t* outAddedEntries
) {
    if (schemaVer != 2 && schemaVer != 4) return false;

    std::map<std::wstring, ApiSetEntry> merged;
    if (existingMap && existingSize > 0) {
        if (schemaVer == 4) ParseExistingV4(existingMap, existingSize, merged);
        else                ParseExistingV2(existingMap, existingSize, merged);
    }

    size_t added = 0;
    for (size_t i = 0; i < WB_APISET_V6_FULL_COUNT; ++i) {
        const auto& src = g_WbApiSetV6Full[i];
        std::wstring stripped = StripPrefixAndDll(src.name);
        if (stripped.empty()) continue;

        /* Windows 10 ApiSet v6 stores only the highest revision (e.g. -l1-2-3 covers -0,-1,-2,-3).
         * Windows 7 (v2) & Windows 8.1 (v4) match exact revision strings, so expand 0..maxRev! */
        int maxRev = -1;
        std::wstring basePrefix;
        size_t dash = stripped.find_last_of(L'-');
        if (dash != std::wstring::npos && dash + 2 == stripped.size() &&
            stripped[dash + 1] >= L'0' && stripped[dash + 1] <= L'9') {
            maxRev = (int)(stripped[dash + 1] - L'0');
            basePrefix = stripped.substr(0, dash + 1);
        }

        auto addVariant = [&](const std::wstring& variantName) {
            if (merged.find(variantName) != merged.end()) return; /* Keep native OS entry untouched */
            /* ntdll resolves PEB->ApiSetMap host targets via System32/AppDir (NOT PATH!).
             * Therefore NEVER put api-ms-win-crt-* (ucrtbase.dll) or wb_*.dll in PEB->ApiSetMap —
             * keep those resolving through win10_shims/ PATH & wb_loader! Only map native System32 hosts. */
            if (variantName.rfind(L"ms-win-crt-", 0) == 0) return;
            std::wstring hostTarget = (schemaVer == 2) ? src.win7_target : src.win81_target;
            if (hostTarget.rfind(L"wb_", 0) == 0 || _wcsicmp(hostTarget.c_str(), L"ucrtbase.dll") == 0) return;

            ApiSetEntry e;
            e.flags = (wcsncmp(src.name, L"ext-", 4) == 0) ? 1u : 3u;
            e.strippedName = variantName;
            e.aliasBase = ComputeAliasBase(variantName);
            ValuePair vp;
            vp.hostValue = hostTarget;
            e.values.push_back(std::move(vp));
            merged[variantName] = std::move(e);
            ++added;
        };

        if (maxRev >= 0) {
            for (int r = 0; r <= maxRev; ++r) {
                addVariant(basePrefix + std::to_wstring(r));
            }
        } else {
            addVariant(stripped);
        }
    }

    std::vector<const ApiSetEntry*> sorted;
    sorted.reserve(merged.size());
    for (const auto& kv : merged) sorted.push_back(&kv.second);
    std::sort(sorted.begin(), sorted.end(), [](const ApiSetEntry* a, const ApiSetEntry* b) {
        return WcsLessCaseInsensitive(a->strippedName, b->strippedName);
    });

    outBuf.clear();
    if (schemaVer == 4) {
        size_t hdrBytes = sizeof(API_SET_NAMESPACE_ARRAY_V4) + sorted.size() * sizeof(API_SET_NAMESPACE_ENTRY_V4);
        outBuf.assign(hdrBytes, 0);

        for (size_t i = 0; i < sorted.size(); ++i) {
            const ApiSetEntry* e = sorted[i];
            uint32_t nameOff  = AppendWStr(outBuf, e->strippedName);
            uint32_t aliasOff = AppendWStr(outBuf, e->aliasBase);

            while (outBuf.size() & 3) outBuf.push_back(0);
            uint32_t dataOff = (uint32_t)outBuf.size();
            size_t vaBytes = sizeof(API_SET_VALUE_ARRAY_V4) + e->values.size() * sizeof(API_SET_VALUE_ENTRY_V4);
            outBuf.resize(dataOff + vaBytes, 0);

            std::vector<uint32_t> vnOff(e->values.size(), 0);
            std::vector<uint32_t> vvOff(e->values.size(), 0);
            for (size_t j = 0; j < e->values.size(); ++j) {
                if (!e->values[j].aliasName.empty()) vnOff[j] = AppendWStr(outBuf, e->values[j].aliasName);
                if (!e->values[j].hostValue.empty()) vvOff[j] = AppendWStr(outBuf, e->values[j].hostValue);
            }

            auto* va = reinterpret_cast<API_SET_VALUE_ARRAY_V4*>(outBuf.data() + dataOff);
            va->Flags = e->valFlags;
            va->Count = (uint32_t)e->values.size();
            auto* ve = reinterpret_cast<API_SET_VALUE_ENTRY_V4*>(outBuf.data() + dataOff + sizeof(API_SET_VALUE_ARRAY_V4));
            for (size_t j = 0; j < e->values.size(); ++j) {
                ve[j].Flags       = e->values[j].flags;
                ve[j].NameOffset  = vnOff[j];
                ve[j].NameLength  = (uint32_t)(e->values[j].aliasName.size() * sizeof(wchar_t));
                ve[j].ValueOffset = vvOff[j];
                ve[j].ValueLength = (uint32_t)(e->values[j].hostValue.size() * sizeof(wchar_t));
            }

            auto* ne = reinterpret_cast<API_SET_NAMESPACE_ENTRY_V4*>(
                outBuf.data() + sizeof(API_SET_NAMESPACE_ARRAY_V4) + i * sizeof(API_SET_NAMESPACE_ENTRY_V4));
            ne->Flags       = e->flags;
            ne->NameOffset  = nameOff;
            ne->NameLength  = (uint32_t)(e->strippedName.size() * sizeof(wchar_t));
            ne->AliasOffset = aliasOff;
            ne->AliasLength = (uint32_t)(e->aliasBase.size() * sizeof(wchar_t));
            ne->DataOffset  = dataOff;
        }

        auto* hdr = reinterpret_cast<API_SET_NAMESPACE_ARRAY_V4*>(outBuf.data());
        hdr->Version = 4;
        hdr->Size    = (uint32_t)outBuf.size();
        hdr->Flags   = 0;
        hdr->Count   = (uint32_t)sorted.size();
    } else {
        /* Schema v2 (Windows 7 SP1) */
        size_t hdrBytes = sizeof(API_SET_NAMESPACE_ARRAY_V2) + sorted.size() * sizeof(API_SET_NAMESPACE_ENTRY_V2);
        outBuf.assign(hdrBytes, 0);

        for (size_t i = 0; i < sorted.size(); ++i) {
            const ApiSetEntry* e = sorted[i];
            uint32_t nameOff = AppendWStr(outBuf, e->strippedName);

            while (outBuf.size() & 3) outBuf.push_back(0);
            uint32_t dataOff = (uint32_t)outBuf.size();
            size_t vaBytes = sizeof(API_SET_VALUE_ARRAY_V2) + e->values.size() * sizeof(API_SET_VALUE_ENTRY_V2);
            outBuf.resize(dataOff + vaBytes, 0);

            std::vector<uint32_t> vnOff(e->values.size(), 0);
            std::vector<uint32_t> vvOff(e->values.size(), 0);
            for (size_t j = 0; j < e->values.size(); ++j) {
                if (!e->values[j].aliasName.empty()) vnOff[j] = AppendWStr(outBuf, e->values[j].aliasName);
                if (!e->values[j].hostValue.empty()) vvOff[j] = AppendWStr(outBuf, e->values[j].hostValue);
            }

            auto* va = reinterpret_cast<API_SET_VALUE_ARRAY_V2*>(outBuf.data() + dataOff);
            va->Count = (uint32_t)e->values.size();
            auto* ve = reinterpret_cast<API_SET_VALUE_ENTRY_V2*>(outBuf.data() + dataOff + sizeof(API_SET_VALUE_ARRAY_V2));
            for (size_t j = 0; j < e->values.size(); ++j) {
                ve[j].NameOffset  = vnOff[j];
                ve[j].NameLength  = (uint32_t)(e->values[j].aliasName.size() * sizeof(wchar_t));
                ve[j].ValueOffset = vvOff[j];
                ve[j].ValueLength = (uint32_t)(e->values[j].hostValue.size() * sizeof(wchar_t));
            }

            auto* ne = reinterpret_cast<API_SET_NAMESPACE_ENTRY_V2*>(
                outBuf.data() + sizeof(API_SET_NAMESPACE_ARRAY_V2) + i * sizeof(API_SET_NAMESPACE_ENTRY_V2));
            ne->NameOffset = nameOff;
            ne->NameLength = (uint32_t)(e->strippedName.size() * sizeof(wchar_t));
            ne->DataOffset = dataOff;
        }

        auto* hdr = reinterpret_cast<API_SET_NAMESPACE_ARRAY_V2*>(outBuf.data());
        hdr->Version = 2;
        hdr->Count   = (uint32_t)sorted.size();
    }

    if (outTotalEntries) *outTotalEntries = sorted.size();
    if (outAddedEntries) *outAddedEntries = added;
    return true;
}

bool LookupApiSetInBuffer(
    const uint8_t* mapBuf,
    size_t mapSize,
    const wchar_t* apiSetDllOrContract,
    std::wstring& outHostDll
) {
    if (!mapBuf || mapSize < 16 || !apiSetDllOrContract) return false;
    uint32_t ver = *reinterpret_cast<const uint32_t*>(mapBuf);
    std::wstring needle = StripPrefixAndDll(apiSetDllOrContract);
    if (needle.empty()) return false;

    if (ver == 4) {
        const auto* hdr = reinterpret_cast<const API_SET_NAMESPACE_ARRAY_V4*>(mapBuf);
        const auto* ents = reinterpret_cast<const API_SET_NAMESPACE_ENTRY_V4*>(mapBuf + sizeof(API_SET_NAMESPACE_ARRAY_V4));
        int lo = 0, hi = (int)hdr->Count - 1;
        while (lo <= hi) {
            int mid = lo + (hi - lo) / 2;
            const auto& e = ents[mid];
            std::wstring cur(reinterpret_cast<const wchar_t*>(mapBuf + e.NameOffset), e.NameLength / 2);
            if (_wcsicmp(needle.c_str(), cur.c_str()) == 0) {
                const auto* va = reinterpret_cast<const API_SET_VALUE_ARRAY_V4*>(mapBuf + e.DataOffset);
                if (va->Count > 0) {
                    const auto* ve = reinterpret_cast<const API_SET_VALUE_ENTRY_V4*>(mapBuf + e.DataOffset + sizeof(API_SET_VALUE_ARRAY_V4));
                    outHostDll.assign(reinterpret_cast<const wchar_t*>(mapBuf + ve[0].ValueOffset), ve[0].ValueLength / 2);
                    return true;
                }
                return false;
            }
            if (WcsLessCaseInsensitive(needle, cur)) hi = mid - 1;
            else lo = mid + 1;
        }
    } else if (ver == 2) {
        const auto* hdr = reinterpret_cast<const API_SET_NAMESPACE_ARRAY_V2*>(mapBuf);
        const auto* ents = reinterpret_cast<const API_SET_NAMESPACE_ENTRY_V2*>(mapBuf + sizeof(API_SET_NAMESPACE_ARRAY_V2));
        int lo = 0, hi = (int)hdr->Count - 1;
        while (lo <= hi) {
            int mid = lo + (hi - lo) / 2;
            const auto& e = ents[mid];
            std::wstring cur(reinterpret_cast<const wchar_t*>(mapBuf + e.NameOffset), e.NameLength / 2);
            if (_wcsicmp(needle.c_str(), cur.c_str()) == 0) {
                const auto* va = reinterpret_cast<const API_SET_VALUE_ARRAY_V2*>(mapBuf + e.DataOffset);
                if (va->Count > 0) {
                    const auto* ve = reinterpret_cast<const API_SET_VALUE_ENTRY_V2*>(mapBuf + e.DataOffset + sizeof(API_SET_VALUE_ARRAY_V2));
                    outHostDll.assign(reinterpret_cast<const wchar_t*>(mapBuf + ve[0].ValueOffset), ve[0].ValueLength / 2);
                    return true;
                }
                return false;
            }
            if (WcsLessCaseInsensitive(needle, cur)) hi = mid - 1;
            else lo = mid + 1;
        }
    }
    return false;
}

bool ExpandRemotePebApiSetMap(HANDLE hProcess, bool trace, size_t* outAdded) {
    if (outAdded) *outAdded = 0;
    if (!hProcess) return false;

    typedef struct _WB_PROCESS_BASIC_INFORMATION {
        PVOID     Reserved1;
        PVOID     PebBaseAddress;
        PVOID     Reserved2[2];
        ULONG_PTR UniqueProcessId;
        PVOID     Reserved3;
    } WB_PROCESS_BASIC_INFORMATION;

    typedef LONG (WINAPI *PFN_NtQueryInformationProcess)(HANDLE, ULONG, PVOID, ULONG, PULONG);
    auto pNtQip = reinterpret_cast<PFN_NtQueryInformationProcess>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess"));
    if (!pNtQip) return false;

    WB_PROCESS_BASIC_INFORMATION pbi = {};
    ULONG retLen = 0;
    if (pNtQip(hProcess, 0 /* ProcessBasicInformation */, &pbi, sizeof(pbi), &retLen) != 0 || !pbi.PebBaseAddress) {
        return false;
    }

    /* PEB->ApiSetMap offset: +0x68 on x64, +0x38 on x86 */
#if defined(_WIN64)
    constexpr SIZE_T kApiSetMapOffset = 0x68;
#else
    constexpr SIZE_T kApiSetMapOffset = 0x38;
#endif
    uintptr_t pebAddr = reinterpret_cast<uintptr_t>(pbi.PebBaseAddress);
    PVOID remoteApiSetPtr = nullptr;
    SIZE_T br = 0;
    if (!ReadProcessMemory(hProcess, reinterpret_cast<LPCVOID>(pebAddr + kApiSetMapOffset),
                           &remoteApiSetPtr, sizeof(remoteApiSetPtr), &br) || !remoteApiSetPtr) {
        return false;
    }

    uint32_t hdrPeek[4] = {};
    if (!ReadProcessMemory(hProcess, remoteApiSetPtr, hdrPeek, sizeof(hdrPeek), &br)) {
        return false;
    }

    uint32_t ver = hdrPeek[0];
    if (ver != 2 && ver != 4) {
        /* Already Windows 10/11 Schema v6 — no expansion needed! */
        return true;
    }

    size_t existingSz = (ver == 4 && hdrPeek[1] >= 16 && hdrPeek[1] <= 4 * 1024 * 1024)
        ? (size_t)hdrPeek[1]
        : (256 * 1024); /* safe upper bound for Win7 v2 */

    std::vector<uint8_t> existingBuf(existingSz, 0);
    if (!ReadProcessMemory(hProcess, remoteApiSetPtr, existingBuf.data(), existingSz, &br)) {
        /* Try smaller chunks if v2 region was tighter */
        MEMORY_BASIC_INFORMATION mbi = {};
        if (VirtualQueryEx(hProcess, remoteApiSetPtr, &mbi, sizeof(mbi)) && mbi.RegionSize > 16) {
            existingSz = std::min(existingSz, (size_t)mbi.RegionSize);
            existingBuf.resize(existingSz);
            if (!ReadProcessMemory(hProcess, remoteApiSetPtr, existingBuf.data(), existingSz, &br)) {
                return false;
            }
        } else {
            return false;
        }
    }

    std::vector<uint8_t> expanded;
    size_t totalCount = 0, addedCount = 0;
    if (!BuildExpandedApiSetMap(ver, existingBuf.data(), br, expanded, &totalCount, &addedCount)) {
        return false;
    }

    void* remoteNewMap = VirtualAllocEx(hProcess, nullptr, expanded.size(), MEM_COMMIT | MEM_RESERVE, PAGE_READONLY);
    if (!remoteNewMap) return false;

    DWORD oldProt = 0;
    VirtualProtectEx(hProcess, remoteNewMap, expanded.size(), PAGE_READWRITE, &oldProt);
    SIZE_T bw = 0;
    bool ok = WriteProcessMemory(hProcess, remoteNewMap, expanded.data(), expanded.size(), &bw) && bw == expanded.size();
    VirtualProtectEx(hProcess, remoteNewMap, expanded.size(), PAGE_READONLY, &oldProt);
    if (!ok) {
        VirtualFreeEx(hProcess, remoteNewMap, 0, MEM_RELEASE);
        return false;
    }

    /* Atomically swap PEB->ApiSetMap inside suspended process */
    if (!WriteProcessMemory(hProcess, reinterpret_cast<LPVOID>(pebAddr + kApiSetMapOffset),
                            &remoteNewMap, sizeof(remoteNewMap), &bw)) {
        return false;
    }

    if (outAdded) *outAdded = addedCount;
    if (trace) {
        std::wcout << L"[WinBridge] PEB->ApiSetMap expanded (v" << ver << L"): "
                   << totalCount << L" total contracts (+" << addedCount << L" Win10 contracts).\n";
    }
    return true;
}

} // namespace winbridge
