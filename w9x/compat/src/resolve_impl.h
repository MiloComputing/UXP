/* w9xcompat: resolves APIs on first call. Must not call any thunked API. */
#include "w9xcompat.h"
/* Included once per DLL library so each library is self-contained. */

static int g_ostier = -1;
static HMODULE g_unicows;
static int g_unicows_tried;
static int g_log = -1;

/* 0 = Windows 9x, otherwise the NT major version (3, 4, 5, ...) */
static int w9x_ostier(void)
{
    if (g_ostier < 0) {
        DWORD v = GetVersion();
        g_ostier = (v & 0x80000000) ? 0 : (int)(v & 0xff);
    }
    return g_ostier;
}

static FARPROC w9x_real(const char *dll, const char *name)
{
    HMODULE m = GetModuleHandleA(dll);
    if (!m)
        m = LoadLibraryA(dll);
    return m ? GetProcAddress(m, name) : 0;
}

static FARPROC from_unicows(const char *name)
{
    if (!g_unicows_tried) {
        {
            unsigned short cw;
            __asm__ volatile ("fnstcw %0" : "=m" (cw));
            /* the real one: LoadLibraryA is itself thunked */
            typedef HMODULE (WINAPI *LLA)(LPCSTR);
            LLA lla = (LLA)GetProcAddress(GetModuleHandleA("kernel32.dll"), "LoadLibraryA");
            g_unicows = lla ? lla("unicows.dll") : 0;
            __asm__ volatile ("fnclex\n\tfldcw %0" : : "m" (cw));
        }
        g_unicows_tried = 1;
    }
    return g_unicows ? GetProcAddress(g_unicows, name) : 0;
}

/* Set W9XCOMPAT_LOG=1 to append a line per resolved fallback/stub to
   w9xcompat.log in the current directory. */
static void w9x_log(const char *what, const char *name)
{
    char buf[256];
    int n = 0;
    const char *s;
    DWORD w;
    HANDLE h;
    if (g_log < 0) {
        char v[8];
        g_log = GetEnvironmentVariableA("W9XCOMPAT_LOG", v, sizeof v) > 0;
    }
    if (!g_log)
        return;
    for (s = what; *s && n < 100; s++) buf[n++] = *s;
    buf[n++] = ' ';
    for (s = name; *s && n < 230; s++) buf[n++] = *s;
    {
        /* x87 control word and thread, to see who changes FPU state */
        unsigned short cwd;
        DWORD t = GetCurrentThreadId();
        int k;
        __asm__ volatile ("fnstcw %0" : "=m" (cwd));
        buf[n++] = ' '; buf[n++] = 'c'; buf[n++] = 'w'; buf[n++] = '=';
        for (k = 12; k >= 0; k -= 4) buf[n++] = "0123456789abcdef"[(cwd >> k) & 15];
        buf[n++] = ' '; buf[n++] = 't'; buf[n++] = '=';
        for (k = 28; k >= 0; k -= 4) buf[n++] = "0123456789abcdef"[(t >> k) & 15];
    }
    buf[n++] = '\r';
    buf[n++] = '\n';
    {
        /* through GetProcAddress: CreateFileA/WriteFile may be thunked */
        typedef HANDLE (WINAPI *CF)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
        typedef BOOL (WINAPI *WF)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED);
        CF cf = (CF)w9x_real("kernel32.dll", "CreateFileA");
        WF wf = (WF)w9x_real("kernel32.dll", "WriteFile");
        if (!cf || !wf)
            return;
        h = cf("w9xcompat.log", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
               0, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (h != INVALID_HANDLE_VALUE) {
            SetFilePointer(h, 0, 0, FILE_END);
            wf(h, buf, n, &w, 0);
            CloseHandle(h);
        }
    }
}


/* ---- crash log (Win9x, NT 3.x and NT 4.0) ----
   Win9x's crash dialog shows only EIP. On an unhandled exception, write
   C:\w9xcrash.txt with the faulting module/offset and
   every stack value that points into a loaded module, for symbolizing. */
typedef HANDLE (WINAPI *W9X_CF)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef BOOL (WINAPI *W9X_WF)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED);
static HANDLE g_crash_h;
static W9X_WF g_crash_wf;

