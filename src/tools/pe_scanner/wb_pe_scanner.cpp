/*
 * WinBridge — Static PE32 / PE32+ Compatibility Scanner Implementation
 * Author: Ervin (2026) | License: MIT
 */

#include "pe_scanner/wb_pe_scanner.h"
#include "winbridge/wb_apiset.h"

#include <windows.h>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <unordered_map>
#include <unordered_set>

namespace winbridge {

namespace {

std::string ToLowerA(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::wstring ToWideA(const std::string& s) {
    std::wstring w(s.size(), L'\0');
    for (size_t i = 0; i < s.size(); ++i) w[i] = (wchar_t)(unsigned char)s[i];
    return w;
}

std::string NarrowW(const wchar_t* ws) {
    std::string out;
    if (!ws) return out;
    while (*ws) {
        out.push_back((*ws < 128) ? (char)*ws : '?');
        ++ws;
    }
    return out;
}

bool RvaToFileOffset(uint32_t rva, const IMAGE_SECTION_HEADER* secs, uint16_t numSecs, size_t fileSize, size_t& outOff) {
    for (uint16_t i = 0; i < numSecs; ++i) {
        uint32_t va   = secs[i].VirtualAddress;
        uint32_t size = secs[i].Misc.VirtualSize ? secs[i].Misc.VirtualSize : secs[i].SizeOfRawData;
        if (rva >= va && rva < va + size) {
            uint32_t delta = rva - va;
            if (delta < secs[i].SizeOfRawData) {
                size_t off = (size_t)secs[i].PointerToRawData + delta;
                if (off < fileSize) {
                    outOff = off;
                    return true;
                }
            }
        }
    }
    return false;
}

bool ReadCString(const std::vector<uint8_t>& buf, size_t off, std::string& out) {
    if (off >= buf.size()) return false;
    out.clear();
    for (size_t i = off; i < buf.size() && i < off + 256; ++i) {
        if (buf[i] == 0) return true;
        out.push_back((char)buf[i]);
    }
    return false;
}

/* Database of Win8.1-native / Win7-delta APIs */
const std::unordered_set<std::string>& GetWin81NativeDeltaSet() {
    static const std::unordered_set<std::string> kSet = {
        "waitonaddress", "wakebyaddresssingle", "wakebyaddressall",
        "getsystemtimepreciseasfiletime", "rtlgetsystemtimeprecise",
        "prefetchvirtualmemory", "setprocessdpiawareness", "getdpiformonitor",
        "copyfile2", "pathcchcombineex", "setprocessmitigationpolicy",
        "getprocessmitigationpolicy", "createdxgifactory2", "roinitialize",
        "rouninitialize", "rogetactivationfactory", "roactivateinstance",
        "windowscreatestring", "windowscreatestringreference", "windowsdeletestring",
        "windowsduplicatestring", "windowsgetstringrawbuffer", "windowsgetstringlen",
        "windowsisstringempty", "windowscomparestringordinal"
    };
    return kSet;
}

/* Database of Win10/11 APIs explicitly emulated by WinBridge on both Win7 & Win8.1 */
const std::unordered_map<std::string, std::string>& GetWinBridgeEmulatedApis() {
    static const std::unordered_map<std::string, std::string> kMap = {
        /* wb_ntdll */
        { "rtladdgrowablefunctiontable",    "wb_ntdll.dll" },
        { "rtlgrowfunctiontable",           "wb_ntdll.dll" },
        { "rtldeletegrowablefunctiontable", "wb_ntdll.dll" },
        { "ntalertthreadbythreadid",        "wb_ntdll.dll" },
        { "ntwaitforalertbythreadid",       "wb_ntdll.dll" },
        { "ntupdatewnfstatedata",           "wb_ntdll.dll" },
        { "ntquerywnfstatedata",            "wb_ntdll.dll" },
        { "ntquerywnfstatenameinformation", "wb_ntdll.dll" },
        { "apisetqueryapisetpresence",      "wb_ntdll.dll" },
        { "apisetqueryapisetpresenceex",    "wb_ntdll.dll" },

        /* wb_kernel */
        { "virtualalloc2",                  "wb_kernel.dll" },
        { "virtualallocfromapp",            "wb_kernel.dll" },
        { "mapviewoffile3",                 "wb_kernel.dll" },
        { "unmapviewoffileex",              "wb_kernel.dll" },
        { "setthreaddescription",           "wb_kernel.dll" },
        { "getthreaddescription",           "wb_kernel.dll" },
        { "createpseudoconsole",            "wb_kernel.dll" },
        { "resizepseudoconsole",            "wb_kernel.dll" },
        { "closepseudoconsole",             "wb_kernel.dll" },
        { "isenclavetypesupported",         "wb_kernel.dll" },
        { "compareobjecthandles",           "wb_kernel.dll" },
        { "getcurrentpackagefullname",      "wb_kernel.dll" },
        { "getcurrentpackagefamilyname",    "wb_kernel.dll" },
        { "getcurrentpackageid",            "wb_kernel.dll" },
        { "getsystemcpusetinformation",     "wb_kernel.dll" },
        { "discardvirtualmemory",           "wb_kernel.dll" },
        { "offervirtualmemory",             "wb_kernel.dll" },
        { "reclaimvirtualmemory",           "wb_kernel.dll" },
        { "setprocessinformation",          "wb_kernel.dll" },
        { "getprocessinformation",          "wb_kernel.dll" },
        { "setthreadinformation",           "wb_kernel.dll" },
        { "getthreadinformation",           "wb_kernel.dll" },
        { "getproductinfo",                 "wb_kernel.dll" },
        { "setdefaultdlldirectories",       "wb_kernel.dll" },
        { "adddlldirectory",                "wb_kernel.dll" },
        { "removedlldirectory",             "wb_kernel.dll" },
        { "u_getversion",                   "wb_kernel.dll" },
        { "uloc_getdefault",                "wb_kernel.dll" },
        { "ucnv_getdefaultname",            "wb_kernel.dll" },
        { "eventsetinformation",            "wb_kernel.dll" },
        { "policymanager_getpolicyint",     "wb_kernel.dll" },
        { "policymanager_getpolicy",        "wb_kernel.dll" },
        { "policymanager_freegetpolicydata","wb_kernel.dll" },
        { "policymanager_ispolicysetbymobiledevicemanager", "wb_kernel.dll" },
        { "resolvedelayloadedapi",          "wb_kernel.dll" },
        { "nttestalert",                    "wb_ntdll.dll" },
        { "ntcreatesectionex",              "wb_ntdll.dll" },
        { "setthreaddpiawarenesscontext",   "wb_user.dll" },
        { "getdpifromdpiawarenesscontext",  "wb_user.dll" },
        { "getscalefactorformonitor",       "wb_user.dll" },
        { "setwindowfeedbacksetting",       "wb_user.dll" },
        { "windowspreallocatestringbuffer", "wb_com_winrt.dll" },
        { "windowspromotestringbuffer",     "wb_com_winrt.dll" },
        { "windowsdeletestringbuffer",      "wb_com_winrt.dll" },
        { "rogetagilereference",            "wb_com_winrt.dll" },
        { "bcryptkeyderivation",            "wb_crypto_net.dll" },
        { "d3d12serializeversionedrootsignature", "wb_dx.dll" },
        { "d3d12enableexperimentalfeatures",      "wb_dx.dll" },

        /* wb_user */
        { "setprocessdpiawarenesscontext",       "wb_user.dll" },
        { "getthreaddpiawarenesscontext",        "wb_user.dll" },
        { "getwindowdpiawarenesscontext",        "wb_user.dll" },
        { "getawarenessfromdpiawarenesscontext", "wb_user.dll" },
        { "aredpiawarenesscontextsequal",        "wb_user.dll" },
        { "getdpiforsystem",                     "wb_user.dll" },
        { "getdpiforwindow",                     "wb_user.dll" },
        { "adjustwindowrectexfordpi",            "wb_user.dll" },
        { "getsystemmetricsfordpi",              "wb_user.dll" },
        { "systemparametersinfofordpi",          "wb_user.dll" },
        { "enablenonclientdpiscaling",           "wb_user.dll" },
        { "enablemouseinpointer",                "wb_user.dll" },
        { "ismouseinpointerenabled",             "wb_user.dll" },
        { "getpointertype",                      "wb_user.dll" },
        { "uiadisconnectprovider",               "wb_user.dll" },
        { "uiadisconnectallproviders",           "wb_user.dll" },

        /* wb_com_winrt */
        { "windowsconcatstring",                 "wb_com_winrt.dll" },
        { "windowssubstring",                    "wb_com_winrt.dll" },
        { "windowsstringhasembeddednull",        "wb_com_winrt.dll" },
        { "rooriginateerror",                    "wb_com_winrt.dll" },
        { "rooriginateerrorw",                   "wb_com_winrt.dll" },
        { "coincrementmtausage",                 "wb_com_winrt.dll" },
        { "codecrementmtausage",                 "wb_com_winrt.dll" },

        /* wb_crypto_net */
        { "processprng",                         "wb_crypto_net.dll" },
        { "winhttpwebsocketcompleteupgrade",     "wb_crypto_net.dll" },
        { "winhttpwebsocketsend",                "wb_crypto_net.dll" },
        { "winhttpwebsocketreceive",             "wb_crypto_net.dll" },
        { "winhttpwebsocketshutdown",            "wb_crypto_net.dll" },
        { "winhttpwebsocketclose",               "wb_crypto_net.dll" },
        { "winhttpwebsocketqueryclosestatus",    "wb_crypto_net.dll" },
        { "webauthngetapiversionnumber",         "wb_crypto_net.dll" },
        { "webauthnisuserverifyingplatformauthenticatoravailable", "wb_crypto_net.dll" },
        { "webauthngeterrorname",                "wb_crypto_net.dll" },

        /* wb_dx */
        { "dxcorecreateadapterfactory",           "wb_dx.dll" },
        { "createdirect3d11devicefromdxgidevice", "wb_dx.dll" },
        { "dcompositioncreatedevice",             "wb_dx.dll" },
        { "dcompositioncreatedevice2",            "wb_dx.dll" },
        { "dcompositioncreatedevice3",            "wb_dx.dll" },
        { "d3d12createdevice",                    "wb_dx.dll" },
        { "d3d12getdebuginterface",               "wb_dx.dll" },
        { "d3d12serializerootSignature",          "wb_dx.dll" },
        { "d3d12serializerootsignature",          "wb_dx.dll" },
        { "mfcreatedxgidevicemanager",            "wb_dx.dll" },
        { "xaudio2create",                        "wb_dx.dll" }
    };
    return kMap;
}

const std::unordered_set<std::string>& GetKnownWin10OnlyDlls() {
    static const std::unordered_set<std::string> kDlls = {
        "dxcore.dll", "d3d12.dll", "dcomp.dll", "xaudio2_9.dll", "xaudio2_8.dll",
        "bcryptprimitives.dll", "shcore.dll", "combase.dll", "uiautomationcore.dll",
        "icu.dll", "icuuc.dll", "icuin.dll", "webauthn.dll", "directstorage.dll"
    };
    return kDlls;
}

void ClassifyImport(ScannedImport& imp) {
    std::string dllLow  = ToLowerA(imp.dll_name);
    std::string funcLow = ToLowerA(imp.func_name);

    const auto& emuMap = GetWinBridgeEmulatedApis();
    auto it = emuMap.find(funcLow);
    if (it != emuMap.end()) {
        imp.status   = ImportStatus::EmulatedBoth;
        imp.provider = it->second;
        return;
    }

    const auto& deltaSet = GetWin81NativeDeltaSet();
    if (deltaSet.count(funcLow)) {
        imp.status   = ImportStatus::Win81NativeShim7;
        imp.provider = "Win8.1 Native / WinBridge (Win7)";
        return;
    }

    /* Check Virtual API Set v6 table */
    if (dllLow.rfind("api-ms-", 0) == 0 || dllLow.rfind("ext-ms-", 0) == 0) {
        std::wstring wDll = ToWideA(dllLow);
        if (wDll.size() > 4 && wDll.substr(wDll.size() - 4) == L".dll") {
            wDll.resize(wDll.size() - 4);
        }
        size_t pos = wDll.rfind(L"-l");
        if (pos != std::wstring::npos) wDll.resize(pos);

        for (size_t i = 0; i < WB_APISET_TABLE_COUNT; ++i) {
            std::wstring pfx = g_WbApiSetTable[i].prefix;
            if (wDll.rfind(pfx, 0) == 0) {
                if (_wcsicmp(g_WbApiSetTable[i].win7_target, g_WbApiSetTable[i].win81_target) != 0) {
                    imp.status   = ImportStatus::Win81NativeShim7;
                    imp.provider = NarrowW(g_WbApiSetTable[i].win7_target) + " / " + NarrowW(g_WbApiSetTable[i].win81_target);
                } else {
                    imp.status   = ImportStatus::EmulatedBoth;
                    imp.provider = NarrowW(g_WbApiSetTable[i].win7_target);
                }
                return;
            }
        }
        imp.status   = ImportStatus::Missing;
        imp.provider = "Unmapped API Set";
        return;
    }

    if (dllLow == "dxcore.dll" || dllLow == "d3d12.dll" || dllLow == "dcomp.dll" || dllLow == "xaudio2_9.dll" || dllLow == "xaudio2_8.dll") {
        imp.status   = ImportStatus::EmulatedBoth;
        imp.provider = "wb_dx.dll";
        return;
    }
    if (dllLow == "bcryptprimitives.dll") {
        imp.status   = ImportStatus::EmulatedBoth;
        imp.provider = "wb_crypto_net.dll";
        return;
    }
    if (dllLow == "combase.dll" || dllLow == "shcore.dll") {
        imp.status   = ImportStatus::Win81NativeShim7;
        imp.provider = (dllLow == "combase.dll") ? "wb_com_winrt.dll / Win8.1 Native" : "wb_user.dll / Win8.1 Native";
        return;
    }

    if (GetKnownWin10OnlyDlls().count(dllLow)) {
        imp.status   = ImportStatus::Missing;
        imp.provider = "Not yet bridged (" + imp.dll_name + ")";
        return;
    }

    imp.status   = ImportStatus::NativeBoth;
    imp.provider = "Native (" + imp.dll_name + ")";
}

template <typename ThunkT>
void WalkThunkList(
    const std::vector<uint8_t>& buf,
    uint32_t thunkRva,
    const IMAGE_SECTION_HEADER* secs,
    uint16_t numSecs,
    const std::string& dllName,
    bool delayLoad,
    std::vector<ScannedImport>& outImports,
    ThunkT ordinalMask
) {
    size_t off = 0;
    if (!RvaToFileOffset(thunkRva, secs, numSecs, buf.size(), off)) return;

    while (off + sizeof(ThunkT) <= buf.size()) {
        ThunkT val = 0;
        memcpy(&val, buf.data() + off, sizeof(ThunkT));
        off += sizeof(ThunkT);
        if (val == 0) break;

        ScannedImport imp;
        imp.dll_name   = dllName;
        imp.delay_load = delayLoad;

        if (val & ordinalMask) {
            uint16_t ord = (uint16_t)(val & 0xFFFF);
            imp.func_name = "#" + std::to_string(ord);
        } else {
            uint32_t ibnRva = (uint32_t)(val & 0xFFFFFFFFu);
            size_t ibnOff = 0;
            if (RvaToFileOffset(ibnRva, secs, numSecs, buf.size(), ibnOff) && ibnOff + 2 < buf.size()) {
                ReadCString(buf, ibnOff + 2, imp.func_name);
            } else {
                imp.func_name = "<unresolved>";
            }
        }
        ClassifyImport(imp);
        outImports.push_back(std::move(imp));
    }
}

} // namespace

PeScanReport ScanPeFile(const std::wstring& path) {
    PeScanReport rep;
    rep.file_path = path;

    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) {
        rep.error_message = "Unable to open file";
        return rep;
    }
    std::streamsize sz = ifs.tellg();
    if (sz < (std::streamsize)sizeof(IMAGE_DOS_HEADER) || sz > 256 * 1024 * 1024) {
        rep.error_message = "File size out of valid PE range";
        return rep;
    }
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf((size_t)sz);
    if (!ifs.read((char*)buf.data(), sz)) {
        rep.error_message = "Failed to read file bytes";
        return rep;
    }

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(buf.data());
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        rep.error_message = "Missing MZ DOS signature";
        return rep;
    }
    if (dos->e_lfanew < 0 || (size_t)dos->e_lfanew + sizeof(uint32_t) + sizeof(IMAGE_FILE_HEADER) > buf.size()) {
        rep.error_message = "Corrupt e_lfanew offset";
        return rep;
    }

