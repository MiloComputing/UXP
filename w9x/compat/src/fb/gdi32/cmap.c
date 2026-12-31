/* Character to glyph lookup and glyph widths without Uniscribe, for systems
   that have no usp10.dll (plain Windows NT 4 and older, Windows 95).

   TrueType: read the font's own 'cmap' table with GetFontData, and measure
   glyphs with GetGlyphOutline. Bitmap and vector fonts have no tables; on NT
   GetCharacterPlacementW knows their glyphs. */
#include "w9xutil.h"
#include "cmap.h"
#include <stddef.h>

#define TAG(a, b, c, d) ((DWORD)(a) | (DWORD)(b) << 8 | (DWORD)(c) << 16 | (DWORD)(d) << 24)

static UINT be16(const BYTE *p) { return (UINT)p[0] << 8 | p[1]; }
static DWORD be32(const BYTE *p) { return (DWORD)be16(p) << 16 | be16(p + 2); }

/* The last few character tables. A font is recognised by its content, since
   font handles are reused: the 'head' table holds a checksum of the file. */
#define KEY_HEAD 54
#define KEY_CMAP 128
#define NCACHE 8
typedef struct {
    BYTE key[KEY_HEAD + KEY_CMAP];
    BYTE *data;
    DWORD size;
    DWORD sub;      /* offset of the chosen subtable, 0 if none is usable */
    int symbol;
    WORD *rev;      /* the character of each glyph, made when needed */
    GLYPHSET *ranges;   /* GetFontUnicodeRanges, made when needed */
    WORD code[256]; /* symbol fonts: the glyph of each character code */
    DWORD used;
} FONTMAP;
static FONTMAP cache[NCACHE];
static DWORD tick;

/* InterlockedExchange exists everywhere; critical sections would need an
   initialiser that runs before the first caller. */
static LONG lock;
static void enter(void) { while (InterlockedExchange(&lock, 1)) Sleep(1); }
static void leave(void) { InterlockedExchange(&lock, 0); }

static UINT lookup4(const BYTE *t, DWORD len, UINT ch)
{
    UINT n, lo, hi, start, delta, ro, g;
    DWORD at;
    if (len < 16) return 0;
    n = be16(t + 6) / 2;
    if (!n || 16 + (DWORD)n * 8 > len) return 0;
    for (lo = 0, hi = n; lo < hi; ) {
        UINT mid = (lo + hi) / 2;
        if (be16(t + 14 + mid * 2) < ch) lo = mid + 1; else hi = mid;
    }
    if (lo == n) return 0;
    start = be16(t + 16 + n * 2 + lo * 2);
    if (ch < start) return 0;
    delta = be16(t + 16 + n * 4 + lo * 2);
    at = 16 + n * 6 + lo * 2;
    ro = be16(t + at);
    if (!ro) return (ch + delta) & 0xFFFF;
    at += ro + (ch - start) * 2;
    if (at + 2 > len) return 0;
    g = be16(t + at);
    return g ? (g + delta) & 0xFFFF : 0;
}

static UINT lookup12(const BYTE *t, DWORD len, DWORD ch)
{
    DWORD n, lo, hi;
    if (len < 16) return 0;
    n = be32(t + 12);
    if (n > (len - 16) / 12) return 0;
    for (lo = 0, hi = n; lo < hi; ) {
        DWORD mid = (lo + hi) / 2;
        if (be32(t + 16 + mid * 12 + 4) < ch) lo = mid + 1; else hi = mid;
    }
    if (lo == n || ch < be32(t + 16 + lo * 12)) return 0;
    return (UINT)(be32(t + 16 + lo * 12 + 8) + ch - be32(t + 16 + lo * 12)) & 0xFFFF;
}

static UINT lookup(const FONTMAP *f, UINT ch)
{
    const BYTE *t = f->data + f->sub;
    DWORD len = f->size - f->sub;
    UINT first;
    switch (be16(t)) {
    case 0:
        return ch < 256 && 6 + ch < len ? t[6 + ch] : 0;
    case 4:
        return lookup4(t, len, ch);
    case 6:
        if (len < 10) return 0;
        first = be16(t + 6);
        if (ch < first || ch - first >= be16(t + 8) || 12 + (ch - first) * 2 > len) return 0;
        return be16(t + 10 + (ch - first) * 2);
    case 12:
        return lookup12(t, len, ch);
    }
    return 0;
}

