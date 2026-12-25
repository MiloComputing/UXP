/* RtlGenRandom (advapi32!SystemFunction036) for systems before Windows XP: from
   CryptoAPI, or without that (NT 3.51, Windows 95 before OSR 2) from our own
   generator. */
#include "w9xutil.h"
#include <wincrypt.h>
#include "sha256.h"

/* --- without CryptoAPI ---
   The seed is a hash of the processor's cycle counter, read many times around
   work whose length depends on interrupts, the caches, the disk and the other
   programs, together with state that differs between computers and runs. Output
   is SHA-256(key, counter); the key is replaced after every request, so earlier
   output can't be worked out from memory. */
static unsigned char key[32];
static ULONG counter;
static volatile LONG lock;
static int seeded;

static inline ULONGLONG cycles(void)
{
    ULONG lo, hi;
    __asm__ volatile ("rdtsc" : "=a" (lo), "=d" (hi));
    return ((ULONGLONG)hi << 32) | lo;
}

static void add(struct sha256 *s, const void *p, ULONG n)
{
    ULONGLONG t = cycles();
    sha256_add(s, p, n);
    sha256_add(s, &t, sizeof t);
}

/* Time one round of memory work. */
static void jitter_round(struct sha256 *s, int i)
{
    static volatile unsigned char mem[65536];
    static ULONG at;
    ULONGLONG t = cycles();
    int k;
    at ^= (ULONG)t;
    for (k = 0; k < 64; k++) {
        at = at * 1664525 + 1013904223;
        mem[(at >> 12) & 65535] += (unsigned char)k;
    }
    if (!(i & 15))              /* let the scheduler and interrupts in */
        Sleep((i & 63) ? 0 : 1);
    t = cycles();
    sha256_add(s, &t, sizeof t);
}

static void jitter(struct sha256 *s, int n)
{
    int i;
    for (i = 0; i < n; i++)
        jitter_round(s, i);
}

static void gather(struct sha256 *s)
{
    typedef BOOL (WINAPI *GCP)(LPPOINT);
    typedef HWND (WINAPI *GW)(void);
    GCP gcp = (GCP)w9xu_real("user32.dll", "GetCursorPos");
    GW gfw = (GW)w9xu_real("user32.dll", "GetForegroundWindow");
    struct { DWORD a[12]; } v;
    FILETIME ft, f2, f3, f4;
    MEMORYSTATUS ms;
    SYSTEM_INFO si;
    LARGE_INTEGER q;
    WIN32_FIND_DATAA fd;
    char path[MAX_PATH + 8], buf[4096];
    DWORD n, i;
    HANDLE h;
    POINT pt;

    ZeroMemory(&v, sizeof v);
    GetSystemTimeAsFileTime(&ft); add(s, &ft, sizeof ft);
    QueryPerformanceCounter(&q); add(s, &q, sizeof q);
    ms.dwLength = sizeof ms; GlobalMemoryStatus(&ms); add(s, &ms, sizeof ms);
    GetSystemInfo(&si); add(s, &si, sizeof si);
    if (GetProcessTimes(GetCurrentProcess(), &ft, &f2, &f3, &f4)) {
        add(s, &ft, sizeof ft); add(s, &f3, sizeof f3); add(s, &f4, sizeof f4);
    }
    v.a[0] = GetTickCount(); v.a[1] = GetCurrentProcessId(); v.a[2] = GetCurrentThreadId();
    v.a[3] = (DWORD)&v; v.a[4] = (DWORD)GetProcessHeap();
    if (gfw) v.a[5] = (DWORD)gfw();
    if (gcp && gcp(&pt)) { v.a[6] = pt.x; v.a[7] = pt.y; }
    if (GetWindowsDirectoryA(path, MAX_PATH)) {
        path[3] = 0;
        GetVolumeInformationA(path, 0, 0, &v.a[8], 0, 0, 0, 0);
        GetDiskFreeSpaceA(path, &v.a[9], &v.a[9], &v.a[10], &v.a[11]);
    }
    add(s, &v, sizeof v);
    n = sizeof buf;
    if (GetComputerNameA(buf, &n)) add(s, buf, n);
    jitter(s, 1024);
    /* names, times and sizes of temporary files, and how long reading takes */
    n = GetTempPathA(MAX_PATH, path);
    if (n && n < MAX_PATH - 4) {
        path[n] = '*'; path[n + 1] = '.'; path[n + 2] = '*'; path[n + 3] = 0;
        h = FindFirstFileA(path, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            i = 0;
            do add(s, &fd, sizeof fd); while (++i < 200 && FindNextFileA(h, &fd));
            FindClose(h);
        }
    }
    jitter(s, 1024);
}