    uint32_t ntSig = 0;
    memcpy(&ntSig, buf.data() + dos->e_lfanew, sizeof(ntSig));
    if (ntSig != IMAGE_NT_SIGNATURE) {
        rep.error_message = "Missing PE\\0\\0 signature";
        return rep;
    }

    const auto* fileHdr = reinterpret_cast<const IMAGE_FILE_HEADER*>(buf.data() + dos->e_lfanew + 4);
    size_t optOff = (size_t)dos->e_lfanew + 4 + sizeof(IMAGE_FILE_HEADER);
    if (optOff + 2 > buf.size()) {
        rep.error_message = "Truncated optional header";
        return rep;
    }

    uint16_t magic = 0;
    memcpy(&magic, buf.data() + optOff, sizeof(magic));

    IMAGE_DATA_DIRECTORY impDir = { 0, 0 };
    IMAGE_DATA_DIRECTORY delayDir = { 0, 0 };

    if (magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        if (optOff + sizeof(IMAGE_OPTIONAL_HEADER64) > buf.size()) {
            rep.error_message = "Truncated PE32+ optional header";
            return rep;
        }
        const auto* opt = reinterpret_cast<const IMAGE_OPTIONAL_HEADER64*>(buf.data() + optOff);
        rep.is_64bit        = true;
        rep.os_major        = opt->MajorOperatingSystemVersion;
        rep.os_minor        = opt->MinorOperatingSystemVersion;
        rep.subsystem_major = opt->MajorSubsystemVersion;
        rep.subsystem_minor = opt->MinorSubsystemVersion;
        rep.subsystem       = opt->Subsystem;
        if (opt->NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_IMPORT)
            impDir = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (opt->NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT)
            delayDir = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT];
    } else if (magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
        if (optOff + sizeof(IMAGE_OPTIONAL_HEADER32) > buf.size()) {
            rep.error_message = "Truncated PE32 optional header";
            return rep;
        }
        const auto* opt = reinterpret_cast<const IMAGE_OPTIONAL_HEADER32*>(buf.data() + optOff);
        rep.is_64bit        = false;
        rep.os_major        = opt->MajorOperatingSystemVersion;
        rep.os_minor        = opt->MinorOperatingSystemVersion;
        rep.subsystem_major = opt->MajorSubsystemVersion;
        rep.subsystem_minor = opt->MinorSubsystemVersion;
        rep.subsystem       = opt->Subsystem;
        if (opt->NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_IMPORT)
            impDir = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (opt->NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT)
            delayDir = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT];
    } else {
        rep.error_message = "Unsupported PE optional header magic";
        return rep;
    }

    rep.needs_win7_bypass  = (rep.subsystem_major > 6) || (rep.subsystem_major == 6 && rep.subsystem_minor > 1);
    rep.needs_win81_bypass = (rep.subsystem_major > 6) || (rep.subsystem_major == 6 && rep.subsystem_minor > 3);

    size_t secOff = optOff + fileHdr->SizeOfOptionalHeader;
    uint16_t numSecs = fileHdr->NumberOfSections;
    if (secOff + (size_t)numSecs * sizeof(IMAGE_SECTION_HEADER) > buf.size()) {
        rep.error_message = "Truncated section headers";
        return rep;
    }
    const auto* secs = reinterpret_cast<const IMAGE_SECTION_HEADER*>(buf.data() + secOff);

    /* Walk Standard Import Directory */
    if (impDir.VirtualAddress != 0) {
        size_t descOff = 0;
        if (RvaToFileOffset(impDir.VirtualAddress, secs, numSecs, buf.size(), descOff)) {
            while (descOff + sizeof(IMAGE_IMPORT_DESCRIPTOR) <= buf.size()) {
                IMAGE_IMPORT_DESCRIPTOR desc;
                memcpy(&desc, buf.data() + descOff, sizeof(desc));
                descOff += sizeof(desc);
                if (desc.Name == 0 && desc.FirstThunk == 0) break;

                std::string dllName;
                size_t nameOff = 0;
                if (RvaToFileOffset(desc.Name, secs, numSecs, buf.size(), nameOff)) {
                    ReadCString(buf, nameOff, dllName);
                }
                uint32_t thunkRva = desc.OriginalFirstThunk ? desc.OriginalFirstThunk : desc.FirstThunk;
                if (rep.is_64bit) {
                    WalkThunkList<uint64_t>(buf, thunkRva, secs, numSecs, dllName, false, rep.imports, 0x8000000000000000ULL);
                } else {
                    WalkThunkList<uint32_t>(buf, thunkRva, secs, numSecs, dllName, false, rep.imports, 0x80000000U);
                }
            }
        }
    }

    /* Walk Delay-Load Import Directory */
    if (delayDir.VirtualAddress != 0) {
        size_t delayOff = 0;
        if (RvaToFileOffset(delayDir.VirtualAddress, secs, numSecs, buf.size(), delayOff)) {
            while (delayOff + sizeof(IMAGE_DELAYLOAD_DESCRIPTOR) <= buf.size()) {
                IMAGE_DELAYLOAD_DESCRIPTOR d;
                memcpy(&d, buf.data() + delayOff, sizeof(d));
                delayOff += sizeof(d);
                if (d.DllNameRVA == 0) break;

                std::string dllName;
                size_t nameOff = 0;
                if (RvaToFileOffset(d.DllNameRVA, secs, numSecs, buf.size(), nameOff)) {
                    ReadCString(buf, nameOff, dllName);
                }
                if (d.ImportNameTableRVA) {
                    if (rep.is_64bit) {
                        WalkThunkList<uint64_t>(buf, d.ImportNameTableRVA, secs, numSecs, dllName, true, rep.imports, 0x8000000000000000ULL);
                    } else {
                        WalkThunkList<uint32_t>(buf, d.ImportNameTableRVA, secs, numSecs, dllName, true, rep.imports, 0x80000000U);
                    }
                }
            }
        }
    }

    /* Compute Statistics & Compatibility Scores */
    rep.total_imports = rep.imports.size();
    for (const auto& imp : rep.imports) {
        switch (imp.status) {
        case ImportStatus::NativeBoth:       rep.native_both_count++; break;
        case ImportStatus::Win81NativeShim7: rep.delta_win7_count++; break;
        case ImportStatus::EmulatedBoth:     rep.emulated_both_count++; break;
        case ImportStatus::Missing:          rep.missing_count++; break;
        }
    }

    if (rep.total_imports > 0) {
        size_t covered = rep.total_imports - rep.missing_count;
        rep.win7_score_pct  = (100.0 * (double)covered) / (double)rep.total_imports;
        rep.win81_score_pct = (100.0 * (double)covered) / (double)rep.total_imports;
    }

    rep.valid = true;
    return rep;
}

