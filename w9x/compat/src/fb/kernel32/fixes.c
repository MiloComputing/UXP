/* Fixes for kernel32 functions that exist on Windows 9x but behave
   differently from NT. Mostly adapted from KernelEx (C) Xeno86 and
   contributors, GPL v2 or later. All are used only on 9x (mode F). */
#include "w9xutil.h"

/* These functions are themselves thunked in this library, so the real ones
   must be called through GetProcAddress. */
#define REAL(name) \
    static __typeof__(&name) real_##name; \
    if (!real_##name) real_##name = (__typeof__(&name))w9xu_real("kernel32.dll", #name)

#ifndef STATUS_PENDING
#define STATUS_PENDING ((DWORD)0x00000103L)
#endif

/* 9x and NT 3.51 crash when lpThreadId is NULL. */
HANDLE WINAPI w9x_CreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T stack, LPTHREAD_START_ROUTINE fn,
                               LPVOID arg, DWORD flags, LPDWORD tid)
{
    DWORD dummy;
    REAL(CreateThread);
    /* STACK_SIZE_PARAM_IS_A_RESERVATION is NT-only */
    return real_CreateThread(sa, stack, fn, arg, flags & ~0x00010000, tid ? tid : &dummy);
}

static void fix_create_args(DWORD *access, DWORD *share, DWORD *flags, HANDLE *tmpl)
{
    /* NT-specific access rights -> generic ones */
    if (*access & ~0xf0010100) {
        DWORD old = *access;
        *access &= 0xf0010100;
        if (old & FILE_READ_DATA) *access |= GENERIC_READ;
        if (old & FILE_WRITE_DATA) *access |= GENERIC_WRITE;
        if (old & FILE_EXECUTE) *access |= GENERIC_EXECUTE;
    }
    *share &= ~FILE_SHARE_DELETE;          /* not supported on 9x */
    *tmpl = 0;                             /* must be NULL on 9x */
    *flags &= ~FILE_FLAG_BACKUP_SEMANTICS; /* directories can't be opened anyway */
}

HANDLE WINAPI w9x_CreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa,
                              DWORD disp, DWORD flags, HANDLE tmpl)
{
    HANDLE h;
    REAL(CreateFileA);
    fix_create_args(&access, &share, &flags, &tmpl);
    if (flags & FILE_FLAG_OVERLAPPED) {
        DWORD e = GetLastError();
        h = real_CreateFileA(name, access, share, sa, disp, flags, tmpl);
        if (h != INVALID_HANDLE_VALUE)
            return h;
        SetLastError(e);
        flags &= ~FILE_FLAG_OVERLAPPED;
    }
    return real_CreateFileA(name, access, share, sa, disp, flags, tmpl);
}

HANDLE WINAPI w9x_CreateFileW(LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa,
                              DWORD disp, DWORD flags, HANDLE tmpl)
{
    char a[MAX_PATH * 2];
    if (!name || !WideCharToMultiByte(CP_ACP, 0, name, -1, a, sizeof a, 0, 0)) {
        SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return INVALID_HANDLE_VALUE;
    }
    /* "\\?\C:\..." long-path prefix isn't understood by 9x */
    {
        HANDLE h;
        char *p = a;
        if (a[0] == '\\' && a[1] == '\\' && a[2] == '?' && a[3] == '\\')
            p = a + 4;
        h = w9x_CreateFileA(p, access, share, sa, disp, flags, tmpl);
        if (h == INVALID_HANDLE_VALUE) {
            DWORD e = GetLastError();
            w9xu_logf("CreateFileW-failed", p, e);
            SetLastError(e);
        }
        return h;
    }
}

/* 9x can't do overlapped I/O on disk files: do it synchronously at the
   requested offset and complete the OVERLAPPED immediately. */
BOOL WINAPI w9x_ReadFile(HANDLE h, LPVOID buf, DWORD n, LPDWORD done, LPOVERLAPPED ov)
{
    DWORD e = GetLastError();
    BOOL r;
    REAL(ReadFile);
    if (real_ReadFile(h, buf, n, done, ov))
        return TRUE;
    if (!ov || GetLastError() != ERROR_INVALID_PARAMETER)
        return FALSE;
    {
        LONG high = (LONG)ov->OffsetHigh;
        SetLastError(e);
        if (SetFilePointer(h, ov->Offset, &high, FILE_BEGIN) == INVALID_SET_FILE_POINTER &&
            GetLastError() != NO_ERROR)
            return FALSE;
    }
    if (ov->hEvent) ResetEvent(ov->hEvent);
    ov->Internal = STATUS_PENDING;
    ov->InternalHigh = 0;
    r = real_ReadFile(h, buf, n, (LPDWORD)&ov->InternalHigh, 0);
    e = GetLastError();
    ov->Internal = 0;
    if (ov->hEvent) SetEvent(ov->hEvent);
    SetLastError(e);
    if (done) *done = (DWORD)ov->InternalHigh;
    return r;
}

