/* Miscellaneous kernel32 fallbacks for Windows 9x. */
#include "w9xutil.h"

PVOID WINAPI w9x_EncodePointer(PVOID p) { return p; }
PVOID WINAPI w9x_DecodePointer(PVOID p) { return p; }

/* VerSetConditionMask packs a 3-bit condition per type bit into a 64-bit mask. */
ULONGLONG WINAPI w9x_VerSetConditionMask(ULONGLONG mask, DWORD type, BYTE cond)
{
    int i;
    for (i = 0; i < 8; i++)
        if (type & (1u << i))
            mask |= (ULONGLONG)(cond & 7) << (i * 3);
    return mask;
}

static int cmp_ok(DWORD have, DWORD want, BYTE cond)
{
    switch (cond) {
    case VER_EQUAL:         return have == want;
    case VER_GREATER:       return have > want;
    case VER_GREATER_EQUAL: return have >= want;
    case VER_LESS:          return have < want;
    case VER_LESS_EQUAL:    return have <= want;
    }
    return 0;
}

/* Service pack number: "Service Pack 6" on NT; 9x has only a letter, so 0. */
static DWORD sp_of(const OSVERSIONINFOA *v)
{
    const char *s = v->szCSDVersion;
    DWORD n = 0;
    if (v->dwPlatformId != VER_PLATFORM_WIN32_NT)
        return 0;
    while (*s && (*s < '0' || *s > '9')) s++;
    while (*s >= '0' && *s <= '9') n = n * 10 + (*s++ - '0');
    return n;
}

static BYTE cond_of(ULONGLONG mask, DWORD bit)
{
    int i;
    for (i = 0; i < 8; i++)
        if (bit == (1u << i))
            return (BYTE)((mask >> (i * 3)) & 7);
    return 0;
}

/* Compare the running OS against the requested fields. Major/minor/SP are
   compared as one version number, like the real API. */
static BOOL verify(DWORD wantMaj, DWORD wantMin, WORD wantSPMaj, WORD wantSPMin,
                   DWORD wantPlat, DWORD wantBuild, BYTE wantType, DWORD type, ULONGLONG mask)
{
    OSVERSIONINFOA v;
    DWORD have, want;
    BYTE c;
    v.dwOSVersionInfoSize = sizeof v;
    if (!GetVersionExA(&v))
        return FALSE;
    if (type & (VER_MAJORVERSION | VER_MINORVERSION | VER_SERVICEPACKMAJOR | VER_SERVICEPACKMINOR)) {
        have = (v.dwMajorVersion << 24) | (v.dwMinorVersion << 16);
        if (type & (VER_SERVICEPACKMAJOR | VER_SERVICEPACKMINOR))
            have |= sp_of(&v) << 8;
        want = 0;
        c = 0;
        if (type & VER_MAJORVERSION) { want |= wantMaj << 24; c = cond_of(mask, VER_MAJORVERSION); }
        if (type & VER_MINORVERSION) { want |= wantMin << 16; if (!c) c = cond_of(mask, VER_MINORVERSION); }
        if (type & VER_SERVICEPACKMAJOR) { want |= (DWORD)wantSPMaj << 8; if (!c) c = cond_of(mask, VER_SERVICEPACKMAJOR); }
        if (type & VER_SERVICEPACKMINOR) { want |= wantSPMin; if (!c) c = cond_of(mask, VER_SERVICEPACKMINOR); }
        if (!(type & VER_MINORVERSION)) have &= ~0x00FF0000u, want &= ~0x00FF0000u;
        if (!cmp_ok(have, want, c)) goto mismatch;
    }
    if ((type & VER_PLATFORMID) && !cmp_ok(v.dwPlatformId, wantPlat, cond_of(mask, VER_PLATFORMID)))
        goto mismatch;
    if ((type & VER_BUILDNUMBER) && !cmp_ok(v.dwBuildNumber & 0xFFFF, wantBuild, cond_of(mask, VER_BUILDNUMBER)))
        goto mismatch;
    if ((type & VER_PRODUCT_TYPE) && !cmp_ok(VER_NT_WORKSTATION, wantType, cond_of(mask, VER_PRODUCT_TYPE)))
        goto mismatch;
    return TRUE;
mismatch:
    SetLastError(ERROR_OLD_WIN_VERSION);
    return FALSE;
}

BOOL WINAPI w9x_VerifyVersionInfoW(LPOSVERSIONINFOEXW vi, DWORD type, DWORDLONG mask)
{
    return verify(vi->dwMajorVersion, vi->dwMinorVersion, vi->wServicePackMajor,
                  vi->wServicePackMinor, vi->dwPlatformId, vi->dwBuildNumber,
                  vi->wProductType, type, mask);
}

BOOL WINAPI w9x_VerifyVersionInfoA(LPOSVERSIONINFOEXA vi, DWORD type, DWORDLONG mask)
{
    return verify(vi->dwMajorVersion, vi->dwMinorVersion, vi->wServicePackMajor,
                  vi->wServicePackMinor, vi->dwPlatformId, vi->dwBuildNumber,
                  vi->wProductType, type, mask);
}

BOOL WINAPI w9x_IsWow64Process(HANDLE h, PBOOL wow)
{
    (void)h;
    if (wow) *wow = FALSE;
    return TRUE;
}

/* No DLL search path changes on 9x; succeed so callers carry on. */
BOOL WINAPI w9x_SetDllDirectoryW(LPCWSTR dir)
{
    (void)dir;
    return TRUE;
}

/* The volume of a path on 9x is its drive root (no mount points). */
BOOL WINAPI w9x_GetVolumePathNameW(LPCWSTR path, LPWSTR out, DWORD len)
{
    if (!path || !out || len < 4) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    if (path[0] && path[1] == L':') {
        out[0] = path[0]; out[1] = L':'; out[2] = L'\\'; out[3] = 0;
        return TRUE;
    }
    if (path[0] == L'\\' && path[1] == L'\\') {   /* \\server\share\ */
        DWORD i = 2, n = 0;
        while (path[i] && n < 2 && i < len - 2) {
            if (path[i] == L'\\') n++;
            if (n < 2) out[i] = path[i];
            i++;
        }
        out[0] = out[1] = L'\\';
        if (n < 2) out[i++] = L'\\';
        else out[i - 1] = L'\\';
        out[i] = 0;
        return TRUE;
    }
    {
        WCHAR cur[MAX_PATH];
        char a[MAX_PATH];
        if (!GetCurrentDirectoryA(MAX_PATH, a) || !MultiByteToWideChar(CP_ACP, 0, a, -1, cur, MAX_PATH))
            return FALSE;
        out[0] = cur[0]; out[1] = L':'; out[2] = L'\\'; out[3] = 0;
        return TRUE;
    }
}
