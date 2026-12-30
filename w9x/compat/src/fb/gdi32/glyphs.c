/* Glyph-index GDI functions for Windows 9x and NT 4, built on Uniscribe
   (usp10.dll, which ships with Me and with IE5.5+ on 98). Approach as in
   KernelEx. Without usp10.dll they read the font directly, see cmap.c. So
   they do on NT 3.51, where usp10.dll (from Office, for example) gives wrong
   widths: GDI can't measure glyph numbers there. */
#include "w9xutil.h"
#include "cmap.h"
#include <stdlib.h>
#include <stdio.h>
#include <usp10.h>

typedef HRESULT (WINAPI *PGETCMAP)(HDC, SCRIPT_CACHE *, const WCHAR *, int, DWORD, WORD *);
typedef HRESULT (WINAPI *PGETFP)(HDC, SCRIPT_CACHE *, SCRIPT_FONTPROPERTIES *);
typedef HRESULT (WINAPI *PGETABC)(HDC, SCRIPT_CACHE *, WORD, ABC *);
typedef HRESULT (WINAPI *PFREE)(SCRIPT_CACHE *);

static PGETCMAP pGetCMap;
static PGETFP pGetFP;
static PGETABC pGetABC;
static PFREE pFree;

static int usp(void)
{
    static int none;    /* don't search the disk again for every glyph */
    if (none || w9xf_nt3())
        return 0;
    if (!pGetCMap) {
        HMODULE m = LoadLibraryA("usp10.dll");
        if (!m) { none = 1; return 0; }
        pGetFP = (PGETFP)GetProcAddress(m, "ScriptGetFontProperties");
        pGetABC = (PGETABC)GetProcAddress(m, "ScriptGetGlyphABCWidth");
        pFree = (PFREE)GetProcAddress(m, "ScriptFreeCache");
        pGetCMap = (PGETCMAP)GetProcAddress(m, "ScriptGetCMap");
    }
    return pGetCMap && pGetFP && pGetABC && pFree;
}

DWORD WINAPI w9x_GetGlyphIndicesW(HDC hdc, LPCWSTR str, int c, LPWORD pgi, DWORD fl)
{
    SCRIPT_CACHE sc = 0;
    HRESULT hr;
    int i;
    if (!hdc || !str || !pgi || c < 0)
        return GDI_ERROR;
    if (c == 0)
        return 0;
    if (!usp())
        return w9xf_glyphs(hdc, str, c, pgi, (fl & GGI_MARK_NONEXISTING_GLYPHS) ? 0xFFFF : 0, 0) ?
               (DWORD)c : GDI_ERROR;
    hr = pGetCMap(hdc, &sc, str, c, 0, pgi);
    if (hr != S_OK && hr != S_FALSE) {
        static LONG nfail;
        if (InterlockedIncrement(&nfail) <= 10)
            w9xu_logf("GetGlyphIndicesW-ScriptGetCMap-failed", "", (DWORD)hr);
        pFree(&sc);
        return GDI_ERROR;
    }
    if (hr == S_FALSE && (fl & GGI_MARK_NONEXISTING_GLYPHS)) {
        SCRIPT_FONTPROPERTIES fp;
        fp.cBytes = sizeof fp;
        if (SUCCEEDED(pGetFP(hdc, &sc, &fp))) {
            for (i = 0; i < c; i++)
                if (pgi[i] == fp.wgDefault)
                    pgi[i] = 0xFFFF;
        }
    }
    pFree(&sc);
    return (DWORD)c;
}

static int glyph_width(HDC hdc, SCRIPT_CACHE *sc, WORD g, int *w)
{
    ABC abc;
    if (FAILED(pGetABC(hdc, sc, g, &abc)))
        return 0;
    *w = abc.abcA + (int)abc.abcB + abc.abcC;
    return 1;
}

/* Widths of cgi glyphs (pgi, or first, first + 1, ...). */
static BOOL widths_i(HDC hdc, UINT first, UINT cgi, LPWORD pgi, LPINT widths)
{
    SCRIPT_CACHE sc = 0;
    int use = usp();
    UINT i;
    if (w9xf_cleartype() && w9xf_ct_widths(hdc, pgi, first, (int)cgi, widths)) {
        /* see w9xf_cleartype; a glyph without a character is measured below */
    } else if (!use) {
        return w9xf_widths(hdc, pgi, first, (int)cgi, widths);
    } else {
        for (i = 0; i < cgi; i++)
            widths[i] = -1;
    }
    for (i = 0; i < cgi; i++) {
        WORD g = pgi ? pgi[i] : (WORD)(first + i);
        if (widths[i] >= 0)
            continue;
        if (use ? !glyph_width(hdc, &sc, g, &widths[i]) : !w9xf_widths(hdc, &g, 0, 1, &widths[i])) {
            if (sc)
                pFree(&sc);
            return FALSE;
        }
    }
    if (sc)
        pFree(&sc);
    return TRUE;
}

