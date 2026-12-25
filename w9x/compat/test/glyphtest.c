/* Tests the font reader used where usp10.dll is missing (src/fb/gdi32/cmap.c).
   GDI is the referee: a character drawn as text and the glyph index we found
   for it must give the same pixels, and the widths must agree.
   Changes nothing on the system. Link with -Lout/lib -lusp10 -lgdi32.
   On 9x, run it from a folder with unicows.dll. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "../src/fb/gdi32/cmap.h"

#define W 96
#define H 64
static int bad, checks;
static DWORD *bits;
static HDC dc;

static void clear(void) { memset(bits, 0, W * H * 4); }

static const WCHAR chars[] = {
    ' ', '!', '0', '9', 'A', 'M', 'W', 'a', 'f', 'g', 'i', 'j', 'm', 'x', '~', 0xA0, 0xA9, 0xC5, 0xE9, 0xFC, 0xFF,
    0x141, 0x159, 0x391, 0x3A9, 0x3C0, 0x410, 0x416, 0x44F, 0x5D0, 0x628, 0x2013, 0x2019, 0x201C, 0x2022,
    0x2026, 0x20AC, 0x2122, 0x2212, 0x4E00, 0x3042, 0xF041, 0xFB01, 0xFFFE, 0x1234 };
#define NC ((int)(sizeof chars / sizeof *chars))

/* the glyph number NT itself uses */
static UINT sysglyph(WCHAR c)
{
    typedef DWORD (WINAPI *PLACE)(HDC, LPCWSTR, int, int, LPGCP_RESULTSW, DWORD);
    PLACE p = (PLACE)GetProcAddress(GetModuleHandleA("gdi32.dll"), "GetCharacterPlacementW");
    GCP_RESULTSW r;
    WORD g = 0;
    memset(&r, 0, sizeof r);
    r.lStructSize = sizeof r;
    r.lpGlyphs = (LPWSTR)&g;
    r.nGlyphs = 1;
    return p && p(dc, &c, 1, 0, &r, 0) ? g : 0xFFFF;
}

