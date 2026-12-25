/* Multiple-monitor functions for systems without them (NT 4.0 and older,
   Windows 95): one monitor, the primary screen. */
#include "w9xutil.h"

#define THE_MONITOR ((HMONITOR)0x00010042)

static void screen_rect(RECT *r)
{
    r->left = r->top = 0;
    r->right = GetSystemMetrics(SM_CXSCREEN);
    r->bottom = GetSystemMetrics(SM_CYSCREEN);
}

HMONITOR WINAPI w9x_MonitorFromRect(LPCRECT rc, DWORD flags)
{
    RECT s;
    if (flags & (MONITOR_DEFAULTTOPRIMARY | MONITOR_DEFAULTTONEAREST))
        return THE_MONITOR;
    screen_rect(&s);
    if (rc && rc->left < s.right && rc->right > s.left && rc->top < s.bottom && rc->bottom > s.top)
        return THE_MONITOR;
    return 0;
}

HMONITOR WINAPI w9x_MonitorFromPoint(POINT pt, DWORD flags)
{
    RECT r;
    r.left = pt.x; r.top = pt.y;
    r.right = pt.x + 1; r.bottom = pt.y + 1;
    return w9x_MonitorFromRect(&r, flags);
}

HMONITOR WINAPI w9x_MonitorFromWindow(HWND hwnd, DWORD flags)
{
    RECT r;
    if (flags & (MONITOR_DEFAULTTOPRIMARY | MONITOR_DEFAULTTONEAREST))
        return THE_MONITOR;
    if (IsIconic(hwnd)) {       /* a minimized window counts where it was */
        WINDOWPLACEMENT wp;
        wp.length = sizeof wp;
        if (!GetWindowPlacement(hwnd, &wp))
            return 0;
        r = wp.rcNormalPosition;
    } else if (!GetWindowRect(hwnd, &r)) {
        return 0;
    }
    return w9x_MonitorFromRect(&r, flags);
}

BOOL WINAPI w9x_GetMonitorInfoW(HMONITOR mon, LPMONITORINFO mi)
{
    if (mon != THE_MONITOR) {   /* a real one: this system has the A version */
        typedef BOOL (WINAPI *GMI)(HMONITOR, LPMONITORINFO);
        GMI gmi = (GMI)w9xu_real("user32.dll", "GetMonitorInfoA");
        MONITORINFOEXA a;
        a.cbSize = sizeof a;
        if (gmi && mi && (mi->cbSize == sizeof(MONITORINFO) || mi->cbSize == sizeof(MONITORINFOEXW))) {
            if (!gmi(mon, (LPMONITORINFO)&a))
                return FALSE;
            mi->rcMonitor = a.rcMonitor;
            mi->rcWork = a.rcWork;
            mi->dwFlags = a.dwFlags;
            if (mi->cbSize == sizeof(MONITORINFOEXW))
                MultiByteToWideChar(CP_ACP, 0, a.szDevice, -1, ((MONITORINFOEXW *)mi)->szDevice, CCHDEVICENAME);
            return TRUE;
        }
    }
    if (mon != THE_MONITOR || !mi ||
        (mi->cbSize != sizeof(MONITORINFO) && mi->cbSize != sizeof(MONITORINFOEXW))) {
        SetLastError(mon != THE_MONITOR ? ERROR_INVALID_MONITOR_HANDLE : ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    screen_rect(&mi->rcMonitor);
    /* the A version: SystemParametersInfoW is thunked, and this needs no text */
    if (!SystemParametersInfoA(SPI_GETWORKAREA, 0, &mi->rcWork, 0))
        mi->rcWork = mi->rcMonitor;
    mi->dwFlags = MONITORINFOF_PRIMARY;
    if (mi->cbSize == sizeof(MONITORINFOEXW)) {
        static const WCHAR name[] = L"DISPLAY";
        WCHAR *d = ((MONITORINFOEXW *)mi)->szDevice;
        int i;
        for (i = 0; i < (int)(sizeof name / sizeof *name); i++) d[i] = name[i];
    }
    return TRUE;
}

BOOL WINAPI w9x_EnumDisplayMonitors(HDC hdc, LPCRECT clip, MONITORENUMPROC proc, LPARAM lp)
{
    RECT r, c;
    if (!proc) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    screen_rect(&r);
    if (hdc) {                  /* coordinates are then relative to the DC */
        typedef int (WINAPI *GCB)(HDC, LPRECT);
        typedef BOOL (WINAPI *GDO)(HDC, LPPOINT);
        GCB gcb = (GCB)w9xu_real("gdi32.dll", "GetClipBox");
        GDO gdo = (GDO)w9xu_real("gdi32.dll", "GetDCOrgEx");
        POINT o;
        if (!gcb || !gdo || !gdo(hdc, &o))
            return FALSE;
        OffsetRect(&r, -o.x, -o.y);
        switch (gcb(hdc, &c)) {
        case ERROR: return FALSE;
        case NULLREGION: return TRUE;
        }
        if (!IntersectRect(&r, &r, &c))
            return TRUE;
    }
    if (clip && !IntersectRect(&r, &r, clip))
        return TRUE;
    return proc(THE_MONITOR, hdc, &r, lp);
}