std::string FormatPeScanReportText(const PeScanReport& r, bool tr) {
    std::ostringstream os;
    if (!r.valid) {
        os << (tr ? "Hata: " : "Error: ") << r.error_message << "\n";
        return os.str();
    }
    os << "=== WinBridge PE Compatibility Report (by Ervin) ===\n";
    os << (tr ? "Mimari:           " : "Architecture:     ") << (r.is_64bit ? "x64 (PE32+)" : "x86 (PE32)") << "\n";
    os << (tr ? "Subsystem Surum:  " : "Subsystem Ver:    ") << r.subsystem_major << "." << r.subsystem_minor
       << (r.needs_win7_bypass ? (tr ? " [Win7 Bypass Gerekli]" : " [Win7 Bypass Needed]") : "")
       << (r.needs_win81_bypass ? (tr ? " [Win8.1 Bypass Gerekli]" : " [Win8.1 Bypass Needed]") : "") << "\n";
    os << (tr ? "Toplam Import:    " : "Total Imports:    ") << r.total_imports << "\n";
    os << (tr ? "  Dogal (7 & 8.1):" : "  Native (7&8.1): ") << r.native_both_count << "\n";
    os << (tr ? "  Win8.1 Dogal / Win7 Shim: " : "  Win8.1 Native / Win7 Shim: ") << r.delta_win7_count << "\n";
    os << (tr ? "  WinBridge Shim: " : "  WinBridge Shim: ") << r.emulated_both_count << "\n";
    os << (tr ? "  Eksik / Bilinm: " : "  Missing:        ") << r.missing_count << "\n";
    os << std::fixed << std::setprecision(1);
    os << "Windows 7 SP1 Score:  " << r.win7_score_pct << "%\n";
    os << "Windows 8.1   Score:  " << r.win81_score_pct << "%\n";

    if (r.emulated_both_count + r.delta_win7_count > 0) {
        os << "\n--- Bridged Imports ---\n";
        int shown = 0;
        for (const auto& imp : r.imports) {
            if (imp.status == ImportStatus::EmulatedBoth || imp.status == ImportStatus::Win81NativeShim7) {
                os << "  [+] " << imp.dll_name << "!" << imp.func_name << " -> " << imp.provider << "\n";
                if (++shown >= 25) { os << "  ... (more bridged imports)\n"; break; }
            }
        }
    }
    if (r.missing_count > 0) {
        os << "\n--- Missing / Unbridged Imports ---\n";
        for (const auto& imp : r.imports) {
            if (imp.status == ImportStatus::Missing) {
                os << "  [!] " << imp.dll_name << "!" << imp.func_name << " (" << imp.provider << ")\n";
            }
        }
    }
    return os.str();
}

std::string FormatPeScanReportJson(const PeScanReport& r) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(1);
    os << "{\n"
       << "  \"valid\": " << (r.valid ? "true" : "false") << ",\n"
       << "  \"arch\": \"" << (r.is_64bit ? "x64" : "x86") << "\",\n"
       << "  \"subsystem_version\": \"" << r.subsystem_major << "." << r.subsystem_minor << "\",\n"
       << "  \"needs_win7_bypass\": " << (r.needs_win7_bypass ? "true" : "false") << ",\n"
       << "  \"needs_win81_bypass\": " << (r.needs_win81_bypass ? "true" : "false") << ",\n"
       << "  \"total_imports\": " << r.total_imports << ",\n"
       << "  \"emulated_imports\": " << (r.emulated_both_count + r.delta_win7_count) << ",\n"
       << "  \"missing_imports\": " << r.missing_count << ",\n"
       << "  \"win7_score_pct\": " << r.win7_score_pct << ",\n"
       << "  \"win81_score_pct\": " << r.win81_score_pct << "\n"
       << "}\n";
    return os.str();
}

} // namespace winbridge
