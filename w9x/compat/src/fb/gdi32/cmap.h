#ifndef W9XF_CMAP_H
#define W9XF_CMAP_H
#include <windows.h>
int w9xf_glyphs(HDC hdc, const WCHAR *s, int n, WORD *out, WORD missing, int *nmissing);
int w9xf_widths(HDC hdc, const WORD *g, UINT first, int n, int *w);
int w9xf_cleartype(void);
int w9xf_ct_widths(HDC hdc, const WORD *g, UINT first, int n, int *w);
int w9xf_nt3(void);
int w9xf_chars(HDC hdc, const WORD *g, int n, WORD *out);
int w9xf_glyph_chars(HDC hdc, const WORD *g, int n, WORD *out);
BYTE *w9xf_add_chars(const BYTE *font, DWORD len, DWORD *newlen);
int w9xf_nt4_symbol(HDC hdc, const WORD *g, int n, WORD *out);
#endif
