/* ShellExecuteExW for NT 3.51, which only has ShellExecute. Programs are
   started directly, so that the caller gets the process handle. */
#include "w9xutil.h"
#include <shellapi.h>

BOOL WINAPI w9x_ShellExecuteExW(SHELLEXECUTEINFOW *si)
{
    const WCHAR *verb = si->lpVerb;
    DWORD type;
    INT_PTR r;
    if (!si->lpFile) {          /* an item id list */
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return FALSE;
    }
    si->hProcess = 0;
    if ((si->fMask & SEE_MASK_NOCLOSEPROCESS) && (!verb || !lstrcmpiW(verb, L"open")) &&
        GetBinaryTypeW(si->lpFile, &type)) {
        STARTUPINFOW st;
        PROCESS_INFORMATION pi;
        int len = lstrlenW(si->lpFile) + (si->lpParameters ? lstrlenW(si->lpParameters) : 0) + 4;
        WCHAR *cmd = (WCHAR *)HeapAlloc(GetProcessHeap(), 0, len * sizeof(WCHAR));
        BOOL ok;
        if (!cmd) {
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return FALSE;
        }
        cmd[0] = '"';
        lstrcpyW(cmd + 1, si->lpFile);
        lstrcatW(cmd, si->lpParameters ? L"\" " : L"\"");
        if (si->lpParameters) lstrcatW(cmd, si->lpParameters);
        ZeroMemory(&st, sizeof st);
        st.cb = sizeof st;
        st.dwFlags = STARTF_USESHOWWINDOW;
        st.wShowWindow = (WORD)si->nShow;
        ok = CreateProcessW(si->lpFile, cmd, 0, 0, FALSE, 0, 0, si->lpDirectory, &st, &pi);
        HeapFree(GetProcessHeap(), 0, cmd);
        if (ok) {
            CloseHandle(pi.hThread);
            si->hProcess = pi.hProcess;
            si->hInstApp = (HINSTANCE)33;
        }
        return ok;
    }
    r = (INT_PTR)ShellExecuteW(si->hwnd, verb, si->lpFile, si->lpParameters, si->lpDirectory, si->nShow);
    si->hInstApp = (HINSTANCE)r;
    if (r > 32)
        return TRUE;
    /* the codes up to 32 are mostly the matching Windows errors */
    SetLastError(r == 0 ? ERROR_NOT_ENOUGH_MEMORY : r == SE_ERR_NOASSOC ? ERROR_NO_ASSOCIATION : (DWORD)r);
    return FALSE;
}