static void cw(const char *s)
{
    DWORD n = 0, w;
    while (s[n]) n++;
    g_crash_wf(g_crash_h, s, n, &w, 0);
}

static void cwhex(DWORD v)
{
    char b[11];
    int i;
    b[0] = '0'; b[1] = 'x';
    for (i = 0; i < 8; i++) b[2 + i] = "0123456789abcdef"[(v >> (28 - 4 * i)) & 15];
    b[10] = 0;
    cw(b);
}

/* module base containing addr, or 0 */
static DWORD mod_of(DWORD addr)
{
    MEMORY_BASIC_INFORMATION m;
    DWORD base;
    if (!VirtualQuery((LPCVOID)addr, &m, sizeof m) || m.State != MEM_COMMIT)
        return 0;
    base = (DWORD)m.AllocationBase;
    if (!base || IsBadReadPtr((void *)base, 0x40) || *(WORD *)base != 0x5A4D)
        return 0;
    return base;
}

static void cwaddr(DWORD a)
{
    char name[MAX_PATH];
    DWORD base = mod_of(a);
    cwhex(a);
    if (base && GetModuleFileNameA((HMODULE)base, name, MAX_PATH)) {
        char *p = name, *q;
        for (q = name; *q; q++) if (*q == '\\') p = q + 1;
        cw(" ");
        cw(p);
        cw("+");
        cwhex(a - base);
    }
}

static void cwdec(DWORD v, int width)
{
    char b[12];
    int i = 11;
    b[i] = 0;
    do { b[--i] = (char)('0' + v % 10); v /= 10; width--; } while ((v || width > 0) && i > 0);
    cw(b + i);
}

/* A PE time stamp (seconds since 1970, UTC) as YYYY-MM-DD HH:MM. */
static void cwtime(DWORD t)
{
    DWORD days = t / 86400, rem = t % 86400;
    /* civil from days, after Howard Hinnant */
    long z = (long)days + 719468, era = z / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long y = (long)yoe + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    unsigned d = doy - (153 * mp + 2) / 5 + 1;
    unsigned m = mp < 10 ? mp + 3 : mp - 9;
    if (m <= 2) y++;
    cwdec((DWORD)y, 4); cw("-"); cwdec(m, 2); cw("-"); cwdec(d, 2);
    cw(" "); cwdec(rem / 3600, 2); cw(":"); cwdec(rem / 60 % 60, 2);
}

/* Which build crashed: the log keeps the reports of every version run on
   this computer. Version from the program's version resource; link time and
   load address of the main modules tell apart builds of one version. */
static void cwbuild(void)
{
    static const char *const mods[] = { 0, "xul.dll", "mozjs.dll", "mozglue.dll", "nss3.dll" };
    char name[MAX_PATH];
    HRSRC r = FindResourceA(0, MAKEINTRESOURCEA(1), MAKEINTRESOURCEA(16) /* RT_VERSION */);
    HGLOBAL g = r ? LoadResource(0, r) : 0;
    const DWORD *v = g ? (const DWORD *)LockResource(g) : 0;
    DWORD i, n = r ? SizeofResource(0, r) / 4 : 0;
    cw("build:");
    if (GetModuleFileNameA(0, name, MAX_PATH)) {
        char *p = name, *q;
        for (q = name; *q; q++) if (*q == '\\') p = q + 1;
        cw(" "); cw(p);
    }
    for (i = 0; v && i + 13 <= n; i++)
        if (v[i] == 0xFEEF04BD) {   /* VS_FIXEDFILEINFO: product version at +4, +5 */
            cw(" "); cwdec(v[i + 4] >> 16, 0); cw("."); cwdec(v[i + 4] & 0xFFFF, 0);
            cw("."); cwdec(v[i + 5] >> 16, 0);
            break;
        }
    for (i = 0; i < sizeof mods / sizeof mods[0]; i++) {
        DWORD base = (DWORD)GetModuleHandleA(mods[i]), pe;
        if (!base || IsBadReadPtr((void *)base, 0x40))
            continue;
        pe = base + *(DWORD *)(base + 0x3C);
        if (IsBadReadPtr((void *)pe, 0x60) || *(DWORD *)pe != 0x4550)
            continue;
        cw(i ? "; " : ", linked "); if (i) { cw(mods[i]); cw(" "); cwhex(base); cw(" "); }
        cwtime(*(DWORD *)(pe + 8));
    }
    cw(" UTC");
}

