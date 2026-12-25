/* Tests the fallbacks that Windows NT 4.0 needs. They are called directly,
   whatever this system has, and compared with fixed answers and with the
   system's own functions where those exist. Link with -Lout/lib and
   -lshlwapi -lmsimg32 -limm32 -lusp10 -lwininet -lgdi32 -lole32.
     nt4fb       everything that leaves the system alone
     nt4fb vm    also creates and deletes registry keys, files and folders:
                 only in a virtual machine
   On 9x, run it from a folder with unicows.dll. */
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <imm.h>
#include <usp10.h>
#include <wininet.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

LPWSTR WINAPI w9x_PathFindFileNameW(LPCWSTR);
void WINAPI w9x_PathStripPathW(LPWSTR);
BOOL WINAPI w9x_PathIsRelativeW(LPCWSTR);
int WINAPI w9x_PathGetDriveNumberW(LPCWSTR);
BOOL WINAPI w9x_PathRemoveFileSpecW(LPWSTR);
BOOL WINAPI w9x_PathCanonicalizeW(LPWSTR, LPCWSTR);
BOOL WINAPI w9x_PathAppendW(LPWSTR, LPCWSTR);
BOOL WINAPI w9x_PathSearchAndQualifyW(LPCWSTR, LPWSTR, UINT);
HRESULT WINAPI w9x_SHStrDupW(LPCWSTR, LPWSTR *);
LSTATUS WINAPI w9x_SHDeleteKeyW(HKEY, LPCWSTR);
DWORD WINAPI w9x_GetLongPathNameW(LPCWSTR, LPWSTR, DWORD);
DWORD WINAPI w9x_GetLongPathNameA(LPCSTR, LPSTR, DWORD);
HMONITOR WINAPI w9x_MonitorFromRect(LPCRECT, DWORD);
HMONITOR WINAPI w9x_MonitorFromPoint(POINT, DWORD);
HMONITOR WINAPI w9x_MonitorFromWindow(HWND, DWORD);
BOOL WINAPI w9x_GetMonitorInfoW(HMONITOR, LPMONITORINFO);
BOOL WINAPI w9x_EnumDisplayMonitors(HDC, LPCRECT, MONITORENUMPROC, LPARAM);
BOOL WINAPI w9x_AnimateWindow(HWND, DWORD, DWORD);
BOOL WINAPI w9x_FlashWindowEx(PFLASHWINFO);
DWORD WINAPI w9x_InSendMessageEx(LPVOID);
BOOL WINAPI w9x_GradientFill(HDC, PTRIVERTEX, ULONG, PVOID, ULONG, ULONG);
BOOL WINAPI w9x_ImmAssociateContextEx(HWND, HIMC, DWORD);

static int bad, diffs, checks, nine;

static void check(const char *what, int ok)
{
    checks++;
    if (!ok) { bad++; printf("BAD  %s\n", what); }
}

static FARPROC sys(const char *dll, const char *name)
{
    HMODULE m = LoadLibraryA(dll);
    return m ? GetProcAddress(m, name) : 0;
}

/* got against the fixed answer (if any) and the system's (if any) */
static void cmp(const char *fn, const WCHAR *in, int r, const WCHAR *got,
                int wantr, const WCHAR *want, int have, int sr, const WCHAR *sgot)
{
    checks++;
    if (want && (r != wantr || wcscmp(got, want))) {
        bad++;
        printf("BAD  %s(%ls) = %d \"%ls\", want %d \"%ls\"\n", fn, in, r, got, wantr, want);
    }
    if (have && (r != sr || (r && wcscmp(got, sgot)))) {
        diffs++;
        printf("DIFF %s(%ls) = %d \"%ls\", system %d \"%ls\"\n", fn, in, r, got, sr, sgot);
    }
}

