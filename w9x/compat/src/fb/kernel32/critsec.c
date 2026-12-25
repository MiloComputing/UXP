/* TryEnterCriticalSection for Windows 9x, where the export is a stub.
   Adapted from KernelEx (C) Xeno86 and contributors, GPL v2 or later. */
#include "w9xutil.h"

typedef struct {
    BYTE  Type;            /* 4 = K32 critical section */
    int   RecursionCount;  /* +04 */
    void *OwningThread;    /* +08 TDBX */
    DWORD un3;             /* +0C */
    int   LockCount;       /* +10 1 = free, decremented on lock */
} K32_CRIT_SECT;

typedef struct {
    BYTE Type;
    K32_CRIT_SECT *crit;
} WIN9X_CS;

/* Windows 95 keeps the pointer in the fourth DWORD, not in the second. */
static K32_CRIT_SECT *crit_of(void *cs)
{
    static int is95 = -1;
    if (is95 < 0) is95 = (GetVersion() & 0xffff) == 0x0004;
    return is95 ? ((K32_CRIT_SECT **)cs)[3] : ((WIN9X_CS *)cs)->crit;
}

static DWORD tdbx_offset;   /* TIB-relative offset of the current TDBX pointer */

/* What a critical section stores as its owner for the calling thread. */
static void *thread_id(void)
{
    static CRITICAL_SECTION probe;
    static LONG state;      /* 0 = new, 1 = being set up, 2 = ready */
    void *me;
    DWORD tib;
    if (tdbx_offset) {
        __asm__ volatile("movl %%fs:0x18, %0" : "=r"(tib));
        return *(void **)(tib + tdbx_offset);
    }
    /* Windows 95: the offset is not known, so own one for a moment and look. */
    if (InterlockedCompareExchange(&state, 1, 0) == 0) {
        InitializeCriticalSection(&probe);
        InterlockedExchange(&state, 2);
    }
    while (state != 2) Sleep(1);
    EnterCriticalSection(&probe);
    me = crit_of(&probe)->OwningThread;
    LeaveCriticalSection(&probe);
    return me;
}

static BOOL try_enter(K32_CRIT_SECT *c)
{
    LONG prev;
    void *me = thread_id();
    prev = InterlockedCompareExchange((LONG *)&c->LockCount, 0, 1);
    if (prev == 1) {
        c->OwningThread = me;
        c->RecursionCount++;
        return TRUE;
    }
    if (c->OwningThread == me) {
        InterlockedDecrement((LONG *)&c->LockCount);
        c->RecursionCount++;
        return TRUE;
    }
    return FALSE;
}

BOOL WINAPI w9x_TryEnterCriticalSection(LPCRITICAL_SECTION cs)
{
    WIN9X_CS *w = (WIN9X_CS *)cs;
    if (!tdbx_offset) {
        DWORD v = GetVersion();
        if (v == 0xc0000a04) tdbx_offset = 0x58 - 0x8;        /* 98 */
        else if (v == 0xc0005a04) tdbx_offset = 0x88 - 0x8;   /* Me */
        else if ((v & 0xffff) != 0x0004) {
            /* unknown: never claim the lock without blocking */
            EnterCriticalSection(cs);
            return TRUE;
        }
    }
    if (w->Type != 4)
        RaiseException(STATUS_ACCESS_VIOLATION, 0, 0, 0);
    return try_enter(crit_of(cs));
}

/* On 95/98/Me this export exists but returns nothing (VOID), so callers that
   check for TRUE fail. Spin counts don't matter on single-CPU 9x. */
BOOL WINAPI w9x_InitializeCriticalSectionAndSpinCount(LPCRITICAL_SECTION cs, DWORD spin)
{
    (void)spin;
    InitializeCriticalSection(cs);
    return TRUE;
}
