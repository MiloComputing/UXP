/* gdi32 functions that NT 3.51 exports but has not implemented: they fail with
   ERROR_CALL_NOT_IMPLEMENTED. */
#include "w9xutil.h"

struct enum_args { FONTENUMPROCW fn; LPARAM lp; BYTE charset; };

static int CALLBACK enum_proc(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD type, LPARAM lp)
{
    const struct enum_args *a = (const struct enum_args *)lp;
    ENUMLOGFONTEXW e;
    NEWTEXTMETRICEXW m;
    if (a->charset != DEFAULT_CHARSET && a->charset != lf->lfCharSet)
        return 1;
    ZeroMemory(&e, sizeof e);
    ZeroMemory(&m, sizeof m);       /* ntmFontSig: unknown */
    CopyMemory(&e, lf, sizeof(ENUMLOGFONTW));
    CopyMemory(&m.ntmTm, tm, type & TRUETYPE_FONTTYPE ? sizeof(NEWTEXTMETRICW) : sizeof(TEXTMETRICW));
    return a->fn((const LOGFONTW *)&e, (const TEXTMETRICW *)&m, type, a->lp);
}

int WINAPI w9x_EnumFontFamiliesExW(HDC dc, LPLOGFONTW lf, FONTENUMPROCW fn, LPARAM lp, DWORD flags)
{
    struct enum_args a;
    (void)flags;
    a.fn = fn;
    a.lp = lp;
    a.charset = lf ? lf->lfCharSet : DEFAULT_CHARSET;
    return EnumFontFamiliesW(dc, lf && lf->lfFaceName[0] ? lf->lfFaceName : 0, enum_proc, (LPARAM)&a);
}

BOOL WINAPI w9x_TranslateCharsetInfo(DWORD *src, LPCHARSETINFO out, DWORD flags)
{
    /* charset, code page, bit in fsCsb[0] */
    static const struct { BYTE cs, bit; WORD cp; } t[] = {
        { ANSI_CHARSET, 0, 1252 }, { EASTEUROPE_CHARSET, 1, 1250 }, { RUSSIAN_CHARSET, 2, 1251 },
        { GREEK_CHARSET, 3, 1253 }, { TURKISH_CHARSET, 4, 1254 }, { HEBREW_CHARSET, 5, 1255 },
        { ARABIC_CHARSET, 6, 1256 }, { BALTIC_CHARSET, 7, 1257 }, { VIETNAMESE_CHARSET, 8, 1258 },
        { THAI_CHARSET, 16, 874 }, { SHIFTJIS_CHARSET, 17, 932 }, { GB2312_CHARSET, 18, 936 },
        { HANGUL_CHARSET, 19, 949 }, { CHINESEBIG5_CHARSET, 20, 950 }, { JOHAB_CHARSET, 21, 1361 },
        { SYMBOL_CHARSET, 31, CP_SYMBOL },
    };
    unsigned i;
    for (i = 0; i < sizeof t / sizeof *t; i++) {
        /* a value for the first two, a pointer to fsCsb for the third */
        if (flags == TCI_SRCCHARSET ? (DWORD)(DWORD_PTR)src == t[i].cs :
            flags == TCI_SRCCODEPAGE ? (DWORD)(DWORD_PTR)src == t[i].cp :
            flags == TCI_SRCFONTSIG ? (src[0] >> t[i].bit & 1) : 0) {
            ZeroMemory(out, sizeof *out);
            out->ciCharset = t[i].cs;
            out->ciACP = t[i].cp;
            out->fs.fsCsb[0] = 1u << t[i].bit;
            return TRUE;
        }
    }
    SetLastError(ERROR_INVALID_PARAMETER);
    return FALSE;
}

int WINAPI w9x_GetTextCharset(HDC dc)
{
    TEXTMETRICW tm;
    return GetTextMetricsW(dc, &tm) ? tm.tmCharSet : DEFAULT_CHARSET;
}
