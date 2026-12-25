/* What this Windows accepts of the things Darkside treats differently on 9x
   or takes for granted from Windows 2000. Prints answers; judges only the
   random numbers. Changes the registry (and undoes it) with the argument
   "vm": only in a virtual machine.
   Build: gcc -O1 -march=pentium2 -D_WIN32_WINNT=0x502 -D_WIN32_IE=0x603
     nt4sys.c -o nt4sys.exe -Lout/lib -lgdi32 -lcomdlg32 -lshell32 -lwinmm */
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <mmsystem.h>
#include <wincrypt.h>
#include <stdio.h>
#include <string.h>

BOOLEAN NTAPI SystemFunction036(PVOID, ULONG);
WINGDIAPI int WINAPI GetRandomRgn(HDC, HRGN, INT);

static DWORD WINAPI closer(LPVOID t)
{
    int i;
    for (i = 0; i < 40; i++) {
        HWND w;
        Sleep(250);
        w = FindWindowA(0, (char *)t);
        if (w) { Sleep(500); PostMessageA(w, WM_COMMAND, IDCANCEL, 0); return 1; }
    }
    return 0;
}

static void filedlg(DWORD size)
{
    OPENFILENAMEW o = {0};
    WCHAR f[300] = L"";
    DWORD id, shown = 0, r;
    HANDLE h = CreateThread(0, 0, closer, "s5dlg", 0, &id);
    o.lStructSize = size; o.lpstrFile = f; o.nMaxFile = 300; o.lpstrTitle = L"s5dlg";
    o.Flags = OFN_EXPLORER;
    r = GetOpenFileNameW(&o);
    printf("file dialog, size %lu: returned %lu, error 0x%lx", size, r, CommDlgExtendedError());
    if (WaitForSingleObject(h, 12000) == 0) GetExitCodeThread(h, &shown);
    printf(", %s\n", shown ? "shown" : "NOT SHOWN");
}

static void menu(UINT size)
{
    HMENU m = CreatePopupMenu();
    MENUITEMINFOW i;
    BOOL r;
    AppendMenuW(m, MF_STRING, 5, L"x");
    memset(&i, 0, sizeof i);
    i.cbSize = size; i.fMask = MIIM_STATE; i.fState = MFS_GRAYED;
    SetLastError(0);
    r = SetMenuItemInfoW(m, 5, FALSE, &i);
    printf("SetMenuItemInfo, size %u: %d, error %lu, state 0x%x\n", size, r, GetLastError(),
           GetMenuState(m, 5, MF_BYCOMMAND));
    DestroyMenu(m);
}

static void tray(HWND w, DWORD size, const char *what)
{
    NOTIFYICONDATAW n;
    BOOL a, d;
    memset(&n, 0, sizeof n);
    n.cbSize = size; n.hWnd = w; n.uID = 7; n.uFlags = NIF_ICON | NIF_TIP | NIF_INFO;
    n.hIcon = LoadIcon(0, IDI_APPLICATION); lstrcpyW(n.szTip, L"tip");
    a = Shell_NotifyIconW(NIM_ADD, &n);
    Sleep(300);
    d = Shell_NotifyIconW(NIM_DELETE, &n);
    printf("tray icon, %s size %lu: add %d, delete %d\n", what, size, a, d);
}

static void cost(void)
{
    DWORD t, n, a, b;
    volatile DWORD x = 0;
    (void)x;
    MSG m;
#define TIME(name, stmt) t = GetTickCount(); n = 0; do { int k; for (k = 0; k < 200; k++) { stmt; } n += 200; } while (GetTickCount() - t < 300); \
    printf("%-24s %8.3f us\n", name, 1000.0 * (GetTickCount() - t) / n)
    TIME("GetTickCount", x += GetTickCount());
    TIME("timeGetTime", x += timeGetTime());
    TIME("GetSystemTimeAsFileTime", FILETIME f; GetSystemTimeAsFileTime(&f));
    TIME("PeekMessage", PeekMessageW(&m, 0, 0, 0, PM_NOREMOVE));
    TIME("GetDC+ReleaseDC", ReleaseDC(0, GetDC(0)));
    a = GetTickCount(); while ((b = GetTickCount()) == a) ; a = b; while ((b = GetTickCount()) == a) ;
    printf("GetTickCount step %lu ms, ", b - a);
    a = timeGetTime(); while ((b = timeGetTime()) == a) ; a = b; while ((b = timeGetTime()) == a) ;
    printf("timeGetTime step %lu ms\n", b - a);
}

