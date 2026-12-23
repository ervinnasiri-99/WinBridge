/*
 * WinBridge — Lock-Free Diagnostic Ring Buffer (.wblog)
 * Author: Ervin (2026) | License: MIT
 */

#include "wb_loader_internal.h"

static WB_LOG_ENTRY g_WbLogRing[WB_LOG_RING_CAPACITY];
static volatile long g_WbLogSeq = 0;

void WbLogInit(void) {
    WbMemSet(g_WbLogRing, 0, sizeof(g_WbLogRing));
    g_WbLogSeq = 0;
}

WB_LOADER_API void __stdcall WbLogEvent(uint32_t level, const char* category, const char* message) {
    if (level == WB_LOG_TRACE && !(g_WbActiveFlags & WB_FLAG_TRACE_LOGGING)) {
        return;
    }

    long seq = _InterlockedIncrement(&g_WbLogSeq);
    uint32_t idx = (uint32_t)((uint32_t)(seq - 1) & (WB_LOG_RING_CAPACITY - 1));
    WB_LOG_ENTRY* slot = &g_WbLogRing[idx];

    slot->seq   = (uint64_t)(uint32_t)seq;
    slot->pid   = WbGetCurrentPid();
    slot->tid   = WbGetCurrentTid();
    slot->level = level;
    WbStrCopy(slot->category, sizeof(slot->category), category ? category : "core");
    WbStrCopy(slot->message,  sizeof(slot->message),  message  ? message  : "");
}

WB_LOADER_API uint32_t __stdcall WbReadLogRing(WB_LOG_ENTRY* outEntries, uint32_t maxEntries) {
    if (!outEntries || maxEntries == 0) return 0;

    long total = g_WbLogSeq;
    if (total <= 0) return 0;

    uint32_t uTotal    = (uint32_t)total;
    uint32_t available = uTotal < WB_LOG_RING_CAPACITY ? uTotal : WB_LOG_RING_CAPACITY;
    uint32_t count     = available < maxEntries ? available : maxEntries;
    uint32_t startSeq  = uTotal - count + 1;

    for (uint32_t i = 0; i < count; ++i) {
        uint32_t idx = (startSeq + i - 1) & (WB_LOG_RING_CAPACITY - 1);
        WbMemCopy(&outEntries[i], &g_WbLogRing[idx], sizeof(WB_LOG_ENTRY));
    }
    return count;
}

WB_LOADER_API void __stdcall WbClearLogRing(void) {
    WbMemSet(g_WbLogRing, 0, sizeof(g_WbLogRing));
    g_WbLogSeq = 0;
}
