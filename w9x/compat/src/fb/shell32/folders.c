/* shell32 Unicode functions missing from both 9x and unicows.dll, and from
   NT 4.0 without IE 4. */
#include "w9xutil.h"
#include <shlobj.h>

int WINAPI w9x_SHCreateDirectoryExW(HWND, LPCWSTR, const SECURITY_ATTRIBUTES *);
BOOL WINAPI w9x_SHGetSpecialFolderPathW(HWND, LPWSTR, int, BOOL);

static int append(LPWSTR path, int n, LPCWSTR s)
{
    if (n && path[n - 1] == '\\') n--;
    path[n++] = '\\';
    while (*s && n < MAX_PATH - 1) path[n++] = *s++;
    path[n] = 0;
    return n;
}

/* Folders the shell doesn't know: "Application Data" came with IE 4 and NT 4.0,
   and the shell of NT 3.51 has no special folders at all.
   Windows 95: beside the Start Menu, where IE 4 puts it (that is below
   Windows, or in the user's profile if there are several users). Its shell
   doesn't know "My Documents" either, until Office or IE 4 adds it; use the
   directory they do.
   NT 3.51: in the home directory that User Manager has set for the user.
   Without one, all users share C:\USERS\DEFAULT, so use a directory of the
   user's own below Windows. */
static BOOL folder_of_our_own(LPWSTR path, int csidl, BOOL create)
{
    typedef BOOL (WINAPI *GUN)(LPWSTR, LPDWORD);
    static const WCHAR ad[] = L"Application Data", def[] = L"\\users\\default";
    WCHAR home[MAX_PATH], user[260];
    GUN gun;
    DWORD len = 260;
    int n, k;
    if (csidl != CSIDL_APPDATA && csidl != CSIDL_PERSONAL && (w9xu_is9x() ||
        (csidl != CSIDL_PROFILE && csidl != CSIDL_DESKTOPDIRECTORY &&
         csidl != CSIDL_DESKTOP)))
        return FALSE;
    if (w9xu_is9x() && csidl == CSIDL_PERSONAL) {
        char win[MAX_PATH];
        if (!GetWindowsDirectoryA(win, MAX_PATH) || win[1] != ':')
            return FALSE;
        path[0] = (WCHAR)win[0];
        path[1] = ':';
        append(path, 2, L"My Documents");
    } else if (w9xu_is9x()) {
        if (!w9x_SHGetSpecialFolderPathW(0, path, CSIDL_STARTMENU, FALSE))
            return FALSE;
        for (n = 0; path[n]; n++) ;
        while (n > 3 && path[n - 1] != '\\') n--;
        if (n <= 3)
            return FALSE;
        append(path, n, ad);
    } else {
        n = (int)GetEnvironmentVariableW(L"HOMEDRIVE", path, 100);
        k = (int)GetEnvironmentVariableW(L"HOMEPATH", home, 140);
        if (n > 0 && n < 100 && k > 1 && k < 140 && lstrcmpiW(home, def)) {
            n = append(path, n, home[0] == '\\' ? home + 1 : home);
            if (csidl == CSIDL_APPDATA)
                append(path, n, ad);
        } else {
            gun = (GUN)w9xu_real("advapi32.dll", "GetUserNameW");
            n = (int)GetWindowsDirectoryW(path, 100);
            if (!gun || !gun(user, &len) || !n || n >= 100)
                return FALSE;
            if (csidl == CSIDL_APPDATA)
                append(path, append(path, n, ad), user);
            else if (GetEnvironmentVariableW(L"HOMEDRIVE", path, 100) == 2)
                append(path, 2, L"");
            else
                path[3] = 0;
        }
    }
    if (create)
        w9x_SHCreateDirectoryExW(0, path, 0);
    return TRUE;
}

/* Without either SHGetSpecialFolderPath (NT 4.0 and Windows 95 before IE 4). */
static BOOL folder_without_api(HWND hwnd, LPWSTR path, int csidl, BOOL create)
{
    typedef HRESULT (WINAPI *GFP)(HWND, int, HANDLE, DWORD, LPWSTR);
    typedef HRESULT (WINAPI *GFL)(HWND, int, LPITEMIDLIST *);
    typedef BOOL (WINAPI *PFI)(LPCITEMIDLIST, void *);
    typedef void (WINAPI *CTF)(LPVOID);
    GFP gfp;
    GFL gfl = (GFL)w9xu_real("shell32.dll", "SHGetSpecialFolderLocation");
    int nine = w9xu_is9x();
    PFI pfi = (PFI)w9xu_real("shell32.dll", nine ? "SHGetPathFromIDListA" : "SHGetPathFromIDListW");
    CTF ctf = (CTF)w9xu_real("ole32.dll", "CoTaskMemFree");
    LPITEMIDLIST id = 0;
    WCHAR w[MAX_PATH];
    char *a = (char *)w;
    BOOL ok = FALSE;
    int i;
    /* shfolder.dll (in NT 4.0 SP6a) knows folders that this shell doesn't,
       such as CSIDL_LOCAL_APPDATA */
    gfp = (GFP)w9xu_real("shfolder.dll", "SHGetFolderPathW");
    if (gfp && gfp(hwnd, csidl | (create ? CSIDL_FLAG_CREATE : 0), 0, 0, w) == S_OK) {
        for (i = 0; (path[i] = w[i]) != 0; i++) ;
        return TRUE;
    }
    if (!gfl || !pfi || FAILED(gfl(hwnd, csidl, &id)) || !id)
        return folder_of_our_own(path, csidl, create);
    if (pfi(id, w)) {
        ok = TRUE;
        if (nine)
            ok = MultiByteToWideChar(CP_ACP, 0, a, -1, path, MAX_PATH) > 0;
        else
            for (i = 0; (path[i] = w[i]) != 0; i++) ;
        if (ok && create)
            w9x_SHCreateDirectoryExW(0, path, 0);
    }
    if (ctf) ctf(id);
    return ok;
}

