/* Entry point for our DLLs (the compiler wrappers pass -e _w9x_DllEntry@12).

   Windows 95 refuses to load a DLL with a TLS directory at run time (error
   1114). MinGW puts one into every DLL, though not for thread-local variables,
   which GCC emulates: only to have functions called when threads end.
   tools/notls.py removes the directory from the finished DLLs, and this calls
   the functions instead. While the directory is there, Windows does it. */
#include <windows.h>

extern const IMAGE_TLS_DIRECTORY32 _tls_used;
BOOL WINAPI DllMainCRTStartup(HINSTANCE, DWORD, LPVOID);

/* Never export it (MinGW exports everything when nothing is marked): a DLL
   linked to ours would import this one and run the wrong DLL's startup code. */
__asm__(".section .drectve,\"yn\"\n\t.ascii \" -exclude-symbols:w9x_DllEntry@12\"\n\t.text");

/* notls.py looks for this */
static const char mark[] __attribute__((used)) = "w9x_DllEntry handles TLS callbacks";

BOOL WINAPI w9x_DllEntry(HINSTANCE inst, DWORD why, LPVOID reserved)
{
    const IMAGE_NT_HEADERS32 *nt = (const IMAGE_NT_HEADERS32 *)
        ((const char *)inst + ((const IMAGE_DOS_HEADER *)inst)->e_lfanew);
    if (!nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS].VirtualAddress) {
        PIMAGE_TLS_CALLBACK *f = (PIMAGE_TLS_CALLBACK *)_tls_used.AddressOfCallBacks;
        for (; f && *f; f++)
            (*f)(inst, why, reserved);
    }
    return DllMainCRTStartup(inst, why, reserved);
}