/* Windows Unicode first, then other Unicode tables, symbol fonts, Macintosh. */
static void choose(FONTMAP *f)
{
    UINT i, n;
    int best = 0;
    f->sub = 0;
    f->symbol = 0;
    if (f->size < 4) return;
    n = be16(f->data + 2);
    for (i = 0; i < n && 4 + (i + 1) * 8 <= f->size; i++) {
        const BYTE *r = f->data + 4 + i * 8;
        UINT pid = be16(r), eid = be16(r + 2), fmt;
        DWORD off = be32(r + 4);
        int score = 0;
        if (off < 4 || off > f->size - 4) continue;
        fmt = be16(f->data + off);
        if (fmt != 0 && fmt != 4 && fmt != 6 && fmt != 12) continue;
        if (pid == 3 && eid == 1) score = 5;
        else if (pid == 3 && eid == 10) score = 4;
        else if (pid == 0 && eid != 5) score = 3;
        else if (pid == 3 && eid == 0) score = 2;
        else if (pid == 1 && eid == 0) score = 1;
        if (score > best) {
            best = score;
            f->sub = off;
            f->symbol = score == 2;
        }
    }
    memset(f->code, 0, sizeof f->code);
    if (f->symbol)
        for (i = 0x20; i < 256; i++)
            f->code[i] = (WORD)lookup(f, 0xF000 + i);
}

/* Call with the lock held. NULL when this is not a TrueType font. */
static FONTMAP *font_map(HDC hdc)
{
    BYTE key[KEY_HEAD + KEY_CMAP];
    DWORD size, part;
    int i, old = 0;
    FONTMAP *f;

    memset(key, 0, sizeof key);
    size = GetFontData(hdc, TAG('c', 'm', 'a', 'p'), 0, 0, 0);
    if (size == GDI_ERROR || size < 4)
        return 0;
    if (GetFontData(hdc, TAG('h', 'e', 'a', 'd'), 0, key, KEY_HEAD) == GDI_ERROR)
        return 0;
    part = size < KEY_CMAP ? size : KEY_CMAP;
    if (GetFontData(hdc, TAG('c', 'm', 'a', 'p'), 0, key + KEY_HEAD, part) == GDI_ERROR)
        return 0;
    for (i = 0; i < NCACHE; i++) {
        f = &cache[i];
        if (f->data && f->size == size && !memcmp(f->key, key, sizeof key)) {
            f->used = ++tick;
            return f;
        }
        if (!f->data || (cache[old].data && f->used < cache[old].used))
            old = i;
    }
    f = &cache[old];
    if (f->data) HeapFree(GetProcessHeap(), 0, f->data);
    if (f->rev) HeapFree(GetProcessHeap(), 0, f->rev);
    f->rev = 0;
    if (f->ranges) HeapFree(GetProcessHeap(), 0, f->ranges);
    f->ranges = 0;
    f->data = (BYTE *)HeapAlloc(GetProcessHeap(), 0, size);
    if (!f->data)
        return 0;
    f->size = size;
    if (GetFontData(hdc, TAG('c', 'm', 'a', 'p'), 0, f->data, size) != size) {
        HeapFree(GetProcessHeap(), 0, f->data);
        f->data = 0;
        return 0;
    }
    memcpy(f->key, key, sizeof key);
    f->used = ++tick;
    choose(f);
    return f;
}

int w9xf_nt3(void)
{
    return (GetVersion() & 0x800000FF) < 4;
}

/* Glyph -> lowest character that has it (symbol fonts: their 8-bit code).
   Call with the lock held. */
static void build_rev(FONTMAP *f)
{
    UINT c, k;
    if (!f || f->rev || !f->sub)
        return;
    f->rev = (WORD *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 0x10000 * sizeof(WORD));
    if (!f->rev)
        return;
    if (f->symbol) {
        for (c = 0x20; c < 256; c++)
            if (!f->rev[f->code[c]]) f->rev[f->code[c]] = (WORD)c;
    } else {
        for (c = 0x20; c < 0xFFFF; c++) {
            k = lookup(f, c);
            if (!f->rev[k]) f->rev[k] = (WORD)c;
        }
    }
    f->rev[0] = 0;
}

