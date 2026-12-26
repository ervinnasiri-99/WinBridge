/*
 * WinBridge v2.0 — Clean-Room AF_UNIX (Unix Domain Socket) Bridge over Win32 Named Pipes
 * Author: Ervin (2026) | License: MIT
 *
 * Windows 7 SP1 & Windows 8.1 ws2_32.dll reject AF_UNIX (1) with WSAEAFNOSUPPORT (10047).
 * This bridge transparently maps AF_UNIX SOCK_STREAM sockets onto full-duplex Win32 Named
 * Pipes (\\.\pipe\WinBridge_AfUnix_<fnv64>), unblocking WezTerm, OpenSSH, Rust/Go/Node IPC,
 * while passing all AF_INET/AF_INET6 sockets untouched to native ws2_32.dll!
 */

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define WB_AFUNIX_TAG       0x7B000000u
#define WB_AFUNIX_MASK      0xFF000000u
#define WB_AFUNIX_MAX_SOCKS 128

typedef struct WB_SOCKADDR_UN {
    ADDRESS_FAMILY sun_family; /* AF_UNIX == 1 */
    char           sun_path[108];
} WB_SOCKADDR_UN;

typedef struct WB_AFUNIX_SLOT {
    LONG    inUse;
    BOOL    isListener;
    BOOL    isConnected;
    HANDLE  hPipe;
    wchar_t pipeName[128];
} WB_AFUNIX_SLOT;

static WB_AFUNIX_SLOT g_UnixSocks[WB_AFUNIX_MAX_SOCKS];
static SRWLOCK        g_UnixLock = SRWLOCK_INIT;

static BOOL IsUnixHandle(SOCKET s, int* outIdx) {
    if (s == INVALID_SOCKET) return FALSE;
    uintptr_t v = (uintptr_t)s;
    if ((v & WB_AFUNIX_MASK) == WB_AFUNIX_TAG) {
        int idx = (int)(v & 0x00FFFFFFu);
        if (idx >= 0 && idx < WB_AFUNIX_MAX_SOCKS && g_UnixSocks[idx].inUse) {
            if (outIdx) *outIdx = idx;
            return TRUE;
        }
    }
    return FALSE;
}

static void BuildPipeNameFromSunPath(const char* sunPath, int pathLen, wchar_t* outPipe, size_t outChars) {
    uint64_t h = 14695981039346656037ULL;
    for (int i = 0; i < pathLen && sunPath[i] != '\0'; ++i) {
        unsigned char c = (unsigned char)sunPath[i];
        if (c == '/') c = '\\';
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        h ^= (uint64_t)c;
        h *= 1099511628211ULL;
    }
    swprintf_s(outPipe, outChars, L"\\\\.\\pipe\\WinBridge_AfUnix_%016llx", (unsigned long long)h);
}

static SOCKET AllocUnixSlot(void) {
    AcquireSRWLockExclusive(&g_UnixLock);
    for (int i = 0; i < WB_AFUNIX_MAX_SOCKS; ++i) {
        if (!g_UnixSocks[i].inUse) {
            memset(&g_UnixSocks[i], 0, sizeof(g_UnixSocks[i]));
            g_UnixSocks[i].inUse = 1;
            g_UnixSocks[i].hPipe = INVALID_HANDLE_VALUE;
            ReleaseSRWLockExclusive(&g_UnixLock);
            return (SOCKET)(uintptr_t)(WB_AFUNIX_TAG | (uint32_t)i);
        }
    }
    ReleaseSRWLockExclusive(&g_UnixLock);
    WSASetLastError(WSAEMFILE);
    return INVALID_SOCKET;
}

SOCKET WSAAPI WbAfUnixSocket(int af, int type, int protocol) {
    if (af == AF_UNIX) {
        return AllocUnixSlot();
    }
    return socket(af, type, protocol);
}

SOCKET WSAAPI WbAfUnixWSASocketW(int af, int type, int protocol, LPWSAPROTOCOL_INFOW lpProtocolInfo, GROUP g, DWORD dwFlags) {
    if (af == AF_UNIX) {
        return AllocUnixSlot();
    }
    return WSASocketW(af, type, protocol, lpProtocolInfo, g, dwFlags);
}

int WSAAPI WbAfUnixBind(SOCKET s, const struct sockaddr* name, int namelen) {
    int idx = -1;
    if (!IsUnixHandle(s, &idx)) return bind(s, name, namelen);
    if (!name || namelen < 3) { WSASetLastError(WSAEINVAL); return SOCKET_ERROR; }

    const WB_SOCKADDR_UN* un = (const WB_SOCKADDR_UN*)name;
    int plen = namelen - 2;
    if (plen > 108) plen = 108;

    AcquireSRWLockExclusive(&g_UnixLock);
    BuildPipeNameFromSunPath(un->sun_path, plen, g_UnixSocks[idx].pipeName, 128);
    ReleaseSRWLockExclusive(&g_UnixLock);
    return 0;
}

