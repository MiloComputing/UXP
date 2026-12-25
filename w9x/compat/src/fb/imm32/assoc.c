/* ImmAssociateContextEx for systems with only ImmAssociateContext. The
   window's original context is kept in a window property, so that
   IACE_DEFAULT can put it back. IACE_CHILDREN is not supported. */
#include "w9xutil.h"
#include <imm.h>

#define PROP "w9xcompat.himc"

BOOL WINAPI w9x_ImmAssociateContextEx(HWND hwnd, HIMC himc, DWORD flags)
{
    typedef HANDLE (WINAPI *GP)(HWND, LPCSTR);
    typedef BOOL (WINAPI *SP)(HWND, LPCSTR, HANDLE);
    typedef BOOL (WINAPI *ISW)(HWND);
    GP get = (GP)w9xu_real("user32.dll", "GetPropA");
    GP rem = (GP)w9xu_real("user32.dll", "RemovePropA");
    SP set = (SP)w9xu_real("user32.dll", "SetPropA");
    ISW isw = (ISW)w9xu_real("user32.dll", "IsWindow");
    HIMC old;
    if (!get || !rem || !set || !isw || !isw(hwnd))
        return FALSE;
    if (flags & IACE_CHILDREN) {
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return FALSE;
    }
    if (flags & IACE_DEFAULT) {
        old = (HIMC)get(hwnd, PROP);
        if (old) {              /* else it still has its original context */
            ImmAssociateContext(hwnd, old);
            rem(hwnd, PROP);
        }
        return TRUE;
    }
    old = ImmAssociateContext(hwnd, himc);
    if (old && !get(hwnd, PROP))
        set(hwnd, PROP, (HANDLE)old);
    return TRUE;
}