/* NT 3.51 draws and measures characters only: with a glyph index, ExtTextOut
   draws nothing (and reports success) and GetGlyphOutline fails. Translate
   glyphs to characters. Bitmap fonts need none, w9xf_glyphs gives their
   characters as glyphs. A glyph that no character has becomes a space; web
   fonts have none of those, see w9xf_add_chars. Returns 0 on other systems. */
int w9xf_chars(HDC hdc, const WORD *g, int n, WORD *out)
{
    if (!w9xf_nt3())
        return 0;
    w9xf_glyph_chars(hdc, g, n, out);   /* without a map: glyphs as they are */
    return 1;
}

/* The same translation on any system. Windows 9x printer drivers (PSCRIPT.DRV
   among them) print nothing for glyph indices, only for characters.
   Returns 0 when the font has no character map (out is then a copy of g). */
int w9xf_glyph_chars(HDC hdc, const WORD *g, int n, WORD *out)
{
    FONTMAP *f;
    int i;
    enter();
    f = font_map(hdc);
    build_rev(f);
    for (i = 0; i < n; i++) {
        out[i] = !f ? g[i] : f->rev ? f->rev[g[i]] : 0;
        if (!out[i]) out[i] = ' ';
    }
    leave();
    return f != 0;
}

static void put16(BYTE *p, UINT v) { p[0] = (BYTE)(v >> 8); p[1] = (BYTE)v; }
static void put32(BYTE *p, DWORD v) { put16(p, v >> 16); put16(p + 2, v & 0xFFFF); }

static DWORD checksum(const BYTE *p, DWORD len)
{
    DWORD sum = 0;
    for (; len >= 4; p += 4, len -= 4) sum += be32(p);
    return sum;
}

/* NT 3.51 again: web fonts swap characters for glyphs that have no character
   (Google's font does so for G, y and the comma), and those can't be drawn
   there. Returns a copy of the font that gives them characters nobody uses:
   surrogates, which mean nothing to NT 3.51. NULL if there is nothing to do or
   the font is too unusual; free it with HeapFree. */