static LONG WINAPI w9x_crash_filter(EXCEPTION_POINTERS *ep)
{
    W9X_CF cf = (W9X_CF)w9x_real("kernel32.dll", "CreateFileA");
    CONTEXT *c = ep->ContextRecord;
    DWORD sp, i, v, top;
    MEMORY_BASIC_INFORMATION m;
    g_crash_wf = (W9X_WF)w9x_real("kernel32.dll", "WriteFile");
    if (!cf || !g_crash_wf)
        return EXCEPTION_CONTINUE_SEARCH;
    g_crash_h = cf("C:\\w9xcrash.txt", GENERIC_WRITE, FILE_SHARE_READ, 0, OPEN_ALWAYS, 0, 0);
    if (g_crash_h != INVALID_HANDLE_VALUE)
        SetFilePointer(g_crash_h, 0, 0, FILE_END);   /* append: several processes may crash */
    if (g_crash_h == INVALID_HANDLE_VALUE)
        return EXCEPTION_CONTINUE_SEARCH;
    cw("==== pid "); cwhex(GetCurrentProcessId());
    cw("\r\n"); cwbuild();
    cw("\r\nexception "); cwhex(ep->ExceptionRecord->ExceptionCode);
    cw(" at "); cwaddr(c->Eip);
    if (ep->ExceptionRecord->NumberParameters >= 2) {
        cw(" access "); cwhex(ep->ExceptionRecord->ExceptionInformation[1]);
    }
    cw("\r\neax="); cwhex(c->Eax); cw(" ebx="); cwhex(c->Ebx); cw(" ecx="); cwhex(c->Ecx);
    cw(" edx="); cwhex(c->Edx); cw(" esi="); cwhex(c->Esi); cw(" edi="); cwhex(c->Edi);
    cw("\r\nebp="); cwhex(c->Ebp); cw(" esp="); cwhex(c->Esp);
    cw("\r\nfpu cw="); cwhex(c->FloatSave.ControlWord); cw(" sw="); cwhex(c->FloatSave.StatusWord);
    {
        /* SEH chain of this thread */
        DWORD *rec;
        int k;
        __asm__ volatile ("movl %%fs:0, %0" : "=r" (rec));
        cw("\r\nseh:");
        for (k = 0; k < 12 && rec && (DWORD)rec != 0xffffffff; k++) {
            if (IsBadReadPtr(rec, 8)) { cw(" bad"); break; }
            cw(" ["); cwhex((DWORD)rec); cw("]="); cwaddr(rec[1]);
            rec = (DWORD *)rec[0];
        }
    }
    cw("\r\nstack:\r\n");
    sp = c->Esp;
    top = sp + 0x10000;
    if (VirtualQuery((LPCVOID)sp, &m, sizeof m))
        top = (DWORD)m.BaseAddress + m.RegionSize;
    if (top > sp + 0x10000) top = sp + 0x10000;
    for (i = sp; i + 4 <= top; i += 4) {
        if (IsBadReadPtr((void *)i, 4)) break;
        v = *(DWORD *)i;
        if (v > 0x10000 && mod_of(v)) {
            cw("  esp+"); cwhex(i - sp); cw(" "); cwaddr(v); cw("\r\n");
        }
    }
    /* frame-pointer chain: the real call stack when code keeps EBP frames */
    cw("frames:\r\n");
    {
        DWORD bp = c->Ebp, n;
        for (n = 0; n < 48; n++) {
            if (bp < sp || bp >= top || (bp & 3) || IsBadReadPtr((void *)bp, 8))
                break;
            cw("  esp+frame "); cwaddr(((DWORD *)bp)[1]); cw("\r\n");
            if (((DWORD *)bp)[0] <= bp)
                break;
            bp = ((DWORD *)bp)[0];
        }
    }
    /* raw words around the stack pointer (a smashed return address shows here) */
    cw("raw:\r\n");
    for (i = sp - 0x40; i < sp + 0x40; i += 16) {
        int k;
        cw("  "); cwhex(i); cw(":");
        for (k = 0; k < 16; k += 4) {
            cw(" ");
            if (IsBadReadPtr((void *)(i + k), 4)) cw("????????"); else cwhex(*(DWORD *)(i + k));
        }
        cw("\r\n");
    }
    /* printable strings near the top of the stack (abort messages etc.) */
    cw("strings:\r\n");
    {
        char run[128];
        int rn = 0;
        for (i = sp; i < sp + 0x800 && i < top; i++) {
            char ch;
            if (IsBadReadPtr((void *)i, 1)) break;
            ch = *(char *)i;
            if (ch >= 32 && ch < 127 && rn < 120) {
                run[rn++] = ch;
            } else {
                if (rn >= 6) { run[rn] = 0; cw("  "); cw(run); cw("\r\n"); }
                rn = 0;
            }
        }
    }
    CloseHandle(g_crash_h);
    return EXCEPTION_CONTINUE_SEARCH;
}


