/* ole32 functions that need DCOM (Windows 95 and NT 3.51 have only OLE). */
#include "w9xutil.h"
#include <objbase.h>
#include <propidl.h>

/* Without DCOM every thread is an apartment of its own. */
HRESULT WINAPI w9x_CoInitializeEx(LPVOID reserved, DWORD model)
{
    (void)model;
    return CoInitialize(reserved);
}

HRESULT WINAPI w9x_PropVariantClear(PROPVARIANT *v)
{
    typedef HRESULT (WINAPI *VC)(VARIANTARG *);
    VC vc;
    if (!v)
        return S_OK;
    switch (v->vt) {
    case VT_LPSTR: case VT_LPWSTR: case VT_CLSID:
        CoTaskMemFree(v->pwszVal);
        break;
    case VT_BLOB: case VT_BLOB_OBJECT:
        CoTaskMemFree(v->blob.pBlobData);
        break;
    case VT_BSTR: case VT_DISPATCH: case VT_UNKNOWN:
        vc = (VC)w9xu_real("oleaut32.dll", "VariantClear");
        if (vc) vc((VARIANTARG *)v);
        break;
    default:
        if (v->vt & (VT_VECTOR | VT_ARRAY | VT_BYREF))
            return STG_E_INVALIDPARAMETER;      /* leak rather than guess */
    }
    ZeroMemory(v, sizeof *v);
    return S_OK;
}
