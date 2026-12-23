#pragma once
/*
 * WinBridge — Internal Native-Only Helpers for wb_loader.dll (Zero CRT)
 * Author: Ervin (2026) | License: MIT
 */

#define WB_LOADER_EXPORTS
#include <windows.h>
#include <intrin.h>
#include "winbridge/wb_common.h"
#include "winbridge/wb_config.h"
#include "winbridge/wb_apiset.h"
#include "winbridge/wb_ioctl.h"

#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((LONG)(Status)) >= 0)
#endif

typedef struct _WB_UNICODE_STRING {
    USHORT Length;
    USHORT MaximumLength;
    PWSTR  Buffer;
} WB_UNICODE_STRING;

typedef struct _WB_OBJECT_ATTRIBUTES {
    ULONG              Length;
    HANDLE             RootDirectory;
    WB_UNICODE_STRING* ObjectName;
    ULONG              Attributes;
    PVOID              SecurityDescriptor;
    PVOID              SecurityQualityOfService;
} WB_OBJECT_ATTRIBUTES;

typedef struct _WB_IO_STATUS_BLOCK {
    union {
        LONG  Status;
        PVOID Pointer;
    };
    ULONG_PTR Information;
} WB_IO_STATUS_BLOCK;

typedef struct _WB_LDR_DATA_TABLE_ENTRY {
    LIST_ENTRY        InLoadOrderLinks;
    LIST_ENTRY        InMemoryOrderLinks;
    LIST_ENTRY        InInitializationOrderLinks;
    PVOID             DllBase;
    PVOID             EntryPoint;
    ULONG             SizeOfImage;
    WB_UNICODE_STRING FullDllName;
    WB_UNICODE_STRING BaseDllName;
} WB_LDR_DATA_TABLE_ENTRY;

typedef struct _WB_PEB_LDR_DATA {
    ULONG      Length;
    BOOLEAN    Initialized;
    HANDLE     SsHandle;
    LIST_ENTRY InLoadOrderModuleList;
    LIST_ENTRY InMemoryOrderModuleList;
    LIST_ENTRY InInitializationOrderModuleList;
} WB_PEB_LDR_DATA;

typedef struct _WB_RTL_USER_PROCESS_PARAMETERS {
    BYTE              Reserved1[16];
    PVOID             Reserved2[10];
    WB_UNICODE_STRING ImagePathName;
    WB_UNICODE_STRING CommandLine;
    PVOID             Environment;
} WB_RTL_USER_PROCESS_PARAMETERS;

/* Minimal PEB layout identical across Win7, Win8.1, Win10, Win11 (x64 & x86) */
typedef struct _WB_PEB {
    BOOLEAN InheritedAddressSpace;
    BOOLEAN ReadImageFileExecOptions;
    BOOLEAN BeingDebugged;
    BOOLEAN BitField;
    HANDLE  Mutant;
    PVOID   ImageBaseAddress;
    WB_PEB_LDR_DATA* Ldr;
    WB_RTL_USER_PROCESS_PARAMETERS* ProcessParameters;
} WB_PEB;

static __forceinline WB_PEB* WbGetPeb(void) {
#if defined(_M_X64) || defined(_M_AMD64)
    return (WB_PEB*)__readgsqword(0x60);
#else
    return (WB_PEB*)__readfsdword(0x30);
#endif
}

static __forceinline uint32_t WbGetCurrentPid(void) {
#if defined(_M_X64) || defined(_M_AMD64)
    return (uint32_t)__readgsqword(0x40);
#else
    return (uint32_t)__readfsdword(0x20);
#endif
}

static __forceinline uint32_t WbGetCurrentTid(void) {
#if defined(_M_X64) || defined(_M_AMD64)
    return (uint32_t)__readgsqword(0x48);
#else
    return (uint32_t)__readfsdword(0x24);
#endif
}

/* Zero-CRT memory & string utilities */
void*  WbMemCopy(void* dst, const void* src, size_t len);
void*  WbMemSet(void* dst, int val, size_t len);
size_t WbWcsLen(const wchar_t* s);
size_t WbStrLen(const char* s);
wchar_t WbToLowerW(wchar_t c);
int    WbWcsICmp(const wchar_t* a, const wchar_t* b);
int    WbWcsNICmp(const wchar_t* a, const wchar_t* b, size_t count);
void   WbWcsCopy(wchar_t* dst, size_t dstChars, const wchar_t* src);
void   WbStrCopy(char* dst, size_t dstChars, const char* src);
int    WbGetEnvVarW(const wchar_t* name, wchar_t* outBuf, size_t outChars);
PVOID  WbGetNtdllProc(const char* procName);

/* Global loader state shared across translation units */
extern WB_OS_VERSION_INFO g_WbRealHostVer;
extern volatile uint32_t  g_WbHostOs;
extern volatile uint32_t  g_WbActiveDeltaMask;
extern volatile uint32_t  g_WbTargetSpoofOs;
extern volatile uint32_t  g_WbActiveFlags;
extern volatile int       g_WbDriverAvailable;
extern volatile uint32_t  g_WbStrictLegacyOs;
extern wchar_t            g_WbBinDir[260];

/* Internal init hooks */
void WbLogInit(void);
void WbInstallRuntimeHooks(void);
int  WbHookPatchIat(HMODULE targetModule, const char* importDll, const char* funcName, void* replacement, void** outOriginal);
HMODULE WbFindLoadedModuleW(const wchar_t* baseName);
PVOID   WbGetModuleExportA(HMODULE hMod, const char* procName);