/* ---- sampler (same systems as the crash log, W9XCOMPAT_SAMPLE=1): every 20 s, append the main
   thread's EIP and the module addresses on its stack to C:\w9xsample.txt.
   For finding where a hung or slow process is. ---- */
static HANDLE g_main_thread;

static DWORD WINAPI w9x_sampler(LPVOID unused)
{
    W9X_CF cf = (W9X_CF)w9x_real("kernel32.dll", "CreateFileA");
    (void)unused;
    g_crash_wf = (W9X_WF)w9x_real("kernel32.dll", "WriteFile");
    for (;;) {
        CONTEXT c;
        DWORD i, n, sp, v;
        Sleep(20000);
        if (SuspendThread(g_main_thread) == (DWORD)-1)
            return 0;
        c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
        if (GetThreadContext(g_main_thread, &c)) {
            HANDLE h = cf("C:\\w9xsample.txt", GENERIC_WRITE, FILE_SHARE_READ, 0, OPEN_ALWAYS, 0, 0);
            if (h != INVALID_HANDLE_VALUE) {
                SetFilePointer(h, 0, 0, FILE_END);
                g_crash_h = h;
                cw("==== sample pid "); cwhex(GetCurrentProcessId()); cw(" t="); cwhex(GetTickCount());
                cw("\r\nat "); cwaddr(c.Eip); cw("\r\n");
                sp = c.Esp;
                for (i = 0, n = 0; i < 0x4000 && n < 24; i += 4) {
                    if (IsBadReadPtr((void *)(sp + i), 4)) break;
                    v = *(DWORD *)(sp + i);
                    if (v > 0x10000 && mod_of(v)) {
                        cw("  esp+"); cwhex(i); cw(" "); cwaddr(v); cw("\r\n");
                        n++;
                    }
                }
                CloseHandle(h);
            }
        }
        ResumeThread(g_main_thread);
    }
}

static void w9x_start_sampler(void)
{
    char v[4];
    DWORD tid;
    if (!GetEnvironmentVariableA("W9XCOMPAT_SAMPLE", v, sizeof v))
        return;
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(),
                         &g_main_thread, 0, FALSE, DUPLICATE_SAME_ACCESS))
        return;
    {
        typedef HANDLE (WINAPI *CT)(LPSECURITY_ATTRIBUTES, SIZE_T, LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD);
        CT ct = (CT)w9x_real("kernel32.dll", "CreateThread");
        if (ct) CloseHandle(ct(0, 0, w9x_sampler, 0, 0, &tid));
    }
}


/* W9XCOMPAT_STDIO=<file>: send msvcrt's stdout and stderr to a file, so
   Mozilla's printf_stderr / MOZ_LOG / dump() output is visible from a GUI
   process. Done through GetProcAddress (this may be a kernel32-only
   library). */