static void own_random(unsigned char *p, ULONG len)
{
    struct sha256 s;
    unsigned char out[32];
    ULONGLONG t;
    ULONG i, n;
    while (InterlockedExchange((LONG *)&lock, 1))
        Sleep(1);
    sha256_init(&s);
    if (!seeded) {
        gather(&s);
        seeded = 1;
        w9xu_logf("random", "no CryptoAPI, own generator", 0);
    }
    t = cycles();
    sha256_add(&s, key, sizeof key);
    sha256_add(&s, &t, sizeof t);
    sha256_end(&s, key);
    while (len) {
        counter++;
        sha256_init(&s);
        sha256_add(&s, "out", 3);
        sha256_add(&s, key, sizeof key);
        sha256_add(&s, &counter, sizeof counter);
        sha256_end(&s, out);
        n = len < sizeof out ? len : sizeof out;
        for (i = 0; i < n; i++) p[i] = out[i];
        p += n; len -= n;
    }
    sha256_init(&s);
    sha256_add(&s, "key", 3);
    sha256_add(&s, key, sizeof key);
    sha256_end(&s, key);
    SecureZeroMemory(out, sizeof out);
    SecureZeroMemory(&s, sizeof s);
    InterlockedExchange((LONG *)&lock, 0);
}

/* --- CryptoAPI, for random numbers only ---
   Before Windows 98 and NT 4 it is missing or may refuse to work. Callers that
   only want random numbers (no key container, CRYPT_VERIFYCONTEXT) get this
   provider then; it can do nothing else. Bookmarks need it for their ids. */
static DWORD own_prov[16];
#define OWN_PROV ((HCRYPTPROV)own_prov)

typedef BOOL (WINAPI *ACQUIRE)(HCRYPTPROV *, LPCSTR, LPCSTR, DWORD, DWORD);
typedef BOOL (WINAPI *GENRANDOM)(HCRYPTPROV, DWORD, BYTE *);
typedef BOOL (WINAPI *RELEASE)(HCRYPTPROV, DWORD);

/* Older CryptoAPI doesn't know CRYPT_SILENT and fails: retry without it. */
static BOOL real_acquire(HCRYPTPROV *prov, LPCSTR cont, LPCSTR name, DWORD type, DWORD flags)
{
    ACQUIRE f = (ACQUIRE)w9xu_real("advapi32.dll", "CryptAcquireContextA");
    if (!f) {
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return FALSE;
    }
    return f(prov, cont, name, type, flags) ||
           ((flags & CRYPT_SILENT) && f(prov, cont, name, type, flags & ~CRYPT_SILENT));
}

BOOL WINAPI w9x_CryptAcquireContextA(HCRYPTPROV *prov, LPCSTR cont, LPCSTR name,
                                     DWORD type, DWORD flags)
{
    DWORD e;
    if (real_acquire(prov, cont, name, type, flags))
        return TRUE;
    e = GetLastError();
    if (prov && !cont && type == PROV_RSA_FULL && (flags & CRYPT_VERIFYCONTEXT)) {
        *prov = OWN_PROV;
        return TRUE;
    }
    w9xu_logf("CryptAcquireContext-failed", cont ? cont : "", e);
    SetLastError(e);
    return FALSE;
}

BOOL WINAPI w9x_CryptAcquireContextW(HCRYPTPROV *prov, LPCWSTR cont, LPCWSTR provname,
                                     DWORD type, DWORD flags)
{
    char c[MAX_PATH], p[MAX_PATH];
    LPCSTR ca = 0, pa = 0;
    if (cont) {
        WideCharToMultiByte(CP_ACP, 0, cont, -1, c, sizeof c, 0, 0);
        ca = c;
    }
    if (provname) {
        WideCharToMultiByte(CP_ACP, 0, provname, -1, p, sizeof p, 0, 0);
        pa = p;
    }
    return w9x_CryptAcquireContextA(prov, ca, pa, type, flags);
}

BOOL WINAPI w9x_CryptGenRandom(HCRYPTPROV prov, DWORD len, BYTE *buf)
{
    GENRANDOM f;
    if (prov == OWN_PROV) {
        own_random(buf, len);
        return TRUE;
    }
    f = (GENRANDOM)w9xu_real("advapi32.dll", "CryptGenRandom");
    return f && f(prov, len, buf);
}

BOOL WINAPI w9x_CryptReleaseContext(HCRYPTPROV prov, DWORD flags)
{
    RELEASE f;
    if (prov == OWN_PROV)
        return TRUE;
    f = (RELEASE)w9xu_real("advapi32.dll", "CryptReleaseContext");
    return f && f(prov, flags);
}

BOOLEAN WINAPI w9x_SystemFunction036(PVOID buf, ULONG len)
{
    static HCRYPTPROV prov;
    HCRYPTPROV h;
    if (!prov)
        prov = real_acquire(&h, 0, 0, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT | CRYPT_SILENT) ? h : OWN_PROV;
    if (!w9x_CryptGenRandom(prov, len, (BYTE *)buf))
        own_random((unsigned char *)buf, len);
    return TRUE;
}
