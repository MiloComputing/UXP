/* Tests the fallbacks that Windows 95 and NT 3.51 need. They are called
   directly, whatever this system has. Changes nothing but one temporary file.
   Build: gcc -O2 -march=pentium2 -D_WIN32_WINNT=0x0A00 -Isrc w95fb.c
     -o w95fb.exe -Lout/lib -lole32 -lgdi32 -luser32 */
#include "../src/fb/advapi32/random.c"
#include <objbase.h>
#include <propidl.h>
#include <stdio.h>
#include <string.h>

BOOL WINAPI w9x_GetFileAttributesExA(LPCSTR, GET_FILEEX_INFO_LEVELS, LPVOID);
BOOL WINAPI w9x_GetFileAttributesExW(LPCWSTR, GET_FILEEX_INFO_LEVELS, LPVOID);
BOOL WINAPI w9x_GetDiskFreeSpaceExW(LPCWSTR, PULARGE_INTEGER, PULARGE_INTEGER, PULARGE_INTEGER);
BOOL WINAPI w9x_GetDiskFreeSpaceExA(LPCSTR, PULARGE_INTEGER, PULARGE_INTEGER, PULARGE_INTEGER);
DWORD WINAPI w9x_SignalObjectAndWait(HANDLE, HANDLE, DWORD, BOOL);
LPVOID WINAPI w9x_VirtualAllocEx(HANDLE, LPVOID, SIZE_T, DWORD, DWORD);
BOOL WINAPI w9x_VirtualFreeEx(HANDLE, LPVOID, SIZE_T, DWORD);
BOOL WINAPI w9x_TryEnterCriticalSection(LPCRITICAL_SECTION);
HWND WINAPI w9x_GetAncestor(HWND, UINT);
BOOL WINAPI w9x_GetGUIThreadInfo(DWORD, PGUITHREADINFO);
DWORD WINAPI w9x_MsgWaitForMultipleObjectsEx(DWORD, const HANDLE *, DWORD, DWORD, DWORD);
int WINAPI w9x_ToUnicodeEx(UINT, UINT, const BYTE *, LPWSTR, int, UINT, HKL);
BOOL WINAPI w9x_TrackMouseEvent(LPTRACKMOUSEEVENT);
HRESULT WINAPI w9x_CoInitializeEx(LPVOID, DWORD);
HRESULT WINAPI w9x_PropVariantClear(PROPVARIANT *);

int WINAPI w9x_MultiByteToWideChar(UINT, DWORD, LPCSTR, int, LPWSTR, int);
int WINAPI w9x_WideCharToMultiByte(UINT, DWORD, LPCWSTR, int, LPSTR, int, LPCSTR, LPBOOL);

static int bad;
static void ok(const char *what, int good)
{
    printf("%s %s\n", good ? "ok  " : "FAIL", what);
    if (!good) bad++;
}

static CRITICAL_SECTION cs;
static HANDLE e1, e2;
static volatile int took;
static DWORD WINAPI holder(LPVOID p)
{
    (void)p;
    EnterCriticalSection(&cs);
    SetEvent(e1);
    WaitForSingleObject(e2, 10000);
    LeaveCriticalSection(&cs);
    return 0;
}
static DWORD WINAPI trier(LPVOID p)
{
    (void)p;
    took = w9x_TryEnterCriticalSection(&cs);
    if (took) LeaveCriticalSection(&cs);
    return 0;
}

static int leaves;
static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_MOUSELEAVE) leaves++;
    return DefWindowProcA(h, m, w, l);
}