static void w9x_redirect_stdio(void)
{
    /* Put the file at descriptors 1 and 2: GUI processes start with them
       closed, and Mozilla's printf_stderr writes to _fdopen(_dup(2)). */
    typedef int (__cdecl *OPEN)(const char *, int, ...);
    typedef int (__cdecl *DUP2)(int, int);
    typedef int (__cdecl *CLOSE)(int);
    typedef int (__cdecl *SETVBUF)(void *, char *, int, size_t);
    char path[MAX_PATH];
    HMODULE crt;
    OPEN op;
    DUP2 d2;
    CLOSE cl;
    SETVBUF svb;
    char *iob;
    int fd;
    if (!GetEnvironmentVariableA("W9XCOMPAT_STDIO", path, sizeof path))
        return;
    crt = GetModuleHandleA("msvcrt.dll");
    if (!crt) return;
    op = (OPEN)GetProcAddress(crt, "_open");
    d2 = (DUP2)GetProcAddress(crt, "_dup2");
    cl = (CLOSE)GetProcAddress(crt, "_close");
    svb = (SETVBUF)GetProcAddress(crt, "setvbuf");
    iob = (char *)GetProcAddress(crt, "_iob");      /* FILE _iob[]: 32 bytes each */
    if (!op || !d2 || !cl) return;
    fd = op(path, 0x0001 | 0x0008 | 0x0100 | 0x8000 /* WRONLY|APPEND|CREAT|BINARY */, 0x0180);
    if (fd < 0) return;
    d2(fd, 1);
    d2(fd, 2);
    if (fd > 2) cl(fd);
    {
        typedef int (__cdecl *WRITE)(int, const void *, unsigned);
        WRITE wr = (WRITE)GetProcAddress(crt, "_write");
        if (wr) wr(2, "[w9xcompat] stderr redirected\r\n", 32);
    }
    /* The stdout/stderr FILEs of a GUI process aren't bound to 1/2: reopen. */
    {
        typedef void *(__cdecl *FREOPEN)(const char *, const char *, void *);
        FREOPEN fre = (FREOPEN)GetProcAddress(crt, "freopen");
        if (fre && iob) {
            fre(path, "a", iob + 32 * 1);
            fre(path, "a", iob + 32 * 2);
        }
    }
    if (svb && iob) {
        svb(iob + 32 * 1, 0, 4 /* _IONBF */, 0);
        svb(iob + 32 * 2, 0, 4, 0);
    }
}

static void w9x_install_crash_log(void)
{
    /* One filter per process: the variable holds the owning process id, so
       a child process (which inherits the environment) installs its own. */
    char v[16], me[16];
    DWORD pid = GetCurrentProcessId();
    int i;
    for (i = 0; i < 8; i++) me[i] = "0123456789abcdef"[(pid >> (28 - 4 * i)) & 15];
    me[8] = 0;
    if (GetEnvironmentVariableA("W9XCOMPAT_CRASHLOG", v, sizeof v) && !lstrcmpA(v, me))
        return;                     /* another library's copy already did it */
    SetEnvironmentVariableA("W9XCOMPAT_CRASHLOG", me);
    SetUnhandledExceptionFilter(w9x_crash_filter);
    w9x_redirect_stdio();
    w9x_start_sampler();
}

/* unicows.dll calls the A version of a function. Windows 95 lacks some of those,
   and then the W version only fails; our fallback is better. */
static int w9x_ansi_missing(const struct w9x_api *a)
{
    char b[64];
    int n;
    if (HIBYTE(LOWORD(GetVersion())) >= 10)
        return 0;
    for (n = 0; a->name[n] && n < 63; n++) b[n] = a->name[n];
    if (!n || b[n - 1] != 'W')
        return 0;
    b[n - 1] = 'A';
    b[n] = 0;
    return !w9x_real(a->dll, b);
}

static void *w9x_resolve_one(const struct w9x_api *a)
{
    void *p = 0;
    const char *how = "real";
    int tier = w9x_ostier(), nine = tier == 0;
    static int crash_init;
    if (tier < 5 && !crash_init) {
        crash_init = 1;
        w9x_install_crash_log();
    }

    if (nine && a->mode == 'u') {
        if (!a->fallback || !w9x_ansi_missing(a))
            p = (void *)from_unicows(a->name);
        how = "unicows";
        if (!p && a->fallback) { p = a->fallback; how = "fallback"; }
    } else if (nine && a->mode == 'F') {
        if (a->fallback) { p = a->fallback; how = "fallback"; }
    } else if (!nine && tier <= a->nt_max) {
        p = a->fallback;            /* gen.py makes sure there is one */
        how = "fallback";
    } else {
        p = (void *)w9x_real(a->dll, a->name);
        if (!p && a->fallback) { p = a->fallback; how = "fallback"; }
    }
    if (!p) {
        p = a->fail;
        how = "STUB";
    }
    if (tier < 5 && how[0] != 'r')
        w9x_log(how, a->name);
    *a->slot = p;
    return p;
}