BOOL WINAPI w9x_SHGetSpecialFolderPathW(HWND hwnd, LPWSTR path, int csidl, BOOL create)
{
    typedef BOOL (WINAPI *P)(HWND, LPSTR, int, BOOL);
    P p = (P)w9xu_real("shell32.dll", "SHGetSpecialFolderPathA");
    char a[MAX_PATH];
    if (!path)
        return FALSE;
    if (!p)
        return folder_without_api(hwnd, path, csidl, create);
    if (!p(hwnd, a, csidl, create))
        return FALSE;
    return MultiByteToWideChar(CP_ACP, 0, a, -1, path, MAX_PATH) > 0;
}

/* SHCreateDirectoryExW on NT, where paths must stay Unicode. */
static int create_dirs_w(LPCWSTR path, const SECURITY_ATTRIBUTES *sa)
{
    WCHAR b[MAX_PATH];
    int n, i = 0, k;
    DWORD attr;
    for (n = 0; path[n]; n++) {
        if (n >= MAX_PATH - 1)
            return ERROR_FILENAME_EXCED_RANGE;
        b[n] = path[n];
    }
    while (n > 1 && (b[n - 1] == '\\' || b[n - 1] == '/') && b[n - 2] != ':') n--;
    b[n] = 0;
    attr = GetFileAttributesW(b);
    if (attr != INVALID_FILE_ATTRIBUTES)
        return (attr & FILE_ATTRIBUTE_DIRECTORY) ? ERROR_ALREADY_EXISTS : ERROR_FILE_EXISTS;
    if (b[0] && b[1] == ':') i = 3;
    else if (b[0] == '\\' && b[1] == '\\')      /* \\server\share\ */
        for (i = 2, k = 0; i < n && k < 2; i++) if (b[i] == '\\') k++;
    for (; i < n; i++) {
        WCHAR c = b[i];
        if (c != '\\' && c != '/') continue;
        b[i] = 0;
        if (b[0] && GetFileAttributesW(b) == INVALID_FILE_ATTRIBUTES &&
            !CreateDirectoryW(b, (LPSECURITY_ATTRIBUTES)sa) && GetLastError() != ERROR_ALREADY_EXISTS)
            return (int)GetLastError();
        b[i] = c;
    }
    return CreateDirectoryW(b, (LPSECURITY_ATTRIBUTES)sa) ? ERROR_SUCCESS : (int)GetLastError();
}

/* Create a directory and any missing parents. Returns a Win32 error code. */
int WINAPI w9x_SHCreateDirectoryExW(HWND hwnd, LPCWSTR path, const SECURITY_ATTRIBUTES *sa)
{
    char a[MAX_PATH];
    char *p;
    DWORD attr;
    (void)hwnd;
    if (!path)
        return ERROR_BAD_PATHNAME;
    if (!w9xu_is9x())
        return create_dirs_w(path, sa);
    if (!WideCharToMultiByte(CP_ACP, 0, path, -1, a, MAX_PATH, 0, 0))
        return ERROR_BAD_PATHNAME;
    attr = GetFileAttributesA(a);
    if (attr != INVALID_FILE_ATTRIBUTES)
        return (attr & FILE_ATTRIBUTE_DIRECTORY) ? ERROR_ALREADY_EXISTS : ERROR_FILE_EXISTS;
    /* walk the path, creating each component; skip "X:\" and "\\server\share\" */
    p = a;
    if (p[0] && p[1] == ':') p += 2;
    else if (p[0] == '\\' && p[1] == '\\') {
        int n = 0;
        p += 2;
        while (*p && n < 2) { if (*p == '\\') n++; p++; }
    }
    for (; *p; p++) {
        if ((*p == '\\' || *p == '/') && p > a && p[-1] != ':') {
            char c = *p;
            *p = 0;
            if (GetFileAttributesA(a) == INVALID_FILE_ATTRIBUTES && !CreateDirectoryA(a, (LPSECURITY_ATTRIBUTES)sa)) {
                *p = c;
                return (int)GetLastError();
            }
            *p = c;
        }
    }
    if (!CreateDirectoryA(a, (LPSECURITY_ATTRIBUTES)sa))
        return (int)GetLastError();
    return ERROR_SUCCESS;
}
