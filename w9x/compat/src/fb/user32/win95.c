/* user32 functions that Windows 95 and NT 3.51 lack. */
#include "w9xutil.h"

HWND WINAPI w9x_GetAncestor(HWND hwnd, UINT what)
{
    HWND desk = GetDesktopWindow(), p;
    if (!IsWindow(hwnd)) {
        SetLastError(ERROR_INVALID_WINDOW_HANDLE);
        return 0;
    }
    if (hwnd == desk)
        return 0;
    /* GetParent returns the owner for a window that isn't a child */
    switch (what) {
    case GA_PARENT:
        if (!(GetWindowLongA(hwnd, GWL_STYLE) & WS_CHILD))
            return desk;
        p = GetParent(hwnd);
        return p ? p : desk;
    case GA_ROOT:
        while ((GetWindowLongA(hwnd, GWL_STYLE) & WS_CHILD) && (p = GetParent(hwnd)) != 0 && p != desk)
            hwnd = p;
        return hwnd;
    case GA_ROOTOWNER:
        while ((p = GetParent(hwnd)) != 0 && p != desk)
            hwnd = p;
        return hwnd;
    }
    SetLastError(ERROR_INVALID_PARAMETER);
    return 0;
}

/* Only for the calling thread; other threads' state can't be read. */
BOOL WINAPI w9x_GetGUIThreadInfo(DWORD tid, PGUITHREADINFO gi)
{
    if (!gi || gi->cbSize != sizeof *gi) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    if (!tid) {
        HWND fg = GetForegroundWindow();
        tid = fg ? GetWindowThreadProcessId(fg, 0) : 0;
    }
    if (tid != GetCurrentThreadId()) {
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return FALSE;
    }
    ZeroMemory(gi, sizeof *gi);
    gi->cbSize = sizeof *gi;
    gi->hwndActive = GetActiveWindow();
    gi->hwndFocus = GetFocus();
    gi->hwndCapture = GetCapture();
    gi->hwndCaret = 0;
    return TRUE;
}

DWORD WINAPI w9x_MsgWaitForMultipleObjectsEx(DWORD n, const HANDLE *h, DWORD ms, DWORD mask, DWORD flags)
{
    mask &= QS_ALLINPUT;    /* newer bits make old systems refuse the call */
    if (flags & MWMO_INPUTAVAILABLE) {
        /* also return for input that was seen before but not removed */
        if (n && !(flags & MWMO_WAITALL)) {
            DWORD r = WaitForMultipleObjects(n, h, FALSE, 0);
            if (r != WAIT_TIMEOUT)
                return r;
        }
        if (!(flags & MWMO_WAITALL) && HIWORD(GetQueueStatus(mask)))
            return WAIT_OBJECT_0 + n;
        /* NT 3.51 doesn't count a message that a PeekMessage left in place */
        if (!(flags & MWMO_WAITALL) && !w9xu_is9x()) {
            MSG m;
            if (PeekMessageA(&m, 0, 0, 0, PM_NOREMOVE))
                return WAIT_OBJECT_0 + n;
        }
    }
    return MsgWaitForMultipleObjects(n, h, (flags & MWMO_WAITALL) != 0, ms, mask);
}

/* ToAsciiEx, translated from the code page of the keyboard layout. */
int WINAPI w9x_ToUnicodeEx(UINT vk, UINT scan, const BYTE *state, LPWSTR out, int size, UINT flags, HKL hkl)
{
    typedef int (WINAPI *TA)(UINT, UINT, const BYTE *, LPWORD, UINT, HKL);
    static TA ta;
    char cp[8], in[2];
    WORD w = 0;
    UINT page = CP_ACP;
    int r, i, n;
    if (!ta) ta = (TA)w9xu_real("user32.dll", "ToAsciiEx");
    if (!ta || !out || size < 1)
        return 0;
    r = ta(vk, scan, state, &w, flags, hkl);
    if (!r)
        return 0;
    if (GetLocaleInfoA(MAKELCID(LOWORD(hkl), SORT_DEFAULT), LOCALE_IDEFAULTANSICODEPAGE, cp, sizeof cp))
        for (page = 0, i = 0; cp[i] >= '0' && cp[i] <= '9'; i++) page = page * 10 + (cp[i] - '0');
    in[0] = (char)LOBYTE(w); in[1] = (char)HIBYTE(w);
    n = MultiByteToWideChar(page, 0, in, r == 2 ? 2 : 1, out, size);
    if (n <= 0)
        return 0;
    if (n < size) out[n] = 0;
    return r < 0 ? -1 : n;
}

/* Only TME_LEAVE: a timer looks whether the mouse is still in the window. */
#define LEAVE_TIMER 0x7939

static VOID CALLBACK leave_timer(HWND hwnd, UINT msg, UINT_PTR id, DWORD now)
{
    POINT pt;
    RECT r;
    (void)msg; (void)now;
    GetCursorPos(&pt);
    if (GetCapture() == hwnd)
        return;
    if (WindowFromPoint(pt) == hwnd) {
        GetClientRect(hwnd, &r);
        ScreenToClient(hwnd, &pt);
        if (PtInRect(&r, pt))
            return;
    }
    KillTimer(hwnd, id);
    PostMessageA(hwnd, WM_MOUSELEAVE, 0, 0);
}

BOOL WINAPI w9x_TrackMouseEvent(LPTRACKMOUSEEVENT t)
{
    if (!t || t->cbSize != sizeof *t) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    if (t->dwFlags & TME_QUERY) {
        t->dwFlags = 0;
        t->hwndTrack = 0;
        return TRUE;
    }
    if (!IsWindow(t->hwndTrack)) {
        SetLastError(ERROR_INVALID_WINDOW_HANDLE);
        return FALSE;
    }
    if (t->dwFlags & TME_LEAVE) {
        if (t->dwFlags & TME_CANCEL)
            KillTimer(t->hwndTrack, LEAVE_TIMER);
        else
            return SetTimer(t->hwndTrack, LEAVE_TIMER, 50, leave_timer) != 0;
    }
    return TRUE;
}