BOOL WINAPI w9x_GetCharWidthI(HDC hdc, UINT first, UINT cgi, LPWORD pgi, LPINT widths)
{
    if (!hdc || !widths)
        return FALSE;
    return widths_i(hdc, first, cgi, pgi, widths);
}

BOOL WINAPI w9x_GetTextExtentPointI(HDC hdc, LPWORD pgi, int cgi, LPSIZE size)
{
    TEXTMETRICA tm;
    int i, total = 0, buf[64];
    if (!hdc || !size || cgi < 0 || (cgi && !pgi))
        return FALSE;
    for (i = 0; i < cgi; i += 64) {
        int k, n = cgi - i < 64 ? cgi - i : 64;
        if (!widths_i(hdc, 0, (UINT)n, &pgi[i], buf))
            return FALSE;
        for (k = 0; k < n; k++)
            total += buf[k];
    }
    GetTextMetricsA(hdc, &tm);
    size->cx = total;
    size->cy = tm.tmHeight;
    return TRUE;
}

/* Newer gdi32 forwards ScriptFreeCache to usp10; binaries may import it from gdi32. */
HRESULT WINAPI w9x_ScriptFreeCache(SCRIPT_CACHE *sc)
{
    if (!usp())
        return E_NOTIMPL;
    return pFree(sc);
}

/* FR_PRIVATE / FR_NOT_ENUM can't be honoured on 9x: the font is registered
   for the whole system and its file stays open. Register each file once per
   process and drop the registrations when the process exits, so the file can
   be replaced (by an update) once Darkside is closed. */
#define MAX_PRIVATE_FONTS 16
static char private_fonts[MAX_PRIVATE_FONTS][MAX_PATH];
static int n_private_fonts;

static void remove_private_fonts(void)
{
    int i;
    for (i = 0; i < n_private_fonts; i++)
        RemoveFontResourceA(private_fonts[i]);
    n_private_fonts = 0;
}

int WINAPI w9x_AddFontResourceExW(LPCWSTR name, DWORD fl, PVOID res)
{
    char a[MAX_PATH];
    int i, r;
    (void)fl; (void)res;
    if (!name || !WideCharToMultiByte(CP_ACP, 0, name, -1, a, MAX_PATH, 0, 0))
        return 0;
    for (i = 0; i < n_private_fonts; i++)
        if (!lstrcmpiA(private_fonts[i], a))
            return 1;
    r = AddFontResourceA(a);
    if (r && n_private_fonts < MAX_PRIVATE_FONTS) {
        if (!n_private_fonts)
            atexit(remove_private_fonts);
        lstrcpynA(private_fonts[n_private_fonts++], a, MAX_PATH);
    }
    return r;
}

/* GetGlyphOutlineW: unicows converts uChar to an ANSI character even when it
   is a glyph index (GGO_GLYPH_INDEX), which breaks indices above 127. The A
   function takes glyph indices as they are; characters are first mapped to
   glyph indices so all of Unicode works, not just the ANSI code page. */