int WSAAPI WbAfUnixListen(SOCKET s, int backlog) {
    int idx = -1;
    if (!IsUnixHandle(s, &idx)) return listen(s, backlog);

    AcquireSRWLockExclusive(&g_UnixLock);
    g_UnixSocks[idx].isListener = TRUE;
    if (g_UnixSocks[idx].hPipe == INVALID_HANDLE_VALUE && g_UnixSocks[idx].pipeName[0] != L'\0') {
        g_UnixSocks[idx].hPipe = CreateNamedPipeW(
            g_UnixSocks[idx].pipeName,
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            PIPE_UNLIMITED_INSTANCES,
            65536, 65536, 0, NULL);
    }
    BOOL ok = (g_UnixSocks[idx].hPipe != INVALID_HANDLE_VALUE);
    ReleaseSRWLockExclusive(&g_UnixLock);
    if (!ok) { WSASetLastError(WSAEADDRINUSE); return SOCKET_ERROR; }
    return 0;
}

SOCKET WSAAPI WbAfUnixAccept(SOCKET s, struct sockaddr* addr, int* addrlen) {
    int idx = -1;
    if (!IsUnixHandle(s, &idx)) return accept(s, addr, addrlen);

    HANDLE hListenPipe = INVALID_HANDLE_VALUE;
    wchar_t pName[128] = {0};
    AcquireSRWLockExclusive(&g_UnixLock);
    hListenPipe = g_UnixSocks[idx].hPipe;
    wcscpy_s(pName, 128, g_UnixSocks[idx].pipeName);
    g_UnixSocks[idx].hPipe = INVALID_HANDLE_VALUE;
    ReleaseSRWLockExclusive(&g_UnixLock);

    if (hListenPipe == INVALID_HANDLE_VALUE && pName[0] != L'\0') {
        hListenPipe = CreateNamedPipeW(
            pName, PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            PIPE_UNLIMITED_INSTANCES, 65536, 65536, 0, NULL);
    }
    if (hListenPipe == INVALID_HANDLE_VALUE) { WSASetLastError(WSAEINVAL); return INVALID_SOCKET; }

    DWORD connErr = 0;
    BOOL conn = ConnectNamedPipe(hListenPipe, NULL);
    if (!conn) {
        connErr = GetLastError();
        if (connErr == ERROR_PIPE_CONNECTED || connErr == ERROR_NO_DATA) {
            conn = TRUE;
        }
    }
    if (!conn) {
        CloseHandle(hListenPipe);
        WSASetLastError(WSAECONNRESET);
        return INVALID_SOCKET;
    }

    /* Pre-create next listening pipe instance so concurrent clients connect smoothly */
    HANDLE hNext = CreateNamedPipeW(
        pName, PIPE_ACCESS_DUPLEX,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
        PIPE_UNLIMITED_INSTANCES, 65536, 65536, 0, NULL);
    AcquireSRWLockExclusive(&g_UnixLock);
    if (g_UnixSocks[idx].inUse) g_UnixSocks[idx].hPipe = hNext;
    else if (hNext != INVALID_HANDLE_VALUE) CloseHandle(hNext);
    ReleaseSRWLockExclusive(&g_UnixLock);

    SOCKET clientSock = AllocUnixSlot();
    if (clientSock == INVALID_SOCKET) {
        CloseHandle(hListenPipe);
        return INVALID_SOCKET;
    }
    int cIdx = (int)((uintptr_t)clientSock & 0x00FFFFFFu);
    AcquireSRWLockExclusive(&g_UnixLock);
    g_UnixSocks[cIdx].hPipe = hListenPipe;
    g_UnixSocks[cIdx].isConnected = TRUE;
    wcscpy_s(g_UnixSocks[cIdx].pipeName, 128, pName);
    ReleaseSRWLockExclusive(&g_UnixLock);

    if (addr && addrlen && *addrlen >= 2) {
        memset(addr, 0, (size_t)*addrlen);
        addr->sa_family = AF_UNIX;
        *addrlen = 2;
    }
    return clientSock;
}