static void paths(void)
{
    static const struct { const WCHAR *in, *canon, *dir, *name; int dirok; } t[] = {
        { L"C:\\a\\b.txt",       L"C:\\a\\b.txt",     L"C:\\a",           L"b.txt", 1 },
        { L"C:\\a",              L"C:\\a",            L"C:\\",            L"a", 1 },
        { L"C:\\",               L"C:\\",             L"C:\\",            L"C:\\", 0 },
        { L"C:\\a\\b\\..\\c",    L"C:\\a\\c",         L"C:\\a\\b\\..",    L"c", 1 },
        { L"C:\\a\\.\\c",        L"C:\\a\\c",         L"C:\\a\\.",        L"c", 1 },
        { L"C:\\..\\..\\a",      L"C:\\a",            L"C:\\..\\..",      L"a", 1 },
        { L"C:\\a\\..",          L"C:\\",             L"C:\\a",           L"..", 1 },
        { L"C:\\a\\b\\..",       L"C:\\a",            L"C:\\a\\b",        L"..", 1 },
        { L"C:\\a\\",            L"C:\\a\\",          L"C:\\a",           L"a\\", 1 },
        { L"C:\\a\\.",           L"C:\\a",            L"C:\\a",           L".", 1 },
        { L"\\\\srv\\share\\d\\f", L"\\\\srv\\share\\d\\f", L"\\\\srv\\share\\d", L"f", 1 },
        { L"\\\\srv\\share\\d\\..\\e", L"\\\\srv\\share\\e", 0,           L"e", 1 },
        { L"\\a\\b",             L"\\a\\b",           L"\\a",             L"b", 1 },
        { L"a\\b",               L"a\\b",             L"a",               L"b", 1 },
        { L"name",               L"name",             L"",                L"name", 1 },
        { L"C:\\Program Files\\Dark side\\x.exe", L"C:\\Program Files\\Dark side\\x.exe",
          L"C:\\Program Files\\Dark side", L"x.exe", 1 },
        { L"C:\\a..b\\.c\\d",    L"C:\\a..b\\.c\\d",  L"C:\\a..b\\.c",    L"d", 1 },
        { L"",                   L"\\",               L"",                L"", 0 },
    };
    static const struct { const WCHAR *a, *b, *want; } ap[] = {
        { L"C:\\a", L"b", L"C:\\a\\b" },          { L"C:\\a\\", L"b", L"C:\\a\\b" },
        { L"C:\\a", L"\\b", L"C:\\a\\b" },        { L"C:\\a", L"..\\b", L"C:\\b" },
        { L"C:\\", L"b.exe", L"C:\\b.exe" },
        { L"C:\\WINNT\\system32", L"control.exe", L"C:\\WINNT\\system32\\control.exe" },
        { L"\\\\srv\\share", L"b", L"\\\\srv\\share\\b" }, { L"a", L"b", L"a\\b" },
    };
    static const struct { const WCHAR *p; int rel, drive; } rel[] = {
        { L"C:\\a", 0, 2 }, { L"z:a", 0, 25 }, { L"a\\b", 1, -1 }, { L"\\a", 0, -1 },
        { L"\\\\s\\h", 0, -1 }, { L"", 1, -1 }, { L"..\\a", 1, -1 }, { L"D:", 0, 3 },
    };
    typedef BOOL (WINAPI *P1)(LPWSTR);
    typedef BOOL (WINAPI *P2)(LPWSTR, LPCWSTR);
    typedef LPWSTR (WINAPI *PF)(LPCWSTR);
    typedef void (WINAPI *PS)(LPWSTR);
    typedef int (WINAPI *PG)(LPCWSTR);
    P2 can = (P2)sys("shlwapi.dll", "PathCanonicalizeW"), app = (P2)sys("shlwapi.dll", "PathAppendW");
    P1 rfs = (P1)sys("shlwapi.dll", "PathRemoveFileSpecW"), isr = (P1)sys("shlwapi.dll", "PathIsRelativeW");
    PG gdn = (PG)sys("shlwapi.dll", "PathGetDriveNumberW");
    PF ffn = (PF)sys("shlwapi.dll", "PathFindFileNameW");
    PS psp = (PS)sys("shlwapi.dll", "PathStripPathW");
    WCHAR a[MAX_PATH + 8], b[MAX_PATH + 8], big[600];
    int i, r, s;
    printf("shlwapi here: %s\n", can ? "yes" : "no");
    for (i = 0; i < (int)(sizeof t / sizeof *t); i++) {
        r = w9x_PathCanonicalizeW(a, t[i].in); b[0] = 0;
        s = can ? can(b, t[i].in) : 0;
        cmp("PathCanonicalize", t[i].in, r != 0, a, 1, t[i].canon, can != 0, s != 0, b);
        wcscpy(a, t[i].in); wcscpy(b, a);
        r = w9x_PathRemoveFileSpecW(a) != 0; s = rfs ? rfs(b) != 0 : 0;
        cmp("PathRemoveFileSpec", t[i].in, r, a, t[i].dirok, t[i].dir, rfs != 0, s, b);
        cmp("PathFindFileName", t[i].in, 1, w9x_PathFindFileNameW(t[i].in), 1, t[i].name,
            ffn != 0, 1, ffn ? ffn(t[i].in) : 0);
        wcscpy(a, t[i].in); wcscpy(b, a);
        w9x_PathStripPathW(a); if (psp) psp(b);
        cmp("PathStripPath", t[i].in, 1, a, 1, t[i].name, psp != 0, 1, b);
    }
    for (i = 0; i < (int)(sizeof ap / sizeof *ap); i++) {
        wcscpy(a, ap[i].a); wcscpy(b, a);
        r = w9x_PathAppendW(a, ap[i].b) != 0; s = app ? app(b, ap[i].b) != 0 : 0;
        cmp("PathAppend", ap[i].b, r, a, 1, ap[i].want, app != 0, s, b);
    }
    for (i = 0; i < (int)(sizeof rel / sizeof *rel); i++) {
        cmp("PathIsRelative", rel[i].p, w9x_PathIsRelativeW(rel[i].p) != 0, L"", rel[i].rel, L"",
            isr != 0, isr ? isr((LPWSTR)rel[i].p) != 0 : 0, L"");
        cmp("PathGetDriveNumber", rel[i].p, w9x_PathGetDriveNumberW(rel[i].p), L"", rel[i].drive, L"",
            gdn != 0, gdn ? gdn(rel[i].p) : 0, L"");
    }
    /* too long: must fail, and must not write past MAX_PATH */
    for (i = 0; i < 599; i++) big[i] = i % 50 == 3 ? '\\' : 'x';
    big[0] = 'C'; big[1] = ':'; big[2] = '\\'; big[3] = 'y'; big[599] = 0;
    check("PathCanonicalize too long fails", !w9x_PathCanonicalizeW(a, big));
    wcscpy(a, L"C:\\a"); a[MAX_PATH] = 0x5a5a;
    check("PathAppend too long fails", !w9x_PathAppendW(a, big));
    check("no overrun", a[MAX_PATH] == 0x5a5a);
    big[MAX_PATH - 1] = 0;
    check("PathCanonicalize 259 characters", w9x_PathCanonicalizeW(a, big) && !wcscmp(a, big));
    big[MAX_PATH - 1] = 'x'; big[MAX_PATH] = 0;
    check("PathCanonicalize 260 characters fails", !w9x_PathCanonicalizeW(a, big));
    check("PathSearchAndQualify absolute",
          w9x_PathSearchAndQualifyW(L"C:\\nothere\\..\\f.txt", a, MAX_PATH) && !_wcsicmp(a, L"C:\\f.txt"));
    check("PathSearchAndQualify on PATH",
          w9x_PathSearchAndQualifyW(L"kernel32.dll", a, MAX_PATH) && a[1] == ':' && wcslen(a) > 14);
    check("PathSearchAndQualify small buffer", !w9x_PathSearchAndQualifyW(L"C:\\abcdef", a, 4));
}