BYTE *w9xf_add_chars(const BYTE *font, DWORD len, DWORD *newlen)
{
    HANDLE heap = GetProcessHeap();
    const BYTE *cmap = 0, *sub;
    BYTE *out = 0, *t;
    WORD *map = 0;      /* the glyph of each character */
    BYTE *has = 0;      /* does this glyph have a character? */
    DWORD cmaplen = 0, off, at, sublen, size, head = 0, dir = 0, rec = 0;
    UINT i, n, c, g, glyphs = 0, segs, added = 0;

    if (len < 12 || len > 0x4000000 || be32(font) != 0x00010000)
        return 0;
    n = be16(font + 4);
    if (12 + (DWORD)n * 16 > len)
        return 0;
    for (i = 0; i < n; i++) {
        const BYTE *r = font + 12 + i * 16;
        DWORD o = be32(r + 8), l = be32(r + 12);
        if (o > len || l > len - o)
            return 0;
        if (!memcmp(r, "cmap", 4)) { dir = 12 + i * 16; cmap = font + o; cmaplen = l; }
        if (!memcmp(r, "maxp", 4) && l >= 6) glyphs = be16(font + o + 4);
        if (!memcmp(r, "head", 4) && l >= KEY_HEAD) head = o;
    }
    if (!cmap || cmaplen < 4 || !glyphs || !head)
        return 0;
    n = be16(cmap + 2);
    for (i = 0; i < n && 4 + (i + 1) * 8 <= cmaplen; i++)
        if (be16(cmap + 4 + i * 8) == 3 && be16(cmap + 6 + i * 8) == 1)
            rec = 4 + i * 8;
    if (!rec)
        return 0;
    off = be32(cmap + rec + 4);
    if (off > cmaplen || cmaplen - off < 16 || be16(cmap + off) != 4)
        return 0;
    sub = cmap + off;

    map = (WORD *)HeapAlloc(heap, HEAP_ZERO_MEMORY, 0x10000 * sizeof(WORD));
    has = (BYTE *)HeapAlloc(heap, HEAP_ZERO_MEMORY, 0x10000);
    if (!map || !has)
        goto done;
    for (c = 0; c < 0xFFFF; c++) {
        map[c] = (WORD)lookup4(sub, cmaplen - off, c);
        has[map[c]] = 1;
    }
    for (g = 1, c = 0xD800; g < glyphs && c < 0xE000; g++) {
        if (has[g]) continue;
        while (c < 0xE000 && map[c]) c++;
        if (c == 0xE000) break;
        map[c++] = (WORD)g;
        added++;
    }
    if (!added)
        goto done;

    /* one segment for each run of characters whose glyphs follow each other */
    for (segs = 1, c = 0; c < 0xFFFF; c++)
        if (map[c] && (!c || !map[c - 1] || map[c] != map[c - 1] + 1)) segs++;
    sublen = 16 + segs * 8;
    if (sublen > 0xFFFF)
        goto done;
    at = (len + 3) & ~3u;                       /* the new table: the old one, */
    off = (cmaplen + 3) & ~3u;                  /* then the new subtable */
    size = at + off + sublen;                   /* a multiple of 4 */
    out = (BYTE *)HeapAlloc(heap, HEAP_ZERO_MEMORY, size);
    if (!out)
        goto done;
    memcpy(out, font, len);
    memcpy(out + at, cmap, cmaplen);
    put32(out + at + rec + 4, off);

    t = out + at + off;
    put16(t, 4);
    put16(t + 2, sublen);
    put16(t + 6, segs * 2);
    for (i = 1, n = 0; i * 2 <= segs; i *= 2) n++;
    put16(t + 8, i * 2);
    put16(t + 10, n);
    put16(t + 12, (segs - i) * 2);
    for (n = 0, c = 0; c < 0xFFFF; c++) {
        if (!map[c]) continue;
        i = c;
        while (c + 1 < 0xFFFF && map[c + 1] && map[c + 1] == map[c] + 1) c++;
        put16(t + 14 + n * 2, c);                               /* last */
        put16(t + 16 + segs * 2 + n * 2, i);                    /* first */
        put16(t + 16 + segs * 4 + n * 2, (map[i] - i) & 0xFFFF);
        n++;
    }
    put16(t + 14 + n * 2, 0xFFFF);
    put16(t + 16 + segs * 2 + n * 2, 0xFFFF);
    put16(t + 16 + segs * 4 + n * 2, 1);

    put32(out + dir + 4, checksum(out + at, off + sublen));
    put32(out + dir + 8, at);
    put32(out + dir + 12, off + sublen);
    put32(out + head + 8, 0);
    put32(out + head + 8, 0xB1B0AFBA - checksum(out, size));
    *newlen = size;
done:
    if (map) HeapFree(heap, 0, map);
    if (has) HeapFree(heap, 0, has);
    return out;
}

/* NT 4 numbers the glyphs of symbol fonts (Symbol, Wingdings, Marlett) by
   character code, while everything in Darkside uses the numbers in the font
   file. Returns 1 when g had to be translated into out. */
int w9xf_nt4_symbol(HDC hdc, const WORD *g, int n, WORD *out)
{
    FONTMAP *f;
    int i, c, yes;
    if ((GetVersion() & 0x800000FF) != 4 || GetTextCharset(hdc) != SYMBOL_CHARSET)
        return 0;
    enter();
    f = font_map(hdc);
    yes = f && f->symbol;
    for (i = 0; yes && i < n; i++) {
        out[i] = 0;
        for (c = 0x20; g[i] && c < 256; c++)
            if (f->code[c] == g[i]) {
                out[i] = (WORD)c;
                break;
            }
    }
    leave();
    return yes;
}

/* Bitmap and vector fonts, NT only. */
typedef DWORD (WINAPI *PLACE)(HDC, LPCWSTR, int, int, LPGCP_RESULTSW, DWORD);
static int place(HDC hdc, const WCHAR *s, int n, WORD *out)
{
    static PLACE p;
    GCP_RESULTSW r;
    if (w9xu_is9x()) return 0;
    if (w9xf_nt3()) {       /* not implemented there; see w9xf_chars */
        for (; n > 0; n--) *out++ = *s++;
        return 1;
    }
    if (!p) p = (PLACE)w9xu_real("gdi32.dll", "GetCharacterPlacementW");
    if (!p) return 0;
    memset(&r, 0, sizeof r);
    r.lStructSize = sizeof r;
    r.lpGlyphs = (LPWSTR)out;
    r.nGlyphs = (UINT)n;
    out[0] = 0;
    return p(hdc, s, n, 0, &r, 0) && r.nGlyphs == (UINT)n;
}

