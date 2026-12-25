/* GradientFill for systems without msimg32.dll: rectangles only, drawn as
   solid strips. GDI is reached through GetProcAddress because of link order. */
#include "w9xutil.h"

typedef HBRUSH (WINAPI *CSB)(COLORREF);
typedef BOOL (WINAPI *DOB)(HGDIOBJ);
typedef int (WINAPI *FRC)(HDC, const RECT *, HBRUSH);

static int mix(int a, int b, int i, int n)
{
    return (a + (b - a) * i / n) >> 8;
}

BOOL WINAPI w9x_GradientFill(HDC hdc, PTRIVERTEX v, ULONG nv, PVOID mesh, ULONG nm, ULONG mode)
{
    CSB brush = (CSB)w9xu_real("gdi32.dll", "CreateSolidBrush");
    DOB del = (DOB)w9xu_real("gdi32.dll", "DeleteObject");
    FRC fill = (FRC)w9xu_real("user32.dll", "FillRect");
    const GRADIENT_RECT *g = mesh;
    ULONG k;
    if (!v || !mesh || (mode != GRADIENT_FILL_RECT_H && mode != GRADIENT_FILL_RECT_V)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    if (!brush || !del || !fill)
        return FALSE;
    for (k = 0; k < nm; k++) {
        const TRIVERTEX *a, *b;
        LONG p0, p1, q0, q1, len;
        int i, n;
        if (g[k].UpperLeft >= nv || g[k].LowerRight >= nv) {
            SetLastError(ERROR_INVALID_PARAMETER);
            return FALSE;
        }
        a = &v[g[k].UpperLeft];
        b = &v[g[k].LowerRight];
        /* p runs along the gradient, q across it */
        if (mode == GRADIENT_FILL_RECT_H) {
            if (a->x > b->x) { const TRIVERTEX *t = a; a = b; b = t; }
            p0 = a->x; p1 = b->x; q0 = a->y; q1 = b->y;
        } else {
            if (a->y > b->y) { const TRIVERTEX *t = a; a = b; b = t; }
            p0 = a->y; p1 = b->y; q0 = a->x; q1 = b->x;
        }
        if (q0 > q1) { LONG t = q0; q0 = q1; q1 = t; }
        len = p1 - p0;
        if (len <= 0 || q0 == q1)
            continue;
        n = len < 256 ? (int)len : 256;
        if (a->Red == b->Red && a->Green == b->Green && a->Blue == b->Blue)
            n = 1;
        for (i = 0; i < n; i++) {
            HBRUSH br = brush(RGB(mix(a->Red, b->Red, i, n), mix(a->Green, b->Green, i, n),
                                  mix(a->Blue, b->Blue, i, n)));
            LONG s = p0 + MulDiv(len, i, n), e = p0 + MulDiv(len, i + 1, n);
            RECT r;
            if (!br)
                return FALSE;
            if (mode == GRADIENT_FILL_RECT_H) { r.left = s; r.right = e; r.top = q0; r.bottom = q1; }
            else { r.top = s; r.bottom = e; r.left = q0; r.right = q1; }
            fill(hdc, &r, br);
            del(br);
        }
    }
    return TRUE;
}