/* Creates and deletes a folder and a file under the temporary folder. */
static void longpath(void)
{
    typedef DWORD (WINAPI *GL)(LPCWSTR, LPWSTR, DWORD);
    GL real = (GL)sys("kernel32.dll", "GetLongPathNameW");
    char tmp[MAX_PATH], dirA[MAX_PATH], fA[MAX_PATH], sA[MAX_PATH], lA[MAX_PATH];
    WCHAR s[MAX_PATH], l[MAX_PATH], want[MAX_PATH], sl[MAX_PATH];
    DWORD n;
    HANDLE h;
    GetTempPathA(sizeof tmp, tmp);
    sprintf(dirA, "%sLong Directory Name", tmp);
    sprintf(fA, "%s\\A Long File Name.text", dirA);
    CreateDirectoryA(dirA, 0);
    h = CreateFileA(fA, GENERIC_WRITE, 0, 0, CREATE_NEW, 0, 0);
    check("create test file", h != INVALID_HANDLE_VALUE);
    if (h == INVALID_HANDLE_VALUE)
        return;
    CloseHandle(h);
    GetShortPathNameA(fA, sA, sizeof sA);
    printf("short: %s\n", sA);
    n = w9x_GetLongPathNameA(sA, lA, sizeof lA);
    printf("long:  %s\n", lA);
    check("GetLongPathNameA ends in the long names",
          n == strlen(lA) && strstr(lA, "\\Long Directory Name\\A Long File Name.text"));
    MultiByteToWideChar(CP_ACP, 0, sA, -1, s, MAX_PATH);
    MultiByteToWideChar(CP_ACP, 0, lA, -1, want, MAX_PATH);
    n = w9x_GetLongPathNameW(s, l, MAX_PATH);
    check("GetLongPathNameW", n == wcslen(want) && !wcscmp(l, want));
    if (real && !nine)
        check("same as the system's", real(s, sl, MAX_PATH) == n && !wcscmp(l, sl));
    check("size needed", w9x_GetLongPathNameW(s, l, 5) == n + 1 && w9x_GetLongPathNameW(s, 0, 0) == n + 1);
    check("exact fit", w9x_GetLongPathNameW(s, l, n + 1) == n && w9x_GetLongPathNameW(s, l, n) == n + 1);
    check("in place", w9x_GetLongPathNameW(s, s, MAX_PATH) == n && !wcscmp(s, want));
    check("root", w9x_GetLongPathNameW(L"C:\\", l, MAX_PATH) == 3 && !wcscmp(l, L"C:\\"));
    SetLastError(0);
    check("missing file fails", !w9x_GetLongPathNameW(L"C:\\no\\such\\file", l, MAX_PATH) && GetLastError());
    check("empty fails", !w9x_GetLongPathNameW(L"", l, MAX_PATH));
    DeleteFileA(fA);
    RemoveDirectoryA(dirA);
}

