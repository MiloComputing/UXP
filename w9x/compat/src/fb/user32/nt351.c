/* user32 functions that NT 3.51 exports but has not implemented. It has one
   keyboard layout at a time. */
#include "w9xutil.h"

HKL WINAPI w9x_GetKeyboardLayout(DWORD thread)
{
    WCHAR name[KL_NAMELENGTH];
    DWORD id = 0;
    int i;
    (void)thread;
    if (!GetKeyboardLayoutNameW(name))
        return 0;
    for (i = 0; i < 8 && name[i]; i++)
        id = id << 4 | (name[i] <= '9' ? name[i] - '0' : (name[i] | 32) - 'a' + 10);
    return (HKL)(DWORD_PTR)MAKELONG(LOWORD(id), LOWORD(id));
}

int WINAPI w9x_GetKeyboardLayoutList(int n, HKL *list)
{
    if (n > 0 && list)
        list[0] = w9x_GetKeyboardLayout(0);
    return 1;
}

/* These exist there with two parameters instead of four, so calling them ruins
   the caller's stack. Windows 95 doesn't have them. */
BOOL WINAPI w9x_EnumDisplayDevicesA(LPCSTR dev, DWORD i, PDISPLAY_DEVICEA dd, DWORD flags)
{
    (void)dev; (void)i; (void)flags;
    if (dd && dd->cb > sizeof(DWORD))
        ZeroMemory((char *)dd + sizeof(DWORD), dd->cb - sizeof(DWORD));
    return FALSE;
}

BOOL WINAPI w9x_EnumDisplayDevicesW(LPCWSTR dev, DWORD i, PDISPLAY_DEVICEW dd, DWORD flags)
{
    (void)dev; (void)i; (void)flags;
    if (dd && dd->cb > sizeof(DWORD))
        ZeroMemory((char *)dd + sizeof(DWORD), dd->cb - sizeof(DWORD));
    return FALSE;
}
