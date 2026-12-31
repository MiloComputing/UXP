/* CreateFontIndirectW and ExtTextOutW for 9x, with diagnostics.
   ExtTextOutW also emulates ETO_PDY, which 9x lacks.
   CreateFontIndirectW converts to CreateFontIndirectA (as unicows does).
   ExtTextOutW calls the native one (it works on 9x, glyph indices too, except
   on printers, which get characters) and,
   for the first calls, logs when glyph indices are drawn with a font that
   isn't TrueType, where 9x treats them as character codes. */
#include "w9xutil.h"
#include "cmap.h"
#include <stdio.h>
#include <stddef.h>

static LONG nfont, ntext;

HFONT WINAPI w9x_CreateFontIndirectW(const LOGFONTW *w)
{
    LOGFONTA a;
    HFONT f;
    if (!w) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    memcpy(&a, w, offsetof(LOGFONTA, lfFaceName));
    if (!WideCharToMultiByte(CP_ACP, 0, w->lfFaceName, -1, a.lfFaceName, LF_FACESIZE, 0, 0))
        a.lfFaceName[0] = 0;
    a.lfFaceName[LF_FACESIZE - 1] = 0;
    f = CreateFontIndirectA(&a);
    if (f && nfont < 300 && w9xu_logging()) {
        /* log each face once, with the face GDI actually picked */
        static char seen[64][LF_FACESIZE];
        static int nseen;
        int k;
        for (k = 0; k < nseen; k++)
            if (!strcmp(seen[k], a.lfFaceName))
                break;
        if (k == nseen && nseen < 64 && InterlockedIncrement(&nfont) <= 300) {
            char d[260], got[LF_FACESIZE];
            TEXTMETRICA tm;
            HDC dc = CreateCompatibleDC(0);
            HGDIOBJ old = SelectObject(dc, f);
            got[0] = 0;
            GetTextFaceA(dc, sizeof got, got);
            memset(&tm, 0, sizeof tm);
            GetTextMetricsA(dc, &tm);
            SelectObject(dc, old);
            DeleteDC(dc);
            strcpy(seen[nseen++], a.lfFaceName);
            snprintf(d, sizeof d, "'%s' h=%ld w=%ld cs=%d out=%d clip=%d q=%d pf=%d -> '%s' tt=%d",
                     a.lfFaceName, a.lfHeight, a.lfWeight, a.lfCharSet, a.lfOutPrecision,
                     a.lfClipPrecision, a.lfQuality, a.lfPitchAndFamily, got,
                     (tm.tmPitchAndFamily & TMPF_TRUETYPE) != 0);
            w9xu_logf("CreateFontIndirectW", d, 0);
        }
    }
    return f;
}

typedef BOOL (WINAPI *F)(HDC, int, int, UINT, const RECT *, LPCWSTR, UINT, const INT *);

static BOOL ext_text_out(F real, HDC dc, int x, int y, UINT opts, const RECT *rc, LPCWSTR s, UINT n,
                         const INT *dx)
{
    BOOL r;
    if ((opts & ETO_PDY) && dx && n) {
        /* 9x and NT 4 have no ETO_PDY: lpDx is read as plain advances, so every other
           glyph lands on top of its neighbour. Split the (dx, dy) pairs. */
        INT buf[256], *adv = n <= 256 ? buf : (INT *)HeapAlloc(GetProcessHeap(), 0, n * sizeof(INT));
        UINT k;
        BOOL anydy = FALSE;
        if (!adv)
            return FALSE;
        for (k = 0; k < n; k++) {
            adv[k] = dx[2 * k];
            if (dx[2 * k + 1])
                anydy = TRUE;
        }
        opts &= ~ETO_PDY;
        if (!anydy) {
            r = real(dc, x, y, opts, rc, s, n, adv);
        } else {
            /* draw glyph by glyph; only the first call may fill the rectangle */
            r = TRUE;
            for (k = 0; k < n && r; k++) {
                r = real(dc, x, y, k ? opts & ~ETO_OPAQUE : opts, rc, s + k, 1, adv + k);
                x += dx[2 * k];
                y -= dx[2 * k + 1];
            }
        }
        if (adv != buf)
            HeapFree(GetProcessHeap(), 0, adv);
    } else {
        r = real(dc, x, y, opts, rc, s, n, dx);
    }
    return r;
}

BOOL WINAPI w9x_ExtTextOutW(HDC dc, int x, int y, UINT opts, const RECT *rc, LPCWSTR s, UINT n,
                            const INT *dx)
{
    static F real;
    BOOL r;
    if (!real) real = (F)w9xu_real("gdi32.dll", "ExtTextOutW");
    if ((opts & ETO_GLYPH_INDEX) && s && n) {
        WORD buf[256], *g = n <= 256 ? buf : (WORD *)HeapAlloc(GetProcessHeap(), 0, n * sizeof(WORD));
        if (!g)
            return FALSE;
        if (w9xf_chars(dc, (const WORD *)s, (int)n, g) ||
            (w9xu_is9x() && GetDeviceCaps(dc, TECHNOLOGY) != DT_RASDISPLAY &&
             w9xf_glyph_chars(dc, (const WORD *)s, (int)n, g)))
            r = ext_text_out(real, dc, x, y, opts & ~ETO_GLYPH_INDEX, rc, (LPCWSTR)g, n, dx);
        else if (w9xf_nt4_symbol(dc, (const WORD *)s, (int)n, g))
            r = ext_text_out(real, dc, x, y, opts, rc, (LPCWSTR)g, n, dx);
        else
            r = ext_text_out(real, dc, x, y, opts, rc, s, n, dx);
        if (g != buf)
            HeapFree(GetProcessHeap(), 0, g);
    } else {
        r = ext_text_out(real, dc, x, y, opts, rc, s, n, dx);
    }
    if (ntext < 100 && w9xu_logging() && InterlockedIncrement(&ntext) <= 100) {
        TEXTMETRICA tm;
        char face[64], d[300];
        int k, o;
        face[0] = 0;
        GetTextFaceA(dc, sizeof face, face);
        GetTextMetricsA(dc, &tm);
        o = snprintf(d, sizeof d, "r=%d opts=%x n=%u face='%s' tt=%d h=%ld mm=%d gm=%d xy=%d,%d dx=%p s=",
                     r, opts, n, face, (tm.tmPitchAndFamily & TMPF_TRUETYPE) != 0, tm.tmHeight,
                     GetMapMode(dc), GetGraphicsMode(dc), x, y, (void *)dx);
        for (k = 0; k < (int)n && k < 12 && o < 280; k++)
            o += snprintf(d + o, sizeof d - o, "%x ", s[k]);
        w9xu_logf("ExtTextOutW", d, 0);
    }
    return r;
}