static BOOL CALLBACK mon(HMONITOR m, HDC dc, LPRECT r, LPARAM lp)
{
    (void)dc;
    ((LONG *)lp)[0]++;
    ((LONG *)lp)[1] = r->right - r->left;
    ((LONG *)lp)[2] = m != 0;
    return TRUE;
}

static void gradient(ULONG mode)
{
    BITMAPINFO bi;
    BYTE *bits;
    HDC dc = CreateCompatibleDC(0);
    HBITMAP bm;
    TRIVERTEX v[2] = { { 10, 10, 0xff00, 0, 0, 0 }, { 110, 110, 0, 0, 0xff00, 0 } };
    GRADIENT_RECT g = { 0, 1 };
    COLORREF a, m, z;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = bi.bmiHeader.biHeight = 120;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 24;
    bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&bits, 0, 0);
    SelectObject(dc, bm);
    check("GradientFill", w9x_GradientFill(dc, v, 2, &g, 1, mode));
    a = GetPixel(dc, 10, 10);
    m = mode == GRADIENT_FILL_RECT_V ? GetPixel(dc, 20, 60) : GetPixel(dc, 60, 20);
    z = GetPixel(dc, 109, 109);
    check("gradient start", GetRValue(a) == 255 && GetBValue(a) == 0);
    check("gradient middle", abs(GetRValue(m) - 127) < 4 && abs(GetBValue(m) - 127) < 4);
    check("gradient end", GetRValue(z) < 5 && GetBValue(z) > 250);
    check("gradient stays inside", GetPixel(dc, 9, 50) == 0 && GetPixel(dc, 110, 50) == 0 &&
          GetPixel(dc, 50, 110) == 0);
    check("triangles are refused", !w9x_GradientFill(dc, v, 2, &g, 1, GRADIENT_FILL_TRIANGLE));
    DeleteDC(dc);
    DeleteObject(bm);
}

