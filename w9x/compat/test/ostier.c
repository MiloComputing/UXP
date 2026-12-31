/* Checks how the shim binds APIs on this Windows version. Link with
   -Lout/lib and run with W9XCOMPAT_LOG=1 to get w9xcompat.log as well.
     ostier          version checks through the shim
     ostier crash    then crash, to test C:\w9xcrash.txt (9x, NT 3.x, NT 4) */
#include <windows.h>
#include <stdio.h>

typedef BOOL (WINAPI *VVI)(LPOSVERSIONINFOEXW, DWORD, DWORDLONG);
static int bad;

static BOOL ask(VVI f, DWORD maj, DWORD min, WORD sp, BYTE op, DWORD types)
{
    OSVERSIONINFOEXW v;
    DWORDLONG m = 0;
    ZeroMemory(&v, sizeof v);
    v.dwOSVersionInfoSize = sizeof v;
    v.dwMajorVersion = maj; v.dwMinorVersion = min; v.wServicePackMajor = sp;
    if (types & VER_MAJORVERSION) m = VerSetConditionMask(m, VER_MAJORVERSION, op);
    if (types & VER_MINORVERSION) m = VerSetConditionMask(m, VER_MINORVERSION, op);
    if (types & VER_SERVICEPACKMAJOR) m = VerSetConditionMask(m, VER_SERVICEPACKMAJOR, op);
    return f(&v, types, m) != 0;
}

static void check(const char *what, BOOL got, BOOL want)
{
    printf("%-4s %s = %d\n", got == want ? "ok" : "BAD", what, got);
    if (got != want) bad++;
}

int main(int argc, char **argv)
{
    const DWORD MM = VER_MAJORVERSION | VER_MINORVERSION, MMS = MM | VER_SERVICEPACKMAJOR;
    OSVERSIONINFOA o;
    DWORD sp = 0;
    VVI real = (VVI)GetProcAddress(GetModuleHandleA("kernel32.dll"), "VerifyVersionInfoW");
    o.dwOSVersionInfoSize = sizeof o;
    GetVersionExA(&o);
    if (o.dwPlatformId == VER_PLATFORM_WIN32_NT) sscanf(o.szCSDVersion, "Service Pack %lu", &sp);
    printf("Windows %lu.%lu platform %lu \"%s\"\n", o.dwMajorVersion, o.dwMinorVersion,
           o.dwPlatformId, o.szCSDVersion);
    check(">= this version", ask(VerifyVersionInfoW, o.dwMajorVersion, o.dwMinorVersion, 0, VER_GREATER_EQUAL, MM), 1);
    check(">= this version + SP", ask(VerifyVersionInfoW, o.dwMajorVersion, o.dwMinorVersion, (WORD)sp, VER_GREATER_EQUAL, MMS), 1);
    check(">= next SP", ask(VerifyVersionInfoW, o.dwMajorVersion, o.dwMinorVersion, (WORD)(sp + 1), VER_GREATER_EQUAL, MMS), 0);
    check(">= 99.0", ask(VerifyVersionInfoW, 99, 0, 0, VER_GREATER_EQUAL, MM), 0);
    check("== this version", ask(VerifyVersionInfoW, o.dwMajorVersion, o.dwMinorVersion, 0, VER_EQUAL, MM), 1);
    if (real)
        printf("info the system's own VerifyVersionInfoW: >= this %d, >= 99.0 %d\n",
               ask(real, o.dwMajorVersion, o.dwMinorVersion, 0, VER_GREATER_EQUAL, MM),
               ask(real, 99, 0, 0, VER_GREATER_EQUAL, MM));
    else
        printf("info no VerifyVersionInfoW on this system\n");
    check("GetTickCount64 agrees with GetTickCount",
          (DWORD)GetTickCount64() - GetTickCount() + 100 < 200, 1);
    printf("%s\n", bad ? "FAILED" : "PASSED");
    fflush(stdout);
    if (argc > 1 && !lstrcmpA(argv[1], "crash"))
        __builtin_trap();   /* 9x maps the first page for DOS: a write there doesn't fault */
    return bad;
}