static UINT font_codepage(HDC hdc)
{
    CHARSETINFO ci;
    int cs = GetTextCharset(hdc);
    if (cs == OEM_CHARSET) return GetOEMCP();
    if (cs != SYMBOL_CHARSET && TranslateCharsetInfo((DWORD *)(UINT_PTR)(UINT)cs, &ci, TCI_SRCCHARSET))
        return ci.ciACP;
    return CP_ACP;
}

/* NT 4's bitmap fonts claim all of 0x20-0xFF, but most of 0x7F-0x9F (dots,
   dashes, curly quotes) is empty and drawn like the font's default
   character, a bar. Does c look like that? */
static int empty_slot(HDC hdc, BYTE c, const TEXTMETRICA *tm)
{
    enum { ROW = 16, MAXH = 64 };       /* 128 x 64 pixels are enough to compare */
    HFONT font = (HFONT)GetCurrentObject(hdc, OBJ_FONT);
    HDC dc;
    HBITMAP bm;
    HGDIOBJ oldf, oldb;
    BYTE bits[2][ROW * MAXH];
    char ch[2];
    SIZE sz[2];
    int i, same = 0;
    if (c < 0x7F || c > 0x9F || tm->tmDefaultChar < 0x7F || tm->tmDefaultChar > 0x9F)
        return 0;
    if (c == tm->tmDefaultChar)
        return 1;
    dc = CreateCompatibleDC(0);
    bm = CreateBitmap(ROW * 8, MAXH, 1, 1, 0);
    if (dc && bm) {
        oldf = SelectObject(dc, font);
        oldb = SelectObject(dc, bm);
        ch[0] = (char)c;
        ch[1] = (char)tm->tmDefaultChar;
        for (i = 0; i < 2; i++) {
            memset(bits[i], i, sizeof bits[i]);
            PatBlt(dc, 0, 0, ROW * 8, MAXH, WHITENESS);
            sz[i].cx = -1 - i;
            GetTextExtentPoint32A(dc, &ch[i], 1, &sz[i]);
            TextOutA(dc, 8, 0, &ch[i], 1);
            GetBitmapBits(bm, sizeof bits[i], bits[i]);
        }
        same = sz[0].cx == sz[1].cx && !memcmp(bits[0], bits[1], sizeof bits[0]);
        SelectObject(dc, oldb);
        SelectObject(dc, oldf);
    }
    if (bm) DeleteObject(bm);
    if (dc) DeleteDC(dc);
    return same;
}

/* Glyph indices for n characters; missing ones get `missing`. */
int w9xf_glyphs(HDC hdc, const WCHAR *s, int n, WORD *out, WORD missing, int *nmissing)
{
    FONTMAP *f;
    int i, miss = 0;
    enter();
    f = font_map(hdc);
    if (f) {
        for (i = 0; i < n; i++) {
            UINT g = 0;
            if (f->sub) {
                g = lookup(f, s[i]);
                if (!g && f->symbol && s[i] < 0x100)
                    g = lookup(f, 0xF000 + s[i]);
            }
            if (!g) { miss++; g = missing; }
            out[i] = (WORD)g;
        }
        leave();
    } else {
        UINT cp;
        TEXTMETRICA tm;
        leave();
        if (!GetTextMetricsA(hdc, &tm) || (tm.tmPitchAndFamily & TMPF_TRUETYPE))
            return 0;
        cp = font_codepage(hdc);
        for (i = 0; i < n; i++) {
            char a[4];
            BOOL dflt = FALSE;
            int k = WideCharToMultiByte(cp, 0, &s[i], 1, a, sizeof a, 0, &dflt);
            WCHAR back = 0;
            if (k == 1)
                MultiByteToWideChar(cp, 0, a, 1, &back, 1);
            if (!k || dflt || (k == 1 && (back != s[i] || (BYTE)a[0] < tm.tmFirstChar ||
                                         (BYTE)a[0] > tm.tmLastChar ||
                                         empty_slot(hdc, (BYTE)a[0], &tm)))) {
                miss++;
                out[i] = missing;
            } else if (!place(hdc, &s[i], 1, &out[i])) {
                return 0;
            }
        }
    }
    if (nmissing) *nmissing = miss;
    return 1;
}