static void windows_(void)
{
    MONITORINFOEXW mi;
    POINT in = { 10, 10 }, out = { -5000, 10 };
    RECT far_ = { -500, 0, -400, 50 }, wa;
    LONG c[3] = { 0, 0, 0 };
    HMONITOR p = w9x_MonitorFromPoint(in, MONITOR_DEFAULTTONULL);
    HWND w;
    HIMC a, b, d;
    FLASHWINFO fi = { sizeof fi, 0, FLASHW_ALL, 1, 0 };
    check("MonitorFromPoint inside", p != 0);
    check("MonitorFromPoint outside", !w9x_MonitorFromPoint(out, MONITOR_DEFAULTTONULL));
    check("MonitorFromPoint nearest", w9x_MonitorFromPoint(out, MONITOR_DEFAULTTONEAREST) == p);
    check("MonitorFromRect outside", !w9x_MonitorFromRect(&far_, MONITOR_DEFAULTTONULL));
    check("MonitorFromRect primary", w9x_MonitorFromRect(&far_, MONITOR_DEFAULTTOPRIMARY) == p);
    mi.cbSize = sizeof mi;
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0);
    check("GetMonitorInfo", w9x_GetMonitorInfoW(p, (LPMONITORINFO)&mi) &&
          mi.rcMonitor.right == GetSystemMetrics(SM_CXSCREEN) && EqualRect(&mi.rcWork, &wa) &&
          mi.dwFlags == MONITORINFOF_PRIMARY && !wcscmp(mi.szDevice, L"DISPLAY"));
    mi.cbSize = 7;
    check("GetMonitorInfo bad size", !w9x_GetMonitorInfoW(p, (LPMONITORINFO)&mi));
    mi.cbSize = sizeof mi;
    check("GetMonitorInfo bad handle", !w9x_GetMonitorInfoW(0, (LPMONITORINFO)&mi));
    check("EnumDisplayMonitors", w9x_EnumDisplayMonitors(0, 0, mon, (LPARAM)c) && c[0] == 1 &&
          c[1] == GetSystemMetrics(SM_CXSCREEN) && c[2]);
    c[0] = 0;
    check("EnumDisplayMonitors clipped away", w9x_EnumDisplayMonitors(0, &far_, mon, (LPARAM)c) && c[0] == 0);
    w = CreateWindowExA(0, "STATIC", "nt4fb", WS_OVERLAPPEDWINDOW, 50, 50, 200, 100, 0, 0, 0, 0);
    check("window", w != 0);
    check("AnimateWindow shows", w9x_AnimateWindow(w, 100, AW_BLEND) && IsWindowVisible(w));
    check("MonitorFromWindow", w9x_MonitorFromWindow(w, MONITOR_DEFAULTTONULL) == p);
    ShowWindow(w, SW_MINIMIZE);
    check("MonitorFromWindow minimized", w9x_MonitorFromWindow(w, MONITOR_DEFAULTTONULL) == p);
    ShowWindow(w, SW_RESTORE);
    fi.hwnd = w;
    w9x_FlashWindowEx(&fi);
    fi.dwFlags = FLASHW_STOP;
    w9x_FlashWindowEx(&fi);
    fi.cbSize = 3;
    check("FlashWindowEx bad size", !w9x_FlashWindowEx(&fi));
    check("InSendMessageEx", w9x_InSendMessageEx(0) == ISMEX_NOSEND);
    a = ImmGetContext(w);
    if (a) ImmReleaseContext(w, a);
    check("ImmAssociateContextEx none", w9x_ImmAssociateContextEx(w, 0, 0));
    b = ImmGetContext(w);
    if (b) ImmReleaseContext(w, b);
    check("ImmAssociateContextEx none twice", w9x_ImmAssociateContextEx(w, 0, 0));
    check("ImmAssociateContextEx default", w9x_ImmAssociateContextEx(w, 0, IACE_DEFAULT));
    d = ImmGetContext(w);
    if (d) ImmReleaseContext(w, d);
    printf("input context: %p, without %p, restored %p\n", (void *)a, (void *)b, (void *)d);
    check("input context removed and restored", !b && a == d);
    check("AnimateWindow hides", w9x_AnimateWindow(w, 100, AW_BLEND | AW_HIDE) && !IsWindowVisible(w));
    DestroyWindow(w);
    check("AnimateWindow bad window", !w9x_AnimateWindow(w, 1, AW_BLEND));
    gradient(GRADIENT_FILL_RECT_H);
    gradient(GRADIENT_FILL_RECT_V);
}