static void rng(void)
{
    static const unsigned char want[4] = { 0xba, 0x78, 0x16, 0xbf };
    static unsigned char big[65536];
    unsigned char o[32], a[32], b[32];
    static ULONGLONG t[2049];
    static int cnt[4096];
    struct sha256 s;
    int i, k, bits = 0, most = 0, used = 0;
    DWORD t0;
    HCRYPTPROV p = 0;
    sha256_init(&s); sha256_add(&s, "abc", 3); sha256_end(&s, o);
    ok("SHA-256(abc)", !memcmp(o, want, 4) && o[31] == 0xad);
    sha256_init(&s); for (i = 0; i < 1000000; i++) sha256_add(&s, "a", 1); sha256_end(&s, o);
    ok("SHA-256(a million a)", o[0] == 0xcd && o[1] == 0xc7 && o[31] == 0xd0);
    printf("CryptoAPI: %s\n", CryptAcquireContextA(&p, 0, 0, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT) &&
           CryptGenRandom(p, 8, a) ? "works" : "missing or refused");
    ok("CryptAcquireContextW, silent", w9x_CryptAcquireContextW(&p, 0, 0, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT | CRYPT_SILENT));
    printf("provider: %s\n", p == OWN_PROV ? "our own" : "the system's");
    ok("CryptGenRandom", w9x_CryptGenRandom(p, 32, a) && w9x_CryptGenRandom(p, 32, b) && memcmp(a, b, 32));
    ok("CryptReleaseContext", w9x_CryptReleaseContext(p, 0));
    t0 = GetTickCount();
    own_random(a, 32);
    printf("own generator: first call %lu ms\n", GetTickCount() - t0);
    t0 = GetTickCount();
    own_random(big, sizeof big);
    printf("own generator: 64 KB in %lu ms\n", GetTickCount() - t0);
    own_random(b, 32);
    ok("two requests differ", memcmp(a, b, 32));
    for (i = 0; i < (int)sizeof big; i++) for (k = big[i]; k; k >>= 1) bits += k & 1;
    printf("bits set: %d of 524288\n", bits);
    ok("about half the bits set", bits > 260300 && bits < 263990);
    /* how unpredictable is the time of one round of jitter()? */
    for (i = 0; i <= 2048; i++) { jitter_round(&s, 1); t[i] = cycles(); }
    for (i = 0; i < 2048; i++) { k = (int)((t[i + 1] - t[i]) & 4095); if (!cnt[k]++) used++; if (cnt[k] > most) most = cnt[k]; }
    printf("jitter: %d different times in 2048 rounds, the commonest %d times\n", used, most);
    ok("cycle counter varies", used > 64 && most < 512);
}

static int dec(const char *u, const WCHAR *want, int n)
{
    WCHAR w[16];
    int k = w9x_MultiByteToWideChar(CP_UTF8, 0, u, -1, w, 16);
    return k == n + 1 && !memcmp(w, want, (n + 1) * 2) && w9x_MultiByteToWideChar(CP_UTF8, 0, u, -1, 0, 0) == k;
}

static void utf8(void)
{
    static const char good[] = "a\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80";
    WCHAR w[16]; char c[16];
    ok("UTF-8 decode", dec(good, L"a\x00e9\x20ac\xd83d\xde00", 5));
    ok("UTF-8 encode", w9x_WideCharToMultiByte(CP_UTF8, 0, L"a\x00e9\x20ac\xd83d\xde00", -1, c, 16, 0, 0) == 11 && !strcmp(c, good));
    ok("UTF-8 no terminator", w9x_MultiByteToWideChar(CP_UTF8, 0, good, 3, w, 2) == 2 && w[1] == 0xe9);
    ok("UTF-8 too small", !w9x_MultiByteToWideChar(CP_UTF8, 0, good, 3, w, 1) && GetLastError() == ERROR_INSUFFICIENT_BUFFER);
    ok("UTF-8 surrogate needs two", !w9x_MultiByteToWideChar(CP_UTF8, 0, good + 6, 4, w, 1));
    ok("UTF-8 encode too small", !w9x_WideCharToMultiByte(CP_UTF8, 0, L"\x20ac", 1, c, 2, 0, 0));
    ok("UTF-8 bad byte", dec("a\xff" "b", L"a\xfffd" L"b", 3) && dec("\xe2\x82", L"\xfffd", 1));
    ok("UTF-8 too long form", dec("\xc0\x80", L"\xfffd\xfffd", 2) && dec("\xe0\x80\x80", L"\xfffd\xfffd\xfffd", 3));
    ok("UTF-8 surrogate as bytes", dec("\xed\xa0\x80", L"\xfffd\xfffd\xfffd", 3));
    ok("UTF-8 strict", !w9x_MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, "\xff", 1, w, 16) && GetLastError() == ERROR_NO_UNICODE_TRANSLATION);
    ok("UTF-8 lone surrogate", w9x_WideCharToMultiByte(CP_UTF8, 0, L"\xd800", 1, c, 16, 0, 0) == 3 && (BYTE)c[0] == 0xef);
    ok("ANSI still works", w9x_MultiByteToWideChar(CP_ACP, 0, "abc", -1, w, 16) == 4 && w[2] == 'c');
}

