/* MultiByteToWideChar and WideCharToMultiByte with CP_UTF8 for Windows 95 and
   NT 3.51, which refuse that code page. Everything else goes to the system. */
#include "w9xutil.h"

typedef int (WINAPI *MB)(UINT, DWORD, LPCSTR, int, LPWSTR, int);
typedef int (WINAPI *WC)(UINT, DWORD, LPCWSTR, int, LPSTR, int, LPCSTR, LPBOOL);

static int no_utf8(void)
{
    static int v = -1;
    if (v < 0) {
        DWORD w = GetVersion();
        v = (w & 0x80000000) ? HIBYTE(LOWORD(w)) < 10 : LOBYTE(w) < 4;
    }
    return v;
}

/* Decode one character. Returns the bytes used; *ok = 0 for invalid input, for
   which as many bytes are used as could have begun a character. */
static int decode(const unsigned char *s, int n, DWORD *out, int *ok)
{
    static const DWORD least[5] = { 0, 0, 0x80, 0x800, 0x10000 };
    DWORD c = s[0];
    int len, i;
    *ok = 1;
    if (c < 0x80) { *out = c; return 1; }
    len = c >= 0xC2 && c <= 0xDF ? 2 : (c & 0xF0) == 0xE0 ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 0;
    *out = 0xFFFD;
    if (!len) { *ok = 0; return 1; }
    c &= 0x7F >> len;
    for (i = 1; i < len; i++) {
        if (i >= n || (s[i] & 0xC0) != 0x80) { *ok = 0; return i; }
        c = c << 6 | (s[i] & 0x3F);
        /* too long, a surrogate, or too large: known after the second byte */
        if (i == 1 && len > 2) {
            DWORD low = c << 6 * (len - 2), high = low | ((1 << 6 * (len - 2)) - 1);
            if (high < least[len] || (low >= 0xD800 && high <= 0xDFFF) || low > 0x10FFFF) {
                *ok = 0;
                return 1;
            }
        }
    }
    *out = c;
    return len;
}

int WINAPI w9x_MultiByteToWideChar(UINT cp, DWORD flags, LPCSTR src, int n, LPWSTR dst, int size)
{
    static MB real;
    const unsigned char *s = (const unsigned char *)src;
    int i, k = 0, ok;
    DWORD c;
    if (cp != CP_UTF8 || !no_utf8()) {
        if (!real) real = (MB)w9xu_real("kernel32.dll", "MultiByteToWideChar");
        return real(cp, flags, src, n, dst, size);
    }
    if (!src || !n || size < 0 || (size && !dst)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (n < 0) { for (n = 0; s[n]; n++) ; n++; }
    for (i = 0; i < n; ) {
        i += decode(s + i, n - i, &c, &ok);
        if (!ok && (flags & MB_ERR_INVALID_CHARS)) {
            SetLastError(ERROR_NO_UNICODE_TRANSLATION);
            return 0;
        }
        if (size) {
            if (k + (c > 0xFFFF) >= size) {
                SetLastError(ERROR_INSUFFICIENT_BUFFER);
                return 0;
            }
            if (c > 0xFFFF) {
                dst[k] = (WCHAR)(0xD7C0 + (c >> 10));
                dst[k + 1] = (WCHAR)(0xDC00 + (c & 0x3FF));
            } else {
                dst[k] = (WCHAR)c;
            }
        }
        k += 1 + (c > 0xFFFF);
    }
    return k;
}

int WINAPI w9x_WideCharToMultiByte(UINT cp, DWORD flags, LPCWSTR s, int n, LPSTR dst, int size,
                                   LPCSTR def, LPBOOL used)
{
    static WC real;
    int i, k = 0, len;
    DWORD c;
    unsigned char b[4];
    if (cp != CP_UTF8 || !no_utf8()) {
        if (!real) real = (WC)w9xu_real("kernel32.dll", "WideCharToMultiByte");
        return real(cp, flags, s, n, dst, size, def, used);
    }
    if (!s || !n || size < 0 || (size && !dst) || def || used) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (n < 0) { for (n = 0; s[n]; n++) ; n++; }
    for (i = 0; i < n; i++) {
        c = s[i];
        if (c >= 0xD800 && c <= 0xDFFF) {
            if (c < 0xDC00 && i + 1 < n && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
                c = 0x10000 + ((c - 0xD800) << 10) + (s[++i] - 0xDC00);
            } else {
                if (flags & WC_ERR_INVALID_CHARS) {
                    SetLastError(ERROR_NO_UNICODE_TRANSLATION);
                    return 0;
                }
                c = 0xFFFD;
            }
        }
        if (c < 0x80) { b[0] = (unsigned char)c; len = 1; }
        else if (c < 0x800) { b[0] = (unsigned char)(0xC0 | c >> 6); len = 2; }
        else if (c < 0x10000) { b[0] = (unsigned char)(0xE0 | c >> 12); len = 3; }
        else { b[0] = (unsigned char)(0xF0 | c >> 18); len = 4; }
        if (len > 1) b[len - 1] = (unsigned char)(0x80 | (c & 0x3F));
        if (len > 2) b[len - 2] = (unsigned char)(0x80 | (c >> 6 & 0x3F));
        if (len > 3) b[1] = (unsigned char)(0x80 | (c >> 12 & 0x3F));
        if (size) {
            int j;
            if (k + len > size) {
                SetLastError(ERROR_INSUFFICIENT_BUFFER);
                return 0;
            }
            for (j = 0; j < len; j++) dst[k + j] = (char)b[j];
        }
        k += len;
    }
    return k;
}