/* Creates and deletes its own key, HKCU\Software\w9xcompat-test. */
#define KEY "Software\\w9xcompat-test"
static void registry(void)
{
    static const char *const sub[] = { KEY "\\a\\b\\c", KEY "\\a\\d", KEY "\\e" };
    HKEY k;
    int i;
    for (i = 0; i < 3; i++)
        if (!RegCreateKeyA(HKEY_CURRENT_USER, sub[i], &k)) RegCloseKey(k);
    check("SHDeleteKey", w9x_SHDeleteKeyW(HKEY_CURRENT_USER, L"" KEY) == 0);
    check("key is gone", RegOpenKeyA(HKEY_CURRENT_USER, KEY, &k) != 0);
    check("missing key fails", w9x_SHDeleteKeyW(HKEY_CURRENT_USER, L"" KEY) == ERROR_FILE_NOT_FOUND);
    check("empty name is refused", w9x_SHDeleteKeyW(HKEY_CURRENT_USER, L"") == ERROR_INVALID_PARAMETER);
    check("Software survives", RegOpenKeyA(HKEY_CURRENT_USER, "Software", &k) == 0);
    RegCloseKey(k);
}

/* Through the shim, as Darkside calls them: real, fallback or stub.
   With create, missing shell folders are created. */
static void bound(BOOL create)
{
    static const struct { int id; const char *name; } f[] = {
        { CSIDL_APPDATA, "APPDATA" }, { CSIDL_LOCAL_APPDATA, "LOCAL_APPDATA" },
        { CSIDL_PERSONAL, "PERSONAL" }, { CSIDL_DESKTOPDIRECTORY, "DESKTOPDIRECTORY" },
        { CSIDL_FONTS, "FONTS" }, { CSIDL_PROGRAMS, "PROGRAMS" }, { CSIDL_FAVORITES, "FAVORITES" },
        { CSIDL_COMMON_APPDATA, "COMMON_APPDATA" }, { CSIDL_PROGRAM_FILES, "PROGRAM_FILES" },
    };
    MONITORINFO m = { sizeof m };
    WCHAR p[MAX_PATH], q[MAX_PATH] = L"";
    LPWSTR d = 0;
    HANDLE snap;
    HDC dc;
    DWORD fl = 0, sz = 0;
    int i, n = 0;
    SCRIPT_ITEM it[8];
    HRESULT hr;
    for (i = 0; i < (int)(sizeof f / sizeof *f); i++) {
        BOOL r = SHGetSpecialFolderPathW(0, p, f[i].id, create);
        char a[MAX_PATH] = "(none)";
        if (r) WideCharToMultiByte(CP_ACP, 0, p, -1, a, sizeof a, 0, 0);
        printf("folder %-16s %s\n", f[i].name, a);
        if (i == 0) {
            check("the APPDATA folder exists", r && GetFileAttributesA(a) != INVALID_FILE_ATTRIBUTES);
            if (r) wcscpy(q, p);
        }
    }
    if (create && !nine && q[0]) {
        n = wcslen(q);
        wcscat(q, L"\\w9xt \x0416\\one\\two\\");
        check("SHCreateDirectoryEx", SHCreateDirectoryExW(0, q, 0) == 0);
        check("directories are there", GetFileAttributesW(q) != INVALID_FILE_ATTRIBUTES);
        check("SHCreateDirectoryEx again", SHCreateDirectoryExW(0, q, 0) == ERROR_ALREADY_EXISTS);
        /* RemoveDirectory only removes empty folders */
        q[n + 15] = 0; check("remove two", RemoveDirectoryW(q));
        q[n + 11] = 0; check("remove one", RemoveDirectoryW(q));
        q[n + 7] = 0;  check("remove the first", RemoveDirectoryW(q));
    }
    check("SHStrDup", w9x_SHStrDupW(L"abc", &d) == S_OK && d && !wcscmp(d, L"abc"));
    CoTaskMemFree(d);
    check("SHStrDup null", FAILED(w9x_SHStrDupW(0, &d)) && !d);
    snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    printf("toolhelp snapshot: %s\n", snap == INVALID_HANDLE_VALUE ? "none" : "yes");
    if (snap != INVALID_HANDLE_VALUE) CloseHandle(snap);
    n = 0;
    hr = ScriptItemize(L"abc", 3, 8, 0, 0, it, &n);
    printf("ScriptItemize: %08lx\n", (long)hr);
    InternetGetConnectedStateExW(&fl, p, MAX_PATH, 0);
    i = InternetQueryOptionW(0, INTERNET_OPTION_PER_CONNECTION_OPTION, 0, &sz);
    printf("InternetQueryOption: %d error %lu\n", i, GetLastError());
    dc = GetDC(0);
    printf("SetLayout: %08lx\n", SetLayout(dc, 0));
    ReleaseDC(0, dc);
    SetThreadExecutionState(ES_CONTINUOUS);
    {   /* message-only windows are a Windows 2000 feature */
        HWND w;
        SetLastError(0);
        w = CreateWindowExA(0, "STATIC", "", 0, 0, 0, 0, 0, HWND_MESSAGE, 0, 0, 0);
        printf("message-only window: %s, error %lu\n", w ? "yes" : "no", GetLastError());
        if (w) DestroyWindow(w);
    }
    check("monitor info through the shim",
          GetMonitorInfoW(MonitorFromWindow(GetDesktopWindow(), MONITOR_DEFAULTTOPRIMARY), &m) &&
          m.rcMonitor.right > 0);
}

int main(int argc, char **argv)
{
    int vm = argc > 1 && !strcmp(argv[1], "vm");
    setvbuf(stdout, 0, _IONBF, 0);
    nine = (GetVersion() & 0x80000000) != 0;
    printf("Windows %lu.%lu%s\n", GetVersion() & 255, (GetVersion() >> 8) & 255, nine ? " (9x)" : "");
    paths();
    windows_();
    if (vm) {
        longpath();
        registry();
    } else {
        printf("skipped: long path and registry tests (run \"nt4fb vm\" in a virtual machine)\n");
    }
    bound(vm);
    printf("%d checks, %d bad, %d different from the system\n%s\n", checks, bad, diffs, bad ? "FAILED" : "PASSED");
    return bad;
}