static void one(const char *face, int h, int weight, int italic, int cs)
{
    static DWORD want[W * H];
    static WORD g[NC];
    static int w[NC];
    HFONT f = CreateFontA(h, 0, 0, 0, weight, italic, 0, 0, cs, 0, 0, DEFAULT_QUALITY, 0, face);
    HGDIOBJ old = SelectObject(dc, f);
    TEXTMETRICA tm;
    char real[40] = "";
    int i, miss = 0, ngot = 0, pix = 0, wid = 0, shown = 0, over;
    GetTextFaceA(dc, sizeof real, real);
    GetTextMetricsA(dc, &tm);
    checks++;
    if ((GetVersion() & 0x80000000) && !(tm.tmPitchAndFamily & TMPF_TRUETYPE)) {
        printf("skip %s: not TrueType here\n", face);
        goto out;
    }
    if (!w9xf_glyphs(dc, chars, NC, g, 0xFFFF, &miss)) {
        printf("BAD  %s %d: no glyphs\n", face, h); bad++;
        goto out;
    }
    {
        static WORD g0[NC];
        for (i = 0; i < NC; i++) g0[i] = g[i] == 0xFFFF ? 0 : g[i];
        i = w9xf_widths(dc, g0, 0, NC, w);
    }
    if (!i) {
        printf("BAD  %s %d: no widths\n", face, h); bad++;
        goto out;
    }
    /* on 9x a text extent includes the overhang once, a character's width doesn't */
    over = (GetVersion() & 0x80000000) ? tm.tmOverhang : 0;
    for (i = 0; i < NC; i++) {
        SIZE sz = {0, 0};
        if (g[i] == 0xFFFF) continue;
        ngot++;
        checks += 2;
        clear();
        ExtTextOutW(dc, 24, 8, 0, 0, &chars[i], 1, 0);
        GdiFlush();
        memcpy(want, bits, sizeof want);
        clear();
        ExtTextOutW(dc, 24, 8, ETO_GLYPH_INDEX, 0, (LPCWSTR)&g[i], 1, 0);
        GdiFlush();
        GetTextExtentPoint32W(dc, &chars[i], 1, &sz);
        if (memcmp(want, bits, sizeof want)) pix++;
        {   /* outlines by character and by glyph */
            static BYTE a[20000], b[20000];
            GLYPHMETRICS ma, mb;
            MAT2 m;
            DWORD ra, rb;
            memset(&m, 0, sizeof m); m.eM11.value = m.eM22.value = 1;
            memset(&ma, 0, sizeof ma); memset(&mb, 0, sizeof mb);
            if (tm.tmPitchAndFamily & TMPF_TRUETYPE) {
                checks++;
                ra = GetGlyphOutlineW(dc, chars[i], GGO_GRAY8_BITMAP, &ma, sizeof a, a, &m);
                rb = GetGlyphOutlineW(dc, g[i], GGO_GRAY8_BITMAP | GGO_GLYPH_INDEX, &mb, sizeof b, b, &m);
                if (ra != 0 && ra != GDI_ERROR && GetGlyphOutlineW(dc, g[i], GGO_NATIVE | GGO_GLYPH_INDEX | 0x100 /* unhinted */,
                                                &mb, sizeof b, b, &m) == GDI_ERROR) {
                    bad++;
                    if (shown++ < 4) printf("     U+%04X no unhinted outline\n", chars[i]);
                }
                GetGlyphOutlineW(dc, g[i], GGO_GRAY8_BITMAP | GGO_GLYPH_INDEX, &mb, sizeof b, b, &m);
                if (ra != rb || (ra != GDI_ERROR && (memcmp(&ma, &mb, sizeof ma) || memcmp(a, b, ra)))) {
                    bad++;
                    if (shown++ < 4) printf("     U+%04X outline %lu, by glyph %lu\n", chars[i], ra, rb);
                }
            }
        }
        if (sz.cx - over != w[i]) wid++;
        if ((memcmp(want, bits, sizeof want) || sz.cx - over != w[i]) && shown++ < 4)
            printf("     U+%04X glyph %u (GDI %u) width %d, GDI %ld%s\n", chars[i], g[i], sysglyph(chars[i]), w[i], sz.cx,
                   memcmp(want, bits, sizeof want) ? ", drawn differently" : "");
    }
    if (pix || wid) bad++;
    printf("%s %-16s %3d %d%s -> %-18s %s ov=%ld %2d found, %2d missing, %d pictures and %d widths differ\n",
           pix || wid ? "BAD " : "ok  ", face, h, weight, italic ? "i" : " ", real,
           (tm.tmPitchAndFamily & TMPF_TRUETYPE) ? "TT " : "bmp", tm.tmOverhang, ngot, miss, pix, wid);
out:
    SelectObject(dc, old);
    DeleteObject(f);
}

