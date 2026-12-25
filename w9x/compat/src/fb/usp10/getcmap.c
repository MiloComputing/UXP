/* ScriptGetCMap for systems without Uniscribe. Gecko uses it to ask whether a
   bitmap font has a character. The other Script* functions stay failing stubs.
   The script cache is left empty, so there is never anything to free. */
#include "w9xutil.h"
#include <usp10.h>
#include "../gdi32/cmap.h"

HRESULT WINAPI w9x_ScriptGetCMap(HDC hdc, SCRIPT_CACHE *sc, const WCHAR *s, int n, DWORD flags, WORD *out)
{
    int miss = 0;
    (void)sc; (void)flags;
    if (!s || !out || n <= 0)
        return E_INVALIDARG;
    if (!hdc)
        return E_PENDING;       /* "call again with a DC" */
    if (!w9xf_glyphs(hdc, s, n, out, 0, &miss))
        return E_HANDLE;
    return miss ? S_FALSE : S_OK;
}