DWORD WINAPI w9x_GetGlyphOutlineW(HDC hdc, UINT ch, UINT fmt, LPGLYPHMETRICS gm, DWORD cb,
                                  LPVOID buf, const MAT2 *m)
{
    static LONG nfail;
    DWORD r;
    UINT orig = ch;
    MAT2 mcopy;
    if (!w9xu_is9x()) {     /* NT 4 and older */
        typedef DWORD (WINAPI *F)(HDC, UINT, UINT, LPGLYPHMETRICS, DWORD, LPVOID, const MAT2 *);
        static F real;
        if (!real) real = (F)w9xu_real("gdi32.dll", "GetGlyphOutlineW");
        if (fmt & GGO_GLYPH_INDEX) {
            WORD in = (WORD)ch, g;
            if (w9xf_nt4_symbol(hdc, &in, 1, &g))
                ch = g;
            if (w9xf_chars(hdc, &in, 1, &g)) {
                ch = g;
                fmt &= ~GGO_GLYPH_INDEX;
            }
        }
        if ((GetVersion() & 0xFF) < 5)
            fmt &= ~0x100u;     /* GGO_UNHINTED is new in Windows 2000 */
        return real ? real(hdc, ch, fmt, gm, cb, buf, m) : GDI_ERROR;
    }
    /* 9x fails with ERROR_INVALID_PARAMETER when the MAT2 is in read-only
       memory (gfxGDIFont passes a static const identity matrix). */
    if (m) {
        mcopy = *m;
        m = &mcopy;
    }
    if (!(fmt & GGO_GLYPH_INDEX)) {
        WCHAR w = (WCHAR)ch;
        WORD g = 0xFFFF;
        if (w9x_GetGlyphIndicesW(hdc, &w, 1, &g, GGI_MARK_NONEXISTING_GLYPHS) == 1 && g != 0xFFFF) {
            ch = g;
            fmt |= GGO_GLYPH_INDEX;
        } else {
            char a[4] = {0};
            int n = WideCharToMultiByte(CP_ACP, 0, &w, 1, a, sizeof a, 0, 0);
            ch = n == 2 ? ((BYTE)a[0] << 8) | (BYTE)a[1] : (BYTE)a[0];
        }
    }
    r = GetGlyphOutlineA(hdc, ch, fmt, gm, cb, buf, m);
    if (r == GDI_ERROR) {
        /* 9x fails some GetGlyphOutline calls on memory DCs with
           ERROR_INVALID_PARAMETER; the same font on a screen DC works. */
        static LONG nretry;
        HFONT font = (HFONT)GetCurrentObject(hdc, OBJ_FONT);
        HDC sdc = font ? GetDC(0) : 0;
        if (sdc) {
            HGDIOBJ old = SelectObject(sdc, font);
            DWORD r2 = GetGlyphOutlineA(sdc, ch, fmt, gm, cb, buf, m);
            SelectObject(sdc, old);
            ReleaseDC(0, sdc);
            if (InterlockedIncrement(&nretry) <= 8) {
                LOGFONTA lf;
                char d[200];
                memset(&lf, 0, sizeof lf);
                GetObjectA(font, sizeof lf, &lf);
                snprintf(d, sizeof d, "%s '%s' h=%ld w=%ld q=%d out=%d clip=%d cs=%d",
                         r2 == GDI_ERROR ? "failed" : "ok", lf.lfFaceName, lf.lfHeight, lf.lfWeight,
                         lf.lfQuality, lf.lfOutPrecision, lf.lfClipPrecision, lf.lfCharSet);
                w9xu_logf("GetGlyphOutlineW-screen-dc-retry", d, GetLastError());
            }
            if (r2 != GDI_ERROR)
                r = r2;
        }
    }
    if (r == GDI_ERROR && (fmt & 0x0F) == GGO_METRICS && gm) {
        /* 9x rejects GGO_METRICS with ERROR_INVALID_PARAMETER; asking for the
           size of the outline fills in the metrics too. */
        /* GGO_NATIVE measures the unhinted outline, but GDI draws the hinted
           glyph, which can stand a pixel taller (f, digits, accents) or
           wider. cairo sizes each glyph's image from these metrics, so the
           tops of such glyphs were cut off. Take the union of the hinted
           bitmap's box and the outline's box. (cairo adds a pixel of slop
           around antialiased glyphs itself.) */
        GLYPHMETRICS gn, gb;
        DWORD rn = GetGlyphOutlineA(hdc, ch, (fmt & ~0x0Fu) | GGO_NATIVE, &gn, 0, 0, m);
        DWORD rb = GetGlyphOutlineA(hdc, ch, (fmt & ~0x0Fu) | GGO_BITMAP, &gb, 0, 0, m);
        if (rn != GDI_ERROR || rb != GDI_ERROR) {
            GLYPHMETRICS g2 = rb != GDI_ERROR ? gb : gn;
            if (rn != GDI_ERROR && rb != GDI_ERROR && gn.gmBlackBoxX && gn.gmBlackBoxY) {
                LONG l = min(gn.gmptGlyphOrigin.x, gb.gmptGlyphOrigin.x);
                LONG t = max(gn.gmptGlyphOrigin.y, gb.gmptGlyphOrigin.y);
                LONG rt = max(gn.gmptGlyphOrigin.x + (LONG)gn.gmBlackBoxX,
                              gb.gmptGlyphOrigin.x + (LONG)gb.gmBlackBoxX);
                LONG b = min(gn.gmptGlyphOrigin.y - (LONG)gn.gmBlackBoxY,
                             gb.gmptGlyphOrigin.y - (LONG)gb.gmBlackBoxY);
                g2.gmptGlyphOrigin.x = l;
                g2.gmptGlyphOrigin.y = t;
                g2.gmBlackBoxX = rt - l;
                g2.gmBlackBoxY = t - b;
            }
            *gm = g2;
            r = 0;
        }
    }
    {
        static LONG ncall;
        LONG c = InterlockedIncrement(&ncall);
        LONG f = r == GDI_ERROR ? InterlockedIncrement(&nfail) : nfail;
        if (w9xu_logging() && ((r == GDI_ERROR && (f <= 15 || f % 500 == 0)) || c <= 15)) {
            char d[300], face[40] = "";
            GetTextFaceA(hdc, sizeof face, face);
            snprintf(d, sizeof d, "r=%ld call=%ld fails=%ld ch=%x fmt=%x cb=%lu face='%s' mm=%d m=[%d.%u %d.%u %d.%u %d.%u]",
                     (long)r, c, f, orig, fmt, cb, face, GetMapMode(hdc),
                     m ? m->eM11.value : -999, m ? m->eM11.fract : 0, m ? m->eM12.value : 0, m ? m->eM12.fract : 0,
                     m ? m->eM21.value : 0, m ? m->eM21.fract : 0, m ? m->eM22.value : 0, m ? m->eM22.fract : 0);
            w9xu_logf("GetGlyphOutlineW", d, GetLastError());
        }
    }
    return r;
}
