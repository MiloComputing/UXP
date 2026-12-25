/* InitCommonControlsEx for a comctl32.dll older than 4.70. */
#include "w9xutil.h"
#include <commctrl.h>

BOOL WINAPI w9x_InitCommonControlsEx(const INITCOMMONCONTROLSEX *icc)
{
    (void)icc;
    InitCommonControls();
    return TRUE;
}
