/* shlwapi path and registry helpers for systems without shlwapi.dll (a plain
   NT 4.0 or Windows 95). Nothing here may call another shlwapi function
   through the import library, and lstrcpyW and friends are stubs on 9x. */
#include "w9xutil.h"

static int wlen(LPCWSTR s) { int n = 0; while (s[n]) n++; return n; }
static int is_unc(LPCWSTR p) { return p[0] == '\\' && p[1] == '\\'; }
static int is_letter(WCHAR c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

LPWSTR WINAPI w9x_PathFindFileNameW(LPCWSTR path)
{
    LPCWSTR p, name = path;
    for (p = path; p && *p; p++)
        if ((*p == '\\' || *p == '/' || *p == ':') && p[1] && p[1] != '\\' && p[1] != '/')
            name = p + 1;
    return (LPWSTR)name;
}

void WINAPI w9x_PathStripPathW(LPWSTR path)
{
    LPWSTR name = w9x_PathFindFileNameW(path);
    if (path && name != path)
        while ((*path++ = *name++) != 0) ;
}

BOOL WINAPI w9x_PathIsRelativeW(LPCWSTR path)
{
    if (!path || !*path)
        return TRUE;
    return !(*path == '\\' || (is_letter(*path) && path[1] == ':'));
}

int WINAPI w9x_PathGetDriveNumberW(LPCWSTR path)
{
    if (path && path[0] == '\\' && path[1] == '\\' && path[2] == '?' && path[3] == '\\')
        path += 4;
    if (path && is_letter(*path) && path[1] == ':')
        return (*path | 32) - 'a';
    return -1;
}

/* Characters that ".." and PathRemoveFileSpec never remove. */
static int root_len(LPCWSTR p)
{
    int n;
    if (is_unc(p)) {            /* \\server\share */
        for (n = 2; p[n] && p[n] != '\\'; n++) ;
        if (p[n] == '\\' && p[n + 1])
            for (n++; p[n] && p[n] != '\\'; n++) ;
        return n;
    }
    if (is_letter(p[0]) && p[1] == ':')
        return p[2] == '\\' ? 3 : 2;
    return p[0] == '\\';
}

BOOL WINAPI w9x_PathRemoveFileSpecW(LPWSTR path)
{
    int root, n, i;
    if (!path)
        return FALSE;
    root = root_len(path);
    for (n = i = root; path[i]; i++)
        if (path[i] == '\\')
            n = i;
    if (!path[n])
        return FALSE;
    path[n] = 0;
    return TRUE;
}

BOOL WINAPI w9x_PathCanonicalizeW(LPWSTR out, LPCWSTR in)
{
    WCHAR b[MAX_PATH];
    int root, n, i;
    if (out) *out = 0;
    if (!out || !in) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    root = root_len(in);
    if (root >= MAX_PATH - 1)
        goto too_long;
    for (n = 0; n < root; n++) b[n] = in[n];
    i = n;
    while (in[i]) {
        int s = i, len;
        while (in[i] && in[i] != '\\') i++;
        len = i - s;
        if (len == 1 && in[s] == '.') {
            /* drop it with the separator that follows, or the one before */
            if (in[i]) i++;
            else if (n > root && b[n - 1] == '\\') n--;
            continue;
        }
        if (len == 2 && in[s] == '.' && in[s + 1] == '.') {
            if (n > root && b[n - 1] == '\\') n--;
            while (n > root && b[n - 1] != '\\') n--;
            if (in[i]) i++;
            else if (n > root && b[n - 1] == '\\') n--;
            continue;
        }
        if (in[i]) { i++; len++; }  /* with its separator */
        if (n + len >= MAX_PATH)
            goto too_long;
        while (s < i) b[n++] = in[s++];
    }
    if (n == 0 || (n == 2 && b[1] == ':' && is_letter(b[0])))
        b[n++] = '\\';
    b[n] = 0;
    for (i = 0; i <= n; i++) out[i] = b[i];
    return TRUE;
too_long:
    SetLastError(ERROR_FILENAME_EXCED_RANGE);
    return FALSE;
}

BOOL WINAPI w9x_PathAppendW(LPWSTR path, LPCWSTR more)
{
    WCHAR b[2 * MAX_PATH];
    int n = 0, m;
    if (!path || !more)
        return FALSE;
    if (!is_unc(more))
        while (*more == '\\') more++;
    if (w9x_PathIsRelativeW(more)) {
        n = wlen(path);
        if (n >= MAX_PATH) { *path = 0; return FALSE; }
        for (m = 0; m < n; m++) b[m] = path[m];
        if (n && b[n - 1] != '\\' && *more) b[n++] = '\\';
    }
    m = wlen(more);
    if (m >= MAX_PATH) { *path = 0; return FALSE; }
    do b[n++] = *more; while (*more++);
    return w9x_PathCanonicalizeW(path, b);
}

BOOL WINAPI w9x_PathSearchAndQualifyW(LPCWSTR path, LPWSTR out, UINT cch)
{
    LPWSTR name;
    DWORD n;
    if (!path || !out || !cch)
        return FALSE;
    n = SearchPathW(0, path, 0, cch, out, &name);
    if (!n)
        n = GetFullPathNameW(path, cch, out, &name);
    if (n && n < cch)
        return TRUE;
    *out = 0;
    return FALSE;
}

HRESULT WINAPI w9x_SHStrDupW(LPCWSTR s, LPWSTR *out)
{
    typedef LPVOID (WINAPI *CTA)(SIZE_T);
    CTA cta = (CTA)w9xu_real("ole32.dll", "CoTaskMemAlloc");
    LPWSTR p;
    int i, n;
    if (!out)
        return E_INVALIDARG;
    *out = 0;
    if (!s)
        return E_INVALIDARG;
    n = wlen(s);
    if (!cta || !(p = cta((n + 1) * sizeof(WCHAR))))
        return E_OUTOFMEMORY;
    for (i = 0; i <= n; i++) p[i] = s[i];
    *out = p;
    return S_OK;
}

/* advapi32 through GetProcAddress (link order), with the A functions on 9x.
   On NT, RegDeleteKey fails for a key that has subkeys. */
typedef LONG (WINAPI *ROK)(HKEY, const void *, DWORD, REGSAM, HKEY *);
typedef LONG (WINAPI *REK)(HKEY, DWORD, void *, DWORD);
typedef LONG (WINAPI *RDK)(HKEY, const void *);
typedef LONG (WINAPI *RCK)(HKEY);
struct reg { ROK open; REK enumk; RDK del; RCK close; };

static LONG delete_tree(const struct reg *r, HKEY root, const void *sub)
{
    WCHAR name[MAX_PATH];       /* key names have at most 255 characters */
    HKEY k;
    LONG e = r->open(root, sub, 0, KEY_READ | KEY_WRITE, &k);
    if (e)
        return e;
    while (!(e = r->enumk(k, 0, name, MAX_PATH)))
        if ((e = delete_tree(r, k, name)) != 0)
            break;
    r->close(k);
    if (e != ERROR_NO_MORE_ITEMS)
        return e;
    return r->del(root, sub);
}

LSTATUS WINAPI w9x_SHDeleteKeyW(HKEY root, LPCWSTR sub)
{
    struct reg r;
    char a[MAX_PATH];
    int nine = w9xu_is9x();
    r.open = (ROK)w9xu_real("advapi32.dll", nine ? "RegOpenKeyExA" : "RegOpenKeyExW");
    r.enumk = (REK)w9xu_real("advapi32.dll", nine ? "RegEnumKeyA" : "RegEnumKeyW");
    r.del = (RDK)w9xu_real("advapi32.dll", nine ? "RegDeleteKeyA" : "RegDeleteKeyW");
    r.close = (RCK)w9xu_real("advapi32.dll", "RegCloseKey");
    /* never the whole root: an empty name would delete everything below it */
    if (!sub || !*sub)
        return ERROR_INVALID_PARAMETER;
    if (!r.open || !r.enumk || !r.del || !r.close)
        return ERROR_CALL_NOT_IMPLEMENTED;
    if (!nine)
        return delete_tree(&r, root, sub);
    if (!WideCharToMultiByte(CP_ACP, 0, sub, -1, a, MAX_PATH, 0, 0))
        return ERROR_INVALID_PARAMETER;
    return delete_tree(&r, root, a);
}