int main(void)
{
    static const char *const faces[] = { "Arial", "Times New Roman", "Courier New", "Symbol", "Wingdings",
        "Marlett", "Verdana", "Tahoma", "Lucida Console", "MS Sans Serif", "MS Serif", "Courier", "System",
        "Fixedsys", "Small Fonts", "Terminal", "Modern", 0 };
    BITMAPINFO bi;
    HBITMAP bm;
    int i, u;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    dc = CreateCompatibleDC(0);
    bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&bits, 0, 0);
    if (!bm) { printf("no bitmap\nFAILED\n"); return 1; }
    SelectObject(dc, bm);
    SetTextColor(dc, 0xFFFFFF);
    SetBkMode(dc, TRANSPARENT);
    u = LoadLibraryA("usp10.dll") != 0;
    printf("Windows %lu.%lu, usp10.dll %s\n", GetVersion() & 255, (GetVersion() >> 8) & 255, u ? "yes" : "no");
    for (i = 0; faces[i]; i++) {
        if ((GetVersion() & 0x80000000) && i >= 9) break;   /* Darkside lists only TrueType fonts there */
        one(faces[i], -13, 400, 0, DEFAULT_CHARSET);
        one(faces[i], -24, 400, 0, DEFAULT_CHARSET);
        one(faces[i], -13, 700, 0, DEFAULT_CHARSET);
        one(faces[i], -13, 400, 1, DEFAULT_CHARSET);
    }
    {   /* through the thunks, as Darkside calls them */
        WORD g[3], z;
        int w[3] = {0, 0, 0};
        SIZE s = {0, 0};
        HFONT f = CreateFontA(-13, 0, 0, 0, 400, 0, 0, 0, 0, 0, 0, 0, 0, "Arial");
        SelectObject(dc, f);
        checks++;
        if (GetGlyphIndicesW(dc, L"Ab\xFFFE", 3, g, GGI_MARK_NONEXISTING_GLYPHS) != 3 || g[2] != 0xFFFF ||
            !g[0] || !g[1] || !GetCharWidthI(dc, 0, 2, g, w) || !GetTextExtentPointI(dc, g, 2, &s) ||
            s.cx != w[0] + w[1] || s.cx <= 0 || GetGlyphIndicesW(dc, L"", 0, &z, 0) != 0) {
            bad++;
            printf("BAD  thunks: %u %u %u, %d %d, %ld\n", g[0], g[1], g[2], w[0], w[1], s.cx);
        }
    }
    if (!(GetVersion() & 0x80000000)) {
        /* NT 4's MS Sans Serif has curly single quotes, but no dots and no dash */
        WORD g[6] = {0};
        int miss = 0, nt4 = (GetVersion() & 0xFF) < 5;
        HFONT f = CreateFontA(-13, 0, 0, 0, 400, 0, 0, 0, 0, 0, 0, 0, 0, "MS Sans Serif");
        SelectObject(dc, f);
        checks++;
        if (!w9xf_glyphs(dc, L"\x2018\x2019\x2026\x2013|A", 6, g, 0xFFFF, &miss) || g[0] == 0xFFFF || g[1] == 0xFFFF ||
            g[4] == 0xFFFF || g[5] == 0xFFFF || (nt4 && (miss != 2 || g[2] != 0xFFFF || g[3] != 0xFFFF))) {
            bad++;
            printf("BAD  empty slots: %d missing, %x %x %x %x %x %x\n", miss, g[0], g[1], g[2], g[3], g[4], g[5]);
        }
    }
    {   /* ETO_PDY: (dx, dy) pairs. Same picture as plain advances when dy is 0. */
        static DWORD want[W * H];
        INT d1[3] = { 12, 14, 9 }, d2[6] = { 12, 0, 14, 0, 9, 0 }, d3[6] = { 12, 5, 14, -5, 9, 0 };
        checks += 2;
        clear(); ExtTextOutW(dc, 10, 20, 0, 0, L"abc", 3, d1); GdiFlush(); memcpy(want, bits, sizeof want);
        clear(); ExtTextOutW(dc, 10, 20, ETO_PDY, 0, L"abc", 3, d2); GdiFlush();
        if (memcmp(want, bits, sizeof want)) { bad++; printf("BAD  ETO_PDY flat\n"); }
        clear();
        ExtTextOutW(dc, 10, 20, 0, 0, L"a", 1, 0); ExtTextOutW(dc, 22, 15, 0, 0, L"b", 1, 0);
        ExtTextOutW(dc, 36, 20, 0, 0, L"c", 1, 0); GdiFlush(); memcpy(want, bits, sizeof want);
        clear(); ExtTextOutW(dc, 10, 20, ETO_PDY, 0, L"abc", 3, d3); GdiFlush();
        if (memcmp(want, bits, sizeof want)) { bad++; printf("BAD  ETO_PDY steps\n"); }
    }
    {
        DWORD t = GetTickCount();
        WORD g;
        for (i = 0; i < 2000; i++) { WCHAR c = (WCHAR)(33 + i % 90); w9xf_glyphs(dc, &c, 1, &g, 0, 0); }
        printf("2000 single lookups: %lu ms\n", GetTickCount() - t);
    }
    printf("%d checks, %d bad\n%s\n", checks, bad, bad ? "FAILED" : "PASSED");
    return bad != 0;
}
