/* NSIS plug-in for the setup program. NSIS's own System plug-in doesn't load
   on Windows 95 (it has a TLS directory) or without a recent msvcrt.dll, so
   this one uses neither. Built by make-installer.sh. */
#include <windows.h>
#include <ddeml.h>

/* the arguments of a plug-in function; variables holds $0..$9, $R0..$R9, ... */
#define PLUGIN(name) __declspec(dllexport) void __cdecl name(HWND parent, int size, \
                                                             char *variables, void **stack)

static int usable(const char *file)
{
    HMODULE m = LoadLibraryA(file);
    int r;
    if (!m) return 0;
    /* missing in the version on the Windows 95 OSR 2 CD */
    r = GetProcAddress(m, "_lock") && GetProcAddress(m, "_unlock") &&
        GetProcAddress(m, "__lc_codepage") ? 2 : 1;
    FreeLibrary(m);
    return r;
}

/* $0: a file to accept as well. Returns in $0: ok, old or missing. */
PLUGIN(CheckCRT)
{
    UINT mode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
    int r = usable("msvcrt.dll");
    if (r < 2 && GetFileAttributesA(variables) != 0xFFFFFFFF && usable(variables) == 2)
        r = 2;
    SetErrorMode(mode);
    lstrcpyA(variables, r == 2 ? "ok" : r ? "old" : "missing");
}

/* Drop every registration of the font file $0. */
PLUGIN(UnloadFont)
{
    int i;
    for (i = 0; i < 64 && RemoveFontResourceA(variables); i++)
        ;
}

static HDDEDATA CALLBACK dde_callback(UINT type, UINT fmt, HCONV conv, HSZ s1, HSZ s2,
                                      HDDEDATA data, DWORD d1, DWORD d2)
{
    return 0;
}

/* Send the commands in $0 to Program Manager, for NT 3.51, which has no Start
   menu. Returns in $0: ok or error. */
PLUGIN(Progman)
{
    DWORD inst = 0;
    HSZ name;
    HCONV conv = 0;
    HDDEDATA r = 0;
    if (!DdeInitializeA(&inst, dde_callback, APPCMD_CLIENTONLY, 0)) {
        name = DdeCreateStringHandleA(inst, "PROGMAN", CP_WINANSI);
        conv = DdeConnect(inst, name, name, 0);
        if (conv) {
            r = DdeClientTransaction((BYTE *)variables, lstrlenA(variables) + 1, conv, 0, 0,
                                     XTYP_EXECUTE, 10000, 0);
            DdeDisconnect(conv);
        }
        DdeFreeStringHandle(inst, name);
        DdeUninitialize(inst);
    }
    lstrcpyA(variables, r ? "ok" : "error");
}

BOOL WINAPI DllEntry(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    return TRUE;
}