int WSAAPI WbAfUnixConnect(SOCKET s, const struct sockaddr* name, int namelen) {
    int idx = -1;
    if (!IsUnixHandle(s, &idx)) return connect(s, name, namelen);
    if (!name || namelen < 3) { WSASetLastError(WSAEINVAL); return SOCKET_ERROR; }

    const WB_SOCKADDR_UN* un = (const WB_SOCKADDR_UN*)name;
    int plen = namelen - 2;
    if (plen > 108) plen = 108;
    wchar_t pName[128] = {0};
    BuildPipeNameFromSunPath(un->sun_path, plen, pName, 128);

    HANDLE hPipe = INVALID_HANDLE_VALUE;
    for (int attempt = 0; attempt < 10; ++attempt) {
        hPipe = CreateFileW(pName, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (hPipe != INVALID_HANDLE_VALUE) break;
        if (GetLastError() == ERROR_PIPE_BUSY) {
            WaitNamedPipeW(pName, 500);
        } else {
            Sleep(25);
        }
    }
    if (hPipe == INVALID_HANDLE_VALUE) {
        WSASetLastError(WSAECONNREFUSED);
        return SOCKET_ERROR;
    }

    AcquireSRWLockExclusive(&g_UnixLock);
    g_UnixSocks[idx].hPipe = hPipe;
    g_UnixSocks[idx].isConnected = TRUE;
    wcscpy_s(g_UnixSocks[idx].pipeName, 128, pName);
    ReleaseSRWLockExclusive(&g_UnixLock);
    return 0;
}

int WSAAPI WbAfUnixSend(SOCKET s, const char* buf, int len, int flags) {
    int idx = -1;
    if (!IsUnixHandle(s, &idx)) return send(s, buf, len, flags);
    HANDLE hPipe = g_UnixSocks[idx].hPipe;
    if (hPipe == INVALID_HANDLE_VALUE || !buf || len < 0) { WSASetLastError(WSAENOTCONN); return SOCKET_ERROR; }
    DWORD bw = 0;
    if (!WriteFile(hPipe, buf, (DWORD)len, &bw, NULL)) {
        WSASetLastError(WSAECONNRESET);
        return SOCKET_ERROR;
    }
    return (int)bw;
}

int WSAAPI WbAfUnixRecv(SOCKET s, char* buf, int len, int flags) {
    int idx = -1;
    if (!IsUnixHandle(s, &idx)) return recv(s, buf, len, flags);
    HANDLE hPipe = g_UnixSocks[idx].hPipe;
    if (hPipe == INVALID_HANDLE_VALUE || !buf || len < 0) { WSASetLastError(WSAENOTCONN); return SOCKET_ERROR; }
    DWORD br = 0;
    if (!ReadFile(hPipe, buf, (DWORD)len, &br, NULL)) {
        DWORD e = GetLastError();
        if (e == ERROR_BROKEN_PIPE) return 0;
        WSASetLastError(WSAECONNRESET);
        return SOCKET_ERROR;
    }
    return (int)br;
}

int WSAAPI WbAfUnixWSASend(SOCKET s, LPWSABUF lpBuffers, DWORD dwBufferCount, LPDWORD lpNumberOfBytesSent, DWORD dwFlags, LPWSAOVERLAPPED lpOverlapped, LPWSAOVERLAPPED_COMPLETION_ROUTINE lpCompletionRoutine) {
    int idx = -1;
    if (!IsUnixHandle(s, &idx)) return WSASend(s, lpBuffers, dwBufferCount, lpNumberOfBytesSent, dwFlags, lpOverlapped, lpCompletionRoutine);
    DWORD total = 0;
    for (DWORD i = 0; i < dwBufferCount; ++i) {
        int r = WbAfUnixSend(s, lpBuffers[i].buf, (int)lpBuffers[i].len, (int)dwFlags);
        if (r == SOCKET_ERROR) return SOCKET_ERROR;
        total += (DWORD)r;
    }
    if (lpNumberOfBytesSent) *lpNumberOfBytesSent = total;
    return 0;
}

int WSAAPI WbAfUnixWSARecv(SOCKET s, LPWSABUF lpBuffers, DWORD dwBufferCount, LPDWORD lpNumberOfBytesRecvd, LPDWORD lpFlags, LPWSAOVERLAPPED lpOverlapped, LPWSAOVERLAPPED_COMPLETION_ROUTINE lpCompletionRoutine) {
    int idx = -1;
    if (!IsUnixHandle(s, &idx)) return WSARecv(s, lpBuffers, dwBufferCount, lpNumberOfBytesRecvd, lpFlags, lpOverlapped, lpCompletionRoutine);
    if (dwBufferCount == 0 || !lpBuffers) return 0;
    int r = WbAfUnixRecv(s, lpBuffers[0].buf, (int)lpBuffers[0].len, lpFlags ? (int)*lpFlags : 0);
    if (r == SOCKET_ERROR) return SOCKET_ERROR;
    if (lpNumberOfBytesRecvd) *lpNumberOfBytesRecvd = (DWORD)r;
    return 0;
}

int WSAAPI WbAfUnixShutdown(SOCKET s, int how) {
    int idx = -1;
    if (!IsUnixHandle(s, &idx)) return shutdown(s, how);
    if (g_UnixSocks[idx].hPipe != INVALID_HANDLE_VALUE) FlushFileBuffers(g_UnixSocks[idx].hPipe);
    return 0;
}

int WSAAPI WbAfUnixCloseSocket(SOCKET s) {
    int idx = -1;
    if (!IsUnixHandle(s, &idx)) return closesocket(s);
    AcquireSRWLockExclusive(&g_UnixLock);
    if (g_UnixSocks[idx].hPipe != INVALID_HANDLE_VALUE) {
        CloseHandle(g_UnixSocks[idx].hPipe);
        g_UnixSocks[idx].hPipe = INVALID_HANDLE_VALUE;
    }
    g_UnixSocks[idx].inUse = 0;
    ReleaseSRWLockExclusive(&g_UnixLock);
    return 0;
}
