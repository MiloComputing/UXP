/* kernel32 functions that Windows 95 and NT 3.51 lack. */
#include "w9xutil.h"

/* Only for our own process: neither system can reach into another one. */
static BOOL own_process(HANDLE p)
{
    return p == GetCurrentProcess();
}

LPVOID WINAPI w9x_VirtualAllocEx(HANDLE proc, LPVOID addr, SIZE_T size, DWORD type, DWORD prot)
{
    if (!own_process(proc)) {
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return 0;
    }
    return VirtualAlloc(addr, size, type, prot);
}

BOOL WINAPI w9x_VirtualFreeEx(HANDLE proc, LPVOID addr, SIZE_T size, DWORD type)
{
    if (!own_process(proc)) {
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return FALSE;
    }
    return VirtualFree(addr, size, type);
}

BOOL WINAPI w9x_SwitchToThread(void)
{
    Sleep(0);
    return TRUE;
}

/* Not atomic: another thread can run between the signal and the wait. The
   object to signal may be an event, a semaphore or a mutex. */
DWORD WINAPI w9x_SignalObjectAndWait(HANDLE sig, HANDLE wait, DWORD ms, BOOL alertable)
{
    if (!SetEvent(sig) && !ReleaseSemaphore(sig, 1, 0) && !ReleaseMutex(sig))
        return WAIT_FAILED;
    return WaitForSingleObjectEx(wait, ms, alertable);
}

BOOL WINAPI w9x_GetFileAttributesExA(LPCSTR name, GET_FILEEX_INFO_LEVELS level, LPVOID out)
{
    WIN32_FILE_ATTRIBUTE_DATA *d = (WIN32_FILE_ATTRIBUTE_DATA *)out;
    WIN32_FIND_DATAA fd;
    HANDLE h;
    DWORD attr;
    if (level != GetFileExInfoStandard || !d || !name) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    /* also rejects wildcards, which FindFirstFile would accept */
    attr = GetFileAttributesA(name);
    if (attr == INVALID_FILE_ATTRIBUTES)
        return FALSE;
    ZeroMemory(d, sizeof *d);
    d->dwFileAttributes = attr;
    h = FindFirstFileA(name, &fd);
    if (h == INVALID_HANDLE_VALUE)      /* a root directory, or "dir\" */
        return TRUE;
    FindClose(h);
    d->ftCreationTime = fd.ftCreationTime;
    d->ftLastAccessTime = fd.ftLastAccessTime;
    d->ftLastWriteTime = fd.ftLastWriteTime;
    d->nFileSizeHigh = fd.nFileSizeHigh;
    d->nFileSizeLow = fd.nFileSizeLow;
    return TRUE;
}

/* Missing before OSR 2 and on NT 3.51; there, GetDiskFreeSpace has to do, which
   wants the root of the volume and counts in clusters. Where the real one
   exists on 9x, it fails on "C:" without a backslash, so pass the root too. */
BOOL WINAPI w9x_GetDiskFreeSpaceExA(LPCSTR dir, PULARGE_INTEGER avail, PULARGE_INTEGER total,
                                    PULARGE_INTEGER nfree)
{
    typedef BOOL (WINAPI *EX)(LPCSTR, PULARGE_INTEGER, PULARGE_INTEGER, PULARGE_INTEGER);
    EX ex = (EX)w9xu_real("kernel32.dll", "GetDiskFreeSpaceExA");
    char root[MAX_PATH + 2];
    DWORD spc, bps, fc, tc;
    ULONGLONG cl;
    int i = 0, k = 0;
    const char *r = 0;
    if (dir && dir[0] && dir[1] == ':') {
        root[0] = dir[0]; root[1] = ':'; root[2] = '\\'; root[3] = 0;
        r = root;
    } else if (dir && dir[0] == '\\' && dir[1] == '\\') {   /* \\server\share\ */
        root[0] = root[1] = '\\';
        for (i = 2; dir[i] && i < MAX_PATH; i++) {
            if (dir[i] == '\\' && ++k == 2) break;
            root[i] = dir[i];
        }
        root[i++] = '\\'; root[i] = 0;
        r = root;
    }
    if (ex)
        return ex(r, avail, total, nfree);
    if (!GetDiskFreeSpaceA(r, &spc, &bps, &fc, &tc))
        return FALSE;
    cl = (ULONGLONG)spc * bps;
    if (avail) avail->QuadPart = cl * fc;
    if (total) total->QuadPart = cl * tc;
    if (nfree) nfree->QuadPart = cl * fc;
    return TRUE;
}

/* The same two for wide names: NT 3.51, and Windows 95, where those in
   unicows.dll need the A versions. */
BOOL WINAPI w9x_GetFileAttributesExW(LPCWSTR name, GET_FILEEX_INFO_LEVELS level, LPVOID out)
{
    WIN32_FILE_ATTRIBUTE_DATA *d = (WIN32_FILE_ATTRIBUTE_DATA *)out;
    WIN32_FIND_DATAW fd;
    HANDLE h;
    DWORD attr;
    if (level != GetFileExInfoStandard || !d || !name) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    attr = GetFileAttributesW(name);
    if (attr == INVALID_FILE_ATTRIBUTES)
        return FALSE;
    ZeroMemory(d, sizeof *d);
    d->dwFileAttributes = attr;
    h = FindFirstFileW(name, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return TRUE;
    FindClose(h);
    d->ftCreationTime = fd.ftCreationTime;
    d->ftLastAccessTime = fd.ftLastAccessTime;
    d->ftLastWriteTime = fd.ftLastWriteTime;
    d->nFileSizeHigh = fd.nFileSizeHigh;
    d->nFileSizeLow = fd.nFileSizeLow;
    return TRUE;
}

BOOL WINAPI w9x_GetDiskFreeSpaceExW(LPCWSTR dir, PULARGE_INTEGER avail, PULARGE_INTEGER total,
                                    PULARGE_INTEGER nfree)
{
    WCHAR root[MAX_PATH + 2];
    const WCHAR *r = 0;
    DWORD spc, bps, fc, tc;
    ULONGLONG cl;
    int i, k = 0;
    if (dir && dir[0] && dir[1] == ':') {
        root[0] = dir[0]; root[1] = ':'; root[2] = '\\'; root[3] = 0;
        r = root;
    } else if (dir && dir[0] == '\\' && dir[1] == '\\') {
        root[0] = root[1] = '\\';
        for (i = 2; dir[i] && i < MAX_PATH; i++) {
            if (dir[i] == '\\' && ++k == 2) break;
            root[i] = dir[i];
        }
        root[i++] = '\\'; root[i] = 0;
        r = root;
    }
    if (!GetDiskFreeSpaceW(r, &spc, &bps, &fc, &tc))
        return FALSE;
    cl = (ULONGLONG)spc * bps;
    if (avail) avail->QuadPart = cl * fc;
    if (total) total->QuadPart = cl * tc;
    if (nfree) nfree->QuadPart = cl * fc;
    return TRUE;
}