BOOL WINAPI w9x_WriteFile(HANDLE h, LPCVOID buf, DWORD n, LPDWORD done, LPOVERLAPPED ov)
{
    DWORD e = GetLastError();
    BOOL r;
    REAL(WriteFile);
    if (real_WriteFile(h, buf, n, done, ov))
        return TRUE;
    if (!ov || GetLastError() != ERROR_INVALID_PARAMETER)
        return FALSE;
    {
        LONG high = (LONG)ov->OffsetHigh;
        SetLastError(e);
        if (SetFilePointer(h, ov->Offset, &high, FILE_BEGIN) == INVALID_SET_FILE_POINTER &&
            GetLastError() != NO_ERROR)
            return FALSE;
    }
    if (ov->hEvent) ResetEvent(ov->hEvent);
    ov->Internal = STATUS_PENDING;
    ov->InternalHigh = 0;
    r = real_WriteFile(h, buf, n, (LPDWORD)&ov->InternalHigh, 0);
    e = GetLastError();
    ov->Internal = 0;
    if (ov->hEvent) SetEvent(ov->hEvent);
    SetLastError(e);
    if (done) *done = (DWORD)ov->InternalHigh;
    return r;
}

/* Calling ExitProcess while the process is already terminating crashes 9x;
   and lowering our priority lets other threads finish DLL detach first. */
VOID WINAPI w9x_ExitProcess(UINT code)
{
    DWORD pdb;
    REAL(ExitProcess);
    __asm__ volatile("movl %%fs:0x30, %0" : "=r"(pdb));
    if (pdb && (*(DWORD *)(pdb + 0x20) & 0x10000000)) {   /* fTerminating */
        SetErrorMode(SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS);
        RaiseException(EXCEPTION_ACCESS_VIOLATION, 0, 0, 0);
    }
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_IDLE);
    real_ExitProcess(code);
}

/* Deleting an already-deleted section crashes 9x. */
VOID WINAPI w9x_DeleteCriticalSection(LPCRITICAL_SECTION cs)
{
    REAL(DeleteCriticalSection);
    if (*(BYTE *)cs != 0)
        real_DeleteCriticalSection(cs);
}

/* CopyFileExW: unicows maps it to CopyFileExA, which 9x lacks. Copy with
   CopyFileA; progress callbacks and cancellation aren't supported. */
BOOL WINAPI w9x_CopyFileExW(LPCWSTR from, LPCWSTR to, LPPROGRESS_ROUTINE prog, LPVOID data,
                            LPBOOL cancel, DWORD flags)
{
    char a[MAX_PATH * 2], b[MAX_PATH * 2];
    BOOL r;
    (void)prog; (void)data; (void)cancel;
    if (!from || !to || !WideCharToMultiByte(CP_ACP, 0, from, -1, a, sizeof a, 0, 0) ||
        !WideCharToMultiByte(CP_ACP, 0, to, -1, b, sizeof b, 0, 0)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    r = CopyFileA(a, b, (flags & COPY_FILE_FAIL_IF_EXISTS) != 0);
    if (!r) {
        DWORD e = GetLastError();
        w9xu_logf("CopyFileExW-failed", a, e);
        SetLastError(e);
    }
    return r;
}

/* DLL loads on 9x: keep the caller's x87 control word (see w9xu_getcw).
   The W versions convert to ANSI; 9x has no Unicode file names anyway. */
HMODULE WINAPI w9x_LoadLibraryExA(LPCSTR name, HANDLE file, DWORD flags)
{
    unsigned short cw = w9xu_getcw();
    HMODULE h;
    REAL(LoadLibraryExA);
    h = real_LoadLibraryExA(name, file, flags);
    if (w9xu_getcw() != cw) {
        DWORD e = GetLastError();
        w9xu_setcw(cw);
        SetLastError(e);
    }
    return h;
}

HMODULE WINAPI w9x_LoadLibraryA(LPCSTR name)
{
    return w9x_LoadLibraryExA(name, 0, 0);
}

HMODULE WINAPI w9x_LoadLibraryExW(LPCWSTR name, HANDLE file, DWORD flags)
{
    char a[MAX_PATH * 2];
    if (!name) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!WideCharToMultiByte(CP_ACP, 0, name, -1, a, sizeof a, 0, 0)) {
        SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return 0;
    }
    return w9x_LoadLibraryExA(a, file, flags);
}

HMODULE WINAPI w9x_LoadLibraryW(LPCWSTR name)
{
    return w9x_LoadLibraryExW(name, 0, 0);
}
