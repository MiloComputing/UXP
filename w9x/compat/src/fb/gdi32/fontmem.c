/* AddFontMemResourceEx / RemoveFontMemResourceEx for Windows 9x.
   9x GDI can only load fonts from files, so write the data to a temporary
   .ttf and add that. Mozilla renames web fonts to a unique GUID-like family
   name first, so the font being visible system-wide doesn't clash. */
#include "w9xutil.h"
#include "cmap.h"

typedef struct {
    DWORD magic;
    char path[MAX_PATH];
} W9XFONTMEM;
#define FONTMEM_MAGIC 0x57394D46 /* 'W9MF' */

HANDLE WINAPI w9x_AddFontMemResourceEx(PVOID data, DWORD len, PVOID reserved, DWORD *numFonts)
{
    static LONG counter;
    char dir[MAX_PATH];
    W9XFONTMEM *f;
    HANDLE h;
    DWORD written, n, i;
    int added;
    BYTE *copy;
    (void)reserved;
    if (!data || !len || !numFonts) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!GetTempPathA(MAX_PATH, dir))
        return 0;
    f = (W9XFONTMEM *)HeapAlloc(GetProcessHeap(), 0, sizeof *f);
    if (!f)
        return 0;
    f->magic = FONTMEM_MAGIC;
    /* <temp>\wf<pid>_<n>.ttf */
    n = (DWORD)InterlockedIncrement(&counter);
    {
        /* <temp>\wf<pid hex>_<n hex>.ttf, without user32's wsprintf */
        static const char hex[] = "0123456789abcdef";
        char *p = f->path;
        const char *s;
        DWORD v;
        int k;
        for (s = dir; *s && p < f->path + MAX_PATH - 32; ) *p++ = *s++;
        *p++ = 'w'; *p++ = 'f';
        for (v = GetCurrentProcessId(), k = 28; k >= 0; k -= 4) *p++ = hex[(v >> k) & 15];
        *p++ = '_';
        for (v = n, k = 28; k >= 0; k -= 4) *p++ = hex[(v >> k) & 15];
        for (s = ".ttf"; *s; ) *p++ = *s++;
        *p = 0;
    }
    h = CreateFileA(f->path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, 0);
    if (h == INVALID_HANDLE_VALUE) {
        HeapFree(GetProcessHeap(), 0, f);
        return 0;
    }
    copy = w9xf_nt3() ? w9xf_add_chars((const BYTE *)data, len, &len) : 0;
    i = WriteFile(h, copy ? copy : data, len, &written, 0);
    CloseHandle(h);
    if (copy) HeapFree(GetProcessHeap(), 0, copy);
    if (!i || written != len) {
        DeleteFileA(f->path);
        HeapFree(GetProcessHeap(), 0, f);
        return 0;
    }
    added = AddFontResourceA(f->path);
    {
        char d[40], *q = d;
        DWORD v = len;
        int k;
        for (k = 28; k >= 0; k -= 4) *q++ = "0123456789abcdef"[(v >> k) & 15];
        *q++ = ' '; *q++ = (char)('0' + (added > 9 ? 9 : added < 0 ? 0 : added)); *q = 0;
        w9xu_logf("AddFontMemResourceEx len,added", d, GetLastError());
    }
    if (added <= 0) {
        DeleteFileA(f->path);
        HeapFree(GetProcessHeap(), 0, f);
        return 0;
    }
    *numFonts = (DWORD)added;
    return (HANDLE)f;
}

BOOL WINAPI w9x_RemoveFontMemResourceEx(HANDLE h)
{
    W9XFONTMEM *f = (W9XFONTMEM *)h;
    if (!f || f->magic != FONTMEM_MAGIC) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    RemoveFontResourceA(f->path);
    DeleteFileA(f->path);
    f->magic = 0;
    HeapFree(GetProcessHeap(), 0, f);
    return TRUE;
}