int main(int argc, char **argv)
{
    char dir[MAX_PATH], f[MAX_PATH], g[MAX_PATH];
    WIN32_FILE_ATTRIBUTE_DATA d;
    ULARGE_INTEGER av, to, fr;
    HANDLE h; DWORD n, id; void *v; int i;
    DWORD ver = GetVersion();
    (void)argc; (void)argv;
    setvbuf(stdout, 0, _IONBF, 0);
    printf("Windows %d.%d (%08lx)\n", LOBYTE(ver), HIBYTE(LOWORD(ver)), ver);

    GetTempPathA(MAX_PATH, dir); GetTempFileNameA(dir, "w95", 0, f);
    h = CreateFileA(f, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); WriteFile(h, "12345", 5, &n, 0); CloseHandle(h);
    ok("GetFileAttributesExA file", w9x_GetFileAttributesExA(f, GetFileExInfoStandard, &d) && d.nFileSizeLow == 5 && d.ftLastWriteTime.dwHighDateTime);
    DeleteFileA(f);
    ok("GetFileAttributesExA missing file", !w9x_GetFileAttributesExA(f, GetFileExInfoStandard, &d) && GetLastError() == ERROR_FILE_NOT_FOUND);
    ok("GetFileAttributesExA root", w9x_GetFileAttributesExA("C:\\", GetFileExInfoStandard, &d) && (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY));
    strcpy(g, dir); strcat(g, "*.*");
    ok("GetFileAttributesExA wildcard refused", !w9x_GetFileAttributesExA(g, GetFileExInfoStandard, &d));
    if (!(GetVersion() & 0x80000000)) {
        ULARGE_INTEGER a2, t2, f2;
        ok("GetFileAttributesExW root", w9x_GetFileAttributesExW(L"C:\\", GetFileExInfoStandard, &d) && (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY));
        ok("GetFileAttributesExW missing file", !w9x_GetFileAttributesExW(L"C:\\nothere.xyz", GetFileExInfoStandard, &d) && GetLastError() == ERROR_FILE_NOT_FOUND);
        ok("GetDiskFreeSpaceExW", w9x_GetDiskFreeSpaceExW(L"C:\\temp", &a2, &t2, &f2) && a2.QuadPart && a2.QuadPart < t2.QuadPart);
    }
    ok("GetDiskFreeSpaceExA", w9x_GetDiskFreeSpaceExA(dir, &av, &to, &fr) && av.QuadPart && av.QuadPart < to.QuadPart);
    printf("     %lu of %lu MB free\n", (DWORD)(av.QuadPart >> 20), (DWORD)(to.QuadPart >> 20));

    v = w9x_VirtualAllocEx(GetCurrentProcess(), 0, 65536, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    ok("VirtualAllocEx/FreeEx", v && (*(int *)v = 1) && w9x_VirtualFreeEx(GetCurrentProcess(), v, 0, MEM_RELEASE));

    e1 = CreateEventA(0, FALSE, FALSE, 0); e2 = CreateEventA(0, FALSE, FALSE, 0);
    SetEvent(e2);
    ok("SignalObjectAndWait", w9x_SignalObjectAndWait(e1, e2, 1000, FALSE) == WAIT_OBJECT_0 && WaitForSingleObject(e1, 0) == WAIT_OBJECT_0);
    ok("SignalObjectAndWait timeout", w9x_SignalObjectAndWait(e1, e2, 10, FALSE) == WAIT_TIMEOUT);
    ResetEvent(e1);

    InitializeCriticalSection(&cs);
    if (ver & 0x80000000) {
        DWORD *c = (DWORD *)&cs;
        printf("     lock free   "); for (i = 0; i < 6; i++) printf(" %08lx", c[i]);
        EnterCriticalSection(&cs);
        printf("\n     lock entered"); for (i = 0; i < 6; i++) printf(" %08lx", c[i]);
        {
            DWORD *k = (DWORD *)c[3];
            if (!IsBadReadPtr(k, 32)) { printf("\n     its data entered"); for (i = 0; i < 8; i++) printf(" %08lx", k[i]); }
            EnterCriticalSection(&cs);
            if (!IsBadReadPtr(k, 32)) { printf("\n     entered twice   "); for (i = 0; i < 8; i++) printf(" %08lx", k[i]); }
            LeaveCriticalSection(&cs); LeaveCriticalSection(&cs);
            if (!IsBadReadPtr(k, 32)) { printf("\n     its data free   "); for (i = 0; i < 8; i++) printf(" %08lx", k[i]); }
        }
        printf("\n");
        h = CreateThread(0, 0, holder, 0, 0, &id); WaitForSingleObject(e1, 5000);
        h = CreateThread(0, 0, trier, 0, 0, &id);
        took = -1;
        n = WaitForSingleObject(h, 2000);
        ok("TryEnterCriticalSection returns while held", n == WAIT_OBJECT_0 && !took);
        SetEvent(e2); Sleep(300);
        ok("TryEnterCriticalSection when free", w9x_TryEnterCriticalSection(&cs));
        ok("TryEnterCriticalSection again", w9x_TryEnterCriticalSection(&cs));
        LeaveCriticalSection(&cs);
        h = CreateThread(0, 0, trier, 0, 0, &id); took = -1; WaitForSingleObject(h, 2000);
        ok("still held after one Leave", !took);
        LeaveCriticalSection(&cs);
        h = CreateThread(0, 0, trier, 0, 0, &id); took = -1; WaitForSingleObject(h, 2000);
        ok("free after the second Leave", took == 1);
    }

    {
        WNDCLASSA wc; HWND top, own, kid, kid2; GUITHREADINFO gi; TRACKMOUSEEVENT t; MSG m; POINT pt;
        BYTE ks[256]; WCHAR o[4]; HKL kl = GetKeyboardLayout(0);
        ZeroMemory(&wc, sizeof wc); wc.lpfnWndProc = wp; wc.lpszClassName = "w95fb"; wc.hInstance = GetModuleHandleA(0);
        RegisterClassA(&wc);
        top = CreateWindowA("w95fb", "w95fb", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 200, 150, 0, 0, wc.hInstance, 0);
        own = CreateWindowA("w95fb", "owned", WS_POPUP | WS_VISIBLE, 300, 50, 50, 50, top, 0, wc.hInstance, 0);
        kid = CreateWindowA("w95fb", "", WS_CHILD | WS_VISIBLE, 0, 0, 100, 100, own, 0, wc.hInstance, 0);
        kid2 = CreateWindowA("w95fb", "", WS_CHILD | WS_VISIBLE, 0, 0, 50, 50, kid, 0, wc.hInstance, 0);
        printf("     top %p own %p kid %p kid2 %p desk %p; parents %p %p %p; styles %08lx %08lx %08lx\n", top, own, kid, kid2,
               GetDesktopWindow(), GetParent(own), GetParent(kid), GetParent(kid2),
               GetWindowLongA(own, GWL_STYLE), GetWindowLongA(kid, GWL_STYLE), GetWindowLongA(kid2, GWL_STYLE));
        {
            typedef LONG (WINAPI *GWL)(HWND, int); GWL a = (GWL)GetProcAddress(GetModuleHandleA("user32.dll"), "GetWindowLongA");
            SetLastError(0); n = a(kid, GWL_STYLE); printf("     style %08lx err %lu;", n, GetLastError());
            n = a(kid, GWL_EXSTYLE); printf(" exstyle %08lx; hinstance %08lx; wndproc %08lx; class style %08lx; word style %04x %04x; visible %d; ischild %d\n", n, a(kid, GWL_HINSTANCE), a(kid, GWL_WNDPROC), GetClassLongA(kid, GCL_STYLE), GetWindowWord(kid, -16), GetWindowWord(kid, -14), IsWindowVisible(kid), IsChild(own, kid));
            { char *b = (char *)a; printf("     code"); for (i = 0; i < 32; i++) printf(" %02x", (BYTE)b[i]); printf("\n"); }
        }
        printf("     got parent %p %p, root %p\n", w9x_GetAncestor(kid2, GA_PARENT), w9x_GetAncestor(own, GA_PARENT), w9x_GetAncestor(kid2, GA_ROOT));
        ok("GetAncestor parent", w9x_GetAncestor(kid2, GA_PARENT) == kid && w9x_GetAncestor(own, GA_PARENT) == GetDesktopWindow());
        ok("GetAncestor root", w9x_GetAncestor(kid2, GA_ROOT) == own);
        ok("GetAncestor root owner", w9x_GetAncestor(kid2, GA_ROOTOWNER) == top);
        SetFocus(kid2); gi.cbSize = sizeof gi;
        ok("GetGUIThreadInfo", w9x_GetGUIThreadInfo(GetCurrentThreadId(), &gi) && gi.hwndFocus == GetFocus());
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        ok("MsgWait timeout", w9x_MsgWaitForMultipleObjectsEx(0, 0, 20, QS_ALLEVENTS | QS_RAWINPUT, MWMO_INPUTAVAILABLE) == WAIT_TIMEOUT);
        PostMessageA(top, WM_USER, 0, 0); PeekMessageA(&m, 0, 0, 0, PM_NOREMOVE);
        ok("MsgWait input seen before", w9x_MsgWaitForMultipleObjectsEx(0, 0, 500, QS_ALLINPUT, MWMO_INPUTAVAILABLE) == WAIT_OBJECT_0);
        SetEvent(e1);
        ok("MsgWait handle", w9x_MsgWaitForMultipleObjectsEx(1, &e1, 500, QS_ALLINPUT, MWMO_INPUTAVAILABLE) == WAIT_OBJECT_0);
        ZeroMemory(ks, sizeof ks); ks[VK_SHIFT] = 0x80;
        ok("ToUnicodeEx shift+A", w9x_ToUnicodeEx('A', MapVirtualKeyA('A', 0), ks, o, 4, 0, kl) == 1 && o[0] == 'A');
        ok("ToUnicodeEx F1 gives nothing", w9x_ToUnicodeEx(VK_F1, 0, ks, o, 4, 0, kl) == 0);
        GetCursorPos(&pt); SetCursorPos(120, 150);
        t.cbSize = sizeof t; t.dwFlags = TME_LEAVE; t.hwndTrack = top;
        SetWindowPos(top, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); UpdateWindow(top);
        ok("TrackMouseEvent", w9x_TrackMouseEvent(&t));
        for (i = 0; i < 20; i++) { while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(20); }
        ok("no leave while inside", leaves == 0);
        SetCursorPos(500, 400);
        for (i = 0; i < 20; i++) { while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(20); }
        ok("one leave after moving out", leaves == 1);
        SetCursorPos(pt.x, pt.y); DestroyWindow(own); DestroyWindow(top);
    }

    ok("CoInitializeEx", SUCCEEDED(w9x_CoInitializeEx(0, COINIT_APARTMENTTHREADED)));
    {
        PROPVARIANT pv; ZeroMemory(&pv, sizeof pv); pv.vt = VT_LPWSTR; pv.pwszVal = CoTaskMemAlloc(20);
        ok("PropVariantClear", w9x_PropVariantClear(&pv) == S_OK && pv.vt == VT_EMPTY);
        CoUninitialize();
    }
    if ((ver & 0x80000000) ? HIBYTE(LOWORD(ver)) >= 10 : LOBYTE(ver) >= 4)
        printf("UTF-8: the system's own conversion is used\n");
    else
        utf8();
    rng();
    printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad;
}