static void rgn(void)
{
    WNDCLASSW c = {0};
    HWND w, top;
    HRGN r = CreateRectRgn(0, 0, 0, 0);
    RECT b, i = {10, 10, 60, 40};
    POINT o = {0, 0};
    PAINTSTRUCT ps;
    HDC dc;
    int k;
    c.lpfnWndProc = DefWindowProcW; c.lpszClassName = L"s5"; c.hInstance = GetModuleHandle(0);
    c.style = CS_DBLCLKS | 0x20000;
    printf("window class with CS_DROPSHADOW: ");
    if (RegisterClassW(&c)) printf("accepted\n");
    else { printf("refused, error %lu\n", GetLastError()); c.style = 0; RegisterClassW(&c); }
    w = CreateWindowW(L"s5", L"s5 window", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 150, 120, 300, 200, 0, 0, c.hInstance, 0);
    SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    UpdateWindow(w);
    ClientToScreen(w, &o);
    InvalidateRect(w, &i, FALSE);
    dc = BeginPaint(w, &ps);
    k = GetRandomRgn(dc, r, 4);
    GetRgnBox(r, &b);
    printf("GetRandomRgn %d: box %ld,%ld-%ld,%ld; client origin on screen %ld,%ld; rcPaint %ld,%ld-%ld,%ld\n", k,
           b.left, b.top, b.right, b.bottom, o.x, o.y, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right, ps.rcPaint.bottom);
    EndPaint(w, &ps);
    top = CreateWindowExW(0x80000 /* layered */, L"s5", L"", WS_POPUP, 0, 0, 50, 50, 0, 0, c.hInstance, 0);
    printf("WS_EX_LAYERED window: %s, extended style 0x%lx\n", top ? "created" : "refused", top ? GetWindowLongW(top, GWL_EXSTYLE) : 0);
    printf("UpdateLayeredWindow in user32: %s\n", GetProcAddress(GetModuleHandleA("user32.dll"), "UpdateLayeredWindow") ? "yes" : "no");
    tray(w, NOTIFYICONDATAW_V1_SIZE, "V1"); tray(w, NOTIFYICONDATAW_V2_SIZE, "V2"); tray(w, sizeof(NOTIFYICONDATAW), "full");
    DestroyWindow(w);
}

int main(int argc, char **argv)
{
    HCRYPTPROV p = 0;
    BYTE a[16] = {0}, b[16] = {0};
    BOOL s, g;
    DWORD v = GetVersion();
    setvbuf(stdout, 0, _IONBF, 0);
    printf("Windows %lu.%lu%s\n", v & 0xff, (v >> 8) & 0xff, v & 0x80000000 ? " (9x)" : "");
    s = CryptAcquireContextA(&p, 0, 0, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT | CRYPT_SILENT);
    printf("CryptAcquireContext silent: %d, error 0x%lx\n", s, s ? 0 : GetLastError());
    if (!s) printf("  without CRYPT_SILENT: %d\n", s = CryptAcquireContextA(&p, 0, 0, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT));
    g = s && CryptGenRandom(p, 16, a) && CryptGenRandom(p, 16, b) && memcmp(a, b, 16);
    printf("%s  random numbers come from CryptoAPI (system has SystemFunction036: %d)\n", g ? "ok  " : "BAD ",
           GetProcAddress(LoadLibraryA("advapi32.dll"), "SystemFunction036") != 0);
    printf("SystemFunction036: %d\n", SystemFunction036(a, 16));
    rgn(); menu(44); menu(48);
    cost();
    if (argc > 1 && !strcmp(argv[1], "vm")) {
        HKEY k; char d[40] = ""; LONG n = sizeof d;
        RegSetValueA(HKEY_CURRENT_USER, "Software\\Classes\\s5test", REG_SZ, "x", 1);
        printf("HKCU\\Software\\Classes seen in HKCR: %s\n",
               RegQueryValueA(HKEY_CLASSES_ROOT, "s5test", d, &n) == 0 ? "yes" : "no");
        RegDeleteKeyA(HKEY_CURRENT_USER, "Software\\Classes\\s5test");
        printf("RegCreateKey HKCR: %ld\n", RegCreateKeyA(HKEY_CLASSES_ROOT, "s5test\\a", &k));
        RegCloseKey(k);
        printf("RegDeleteKey with subkeys: %ld\n", RegDeleteKeyA(HKEY_CLASSES_ROOT, "s5test"));
        RegDeleteKeyA(HKEY_CLASSES_ROOT, "s5test\\a"); RegDeleteKeyA(HKEY_CLASSES_ROOT, "s5test");
    }
    filedlg(OPENFILENAME_SIZE_VERSION_400W); filedlg(sizeof(OPENFILENAMEW));
    printf("done\n");
    return 0;
}