/* GetFontUnicodeRanges, from Windows 2000 on: the characters the font has,
   from its character table. cairo needs it to print text (it turns glyphs
   back into characters for the printer), and calls it for every glyph, so the
   answer is kept with the table. */
DWORD WINAPI w9x_GetFontUnicodeRanges(HDC hdc, LPGLYPHSET gs)
{
    FONTMAP *f;
    DWORD size = 0;
    enter();
    f = font_map(hdc);
    if (f && f->sub && !f->ranges) {
        DWORD c, n = 0, total = 0;
        int pass;
        for (pass = 0; pass < 2; pass++) {
            DWORD k = 0;
            int in = 0;
            for (c = 0; c <= 0xFFFF; c++) {
                int has = c < 0xFFFF && lookup(f, c) != 0;
                if (has && !in) {
                    if (pass) { f->ranges->ranges[k].wcLow = (WCHAR)c; f->ranges->ranges[k].cGlyphs = 0; }
                    k++;
                }
                if (has) {
                    if (pass) f->ranges->ranges[k - 1].cGlyphs++;
                    else total++;
                }
                in = has;
            }
            if (!pass) {
                n = k;
                size = (DWORD)(offsetof(GLYPHSET, ranges) + (n ? n : 1) * sizeof(WCRANGE));
                f->ranges = (GLYPHSET *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, size);
                if (!f->ranges)
                    break;
                f->ranges->cbThis = size;
                f->ranges->cGlyphsSupported = total;
                f->ranges->cRanges = n;
            }
        }
    }
    if (f && f->ranges) {
        size = f->ranges->cbThis;
        if (gs)
            memcpy(gs, f->ranges, size);
    }
    leave();
    return size;
}

/* Windows 9x with ClearType switched on (Microsoft Reader's ClearType
   rasterizer, which Revolutions Pack sets up for GDI): GDI draws ClearType
   glyphs, which are wider than the outline metrics that GetGlyphOutline and
   Uniscribe report (14 px Arial: m 13 instead of 11, W 15 instead of 13).
   Placed by those, wide letters run into their neighbours. GDI measures
   characters with the ClearType widths, so measure glyphs through theirs. */
int w9xf_cleartype(void)
{
    typedef BOOL (WINAPI *SPI)(UINT, UINT, PVOID, UINT);
    static SPI spi;
    UINT type = 0;
    if (!w9xu_is9x())
        return 0;
    if (!spi)
        spi = (SPI)w9xu_real("user32.dll", "SystemParametersInfoA");
    if (!spi)
        return 0;
    /* Only the type counts: GDI goes on drawing ClearType with font smoothing
       switched off. And go by the value, not the result: on Me with ClearType
       set up, SPI_GETFONTSMOOTHINGTYPE gives 2 but returns FALSE. Measuring
       characters is right without ClearType too, so a stale 2 does no harm. */
    spi(SPI_GETFONTSMOOTHINGTYPE, 0, &type, 0);
    return type == FE_FONTSMOOTHINGCLEARTYPE;
}

/* Widths of n glyphs as GDI measures their characters. w[i] is -1 for a glyph
   that no character has (a ligature, say): measure it some other way.
   Returns 0 when the font has no usable character map. */
