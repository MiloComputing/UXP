/* GetLongPathName for NT 4.0 and older and Windows 95: look up each path
   component with FindFirstFile. */
#include "w9xutil.h"

static int wlen(LPCWSTR s) { int n = 0; while (s[n]) n++; return n; }
static int sep(WCHAR c) { return c == '\\' || c == '/'; }

/* Length of the part that has no directory entries: "C:\", "\\srv\share\",
   with an optional "\\?\" in front. */
static int root_len(LPCWSTR p)
{
    int n = 0, unc = 0, parts;
    if (p[0] == '\\' && p[1] == '\\' && p[2] == '?' && p[3] == '\\') {
        n = 4;
        if ((p[4] | 32) == 'u' && (p[5] | 32) == 'n' && (p[6] | 32) == 'c' && p[7] == '\\') {
            n = 8;
            unc = 1;
        }
    } else if (sep(p[0]) && sep(p[1])) {
        n = 2;
        unc = 1;
    }
    if (unc) {
        for (parts = 0; parts < 2 && p[n]; parts++) {
            while (p[n] && !sep(p[n])) n++;
            if (p[n]) n++;
        }
        return n;
    }
    if (p[n] && p[n + 1] == ':') n += 2;
    while (sep(p[n])) n++;
    return n;
}

DWORD WINAPI w9x_GetLongPathNameW(LPCWSTR in, LPWSTR out, DWORD cch)
{
    WCHAR *src, *dst;
    int len, i, n, comps = 1;
    if (!in) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!*in) {
        SetLastError(ERROR_PATH_NOT_FOUND);
        return 0;
    }
    if (GetFileAttributesW(in) == INVALID_FILE_ATTRIBUTES)
        return 0;
    len = wlen(in);
    for (i = 0; i < len; i++) if (sep(in[i])) comps++;
    /* worst case: every component grows to the longest name (in == out is allowed) */
    src = HeapAlloc(GetProcessHeap(), 0, (2 * len + 2 + comps * MAX_PATH) * sizeof(WCHAR));
    if (!src) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    for (i = 0; i <= len; i++) src[i] = in[i];
    dst = src + len + 1;
    n = root_len(src);
    for (i = 0; i < n; i++) dst[i] = src[i];
    while (src[i]) {
        int s = i, dots;
        WCHAR end;
        while (src[i] && !sep(src[i])) i++;
        end = src[i];
        dots = (i - s == 1 && src[s] == '.') || (i - s == 2 && src[s] == '.' && src[s + 1] == '.');
        if (i > s) {
            WIN32_FIND_DATAW fd;
            HANDLE h = INVALID_HANDLE_VALUE;
            LPCWSTR name = 0;
            src[i] = 0;
            if (!dots)
                h = FindFirstFileW(src, &fd);
            if (h && h != INVALID_HANDLE_VALUE) {   /* our failing stub returns 0 */
                FindClose(h);
                name = fd.cFileName;
                while (*name) dst[n++] = *name++;
            } else {            /* "." and "..", or a parent we may not list */
                while (s < i) dst[n++] = src[s++];
            }
            src[i] = end;
        }
        if (end) dst[n++] = src[i++];
    }
    dst[n] = 0;
    if (out && (DWORD)n < cch) {
        for (i = 0; i <= n; i++) out[i] = dst[i];
    } else {
        n++;                    /* size needed, with the terminator */
    }
    HeapFree(GetProcessHeap(), 0, src);
    return n;
}

DWORD WINAPI w9x_GetLongPathNameA(LPCSTR in, LPSTR out, DWORD cch)
{
    WCHAR w[MAX_PATH], l[MAX_PATH];
    DWORD n;
    if (!in || !MultiByteToWideChar(CP_ACP, 0, in, -1, w, MAX_PATH)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    n = w9x_GetLongPathNameW(w, l, MAX_PATH);
    if (!n)
        return 0;
    if (n >= MAX_PATH) {
        SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return 0;
    }
    n = WideCharToMultiByte(CP_ACP, 0, l, -1, 0, 0, 0, 0);
    if (!out || n > cch)
        return n;
    WideCharToMultiByte(CP_ACP, 0, l, -1, out, cch, 0, 0);
    return n - 1;
}