int w9xf_ct_widths(HDC hdc, const WORD *g, UINT first, int n, int *w)
{
    typedef BOOL (WINAPI *EXT)(HDC, LPCWSTR, int, LPSIZE);
    static EXT ext;
    HFONT font = (HFONT)GetCurrentObject(hdc, OBJ_FONT);
    HDC dc;
    HGDIOBJ old;
    FONTMAP *f;
    int i, ok = 0;

    if (!ext)
        ext = (EXT)w9xu_real("gdi32.dll", "GetTextExtentPoint32W");
    /* A DC of our own, as in w9xf_widths: the caller's may have a transform. */
    dc = font && ext ? CreateCompatibleDC(0) : 0;
    if (!dc)
        return 0;
    old = SelectObject(dc, font);
    enter();
    f = font_map(dc);
    if (f && !f->symbol) {
        build_rev(f);
        if (f->rev) {
            for (i = 0; i < n; i++) {
                WORD gi = g ? g[i] : (WORD)(first + (UINT)i);
                WCHAR ch = f->rev[gi];
                SIZE sz;
                w[i] = -1;
                if (ch && (ch < 0xD800 || ch > 0xDFFF) && ext(dc, &ch, 1, &sz))
                    w[i] = sz.cx;   /* includes the overhang of imitated bold */
            }
            ok = 1;
        }
    }
    leave();
    SelectObject(dc, old);
    DeleteDC(dc);
    return ok;
}

/* Widths of n glyphs, as GetCharWidth32 gives for their characters. */
int w9xf_widths(HDC hdc, const WORD *g, UINT first, int n, int *w)
{
    typedef DWORD (WINAPI *OUTL)(HDC, UINT, UINT, LPGLYPHMETRICS, DWORD, LPVOID, const MAT2 *);
    typedef BOOL (WINAPI *WID)(HDC, UINT, UINT, LPINT);
    static OUTL outl;
    static WID wid;
    HFONT font = (HFONT)GetCurrentObject(hdc, OBJ_FONT);
    HDC dc;
    HGDIOBJ old;
    TEXTMETRICA tm;
    int i, ok = 0;

    if (!outl)
        outl = (OUTL)w9xu_real("gdi32.dll", w9xu_is9x() ? "GetGlyphOutlineA" : "GetGlyphOutlineW");
    /* A DC of our own: GetGlyphOutline answers in device units, and the
       caller's DC may have a transform. */
    dc = font && outl ? CreateCompatibleDC(0) : 0;
    if (!dc)
        return 0;
    old = SelectObject(dc, font);
    if (!GetTextMetricsA(dc, &tm))
        goto done;
    if (tm.tmPitchAndFamily & TMPF_TRUETYPE) {
        MAT2 m;     /* not const: 9x rejects one in read-only memory */
        memset(&m, 0, sizeof m);
        m.eM11.value = m.eM22.value = 1;
        for (i = 0; i < n; i++) {
            GLYPHMETRICS gm;
            WORD gi = g ? g[i] : (WORD)(first + (UINT)i);
            WORD in = gi;
            UINT index = w9xf_chars(dc, &in, 1, &gi) ? 0 : GGO_GLYPH_INDEX;
            w9xf_nt4_symbol(dc, &in, 1, &gi);
            if (outl(dc, gi, GGO_METRICS | index, &gm, 0, 0, &m) == GDI_ERROR &&
                outl(dc, gi, GGO_NATIVE | index, &gm, 0, 0, &m) == GDI_ERROR)
                goto done;
            w[i] = gm.gmCellIncX;
            if (w9xu_is9x())
                w[i] += tm.tmOverhang;  /* imitated bold; NT has it in gmCellIncX */
        }
        ok = 1;
    } else {
        /* find the character that has this glyph */
        WCHAR ch[256];
        WORD gl[256];
        int c, k = 0;
        UINT cp = font_codepage(dc);
        if (!wid) wid = (WID)w9xu_real("gdi32.dll", "GetCharWidth32W");
        if (w9xu_is9x() || !wid) goto done;
        for (c = tm.tmFirstChar; c <= tm.tmLastChar; c++) {
            char a = (char)c;
            if (MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, &a, 1, &ch[k], 1) == 1 &&
                place(dc, &ch[k], 1, &gl[k]))
                k++;
        }
        for (i = 0; i < n; i++) {
            UINT gi = g ? g[i] : first + (UINT)i;
            w[i] = tm.tmAveCharWidth;
            for (c = 0; c < k; c++)
                if (gl[c] == gi) {
                    wid(dc, ch[c], ch[c], &w[i]);
                    break;
                }
        }
        ok = 1;
    }
done:
    SelectObject(dc, old);
    DeleteDC(dc);
    return ok;
}
