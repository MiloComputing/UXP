/* w9xcompat: lazy API binding with Windows 9x fallbacks. */
#ifndef W9XCOMPAT_H
#define W9XCOMPAT_H
#include <windows.h>

struct w9x_api {
    const char *dll;
    const char *name;
    char mode;          /* 'u' unicows, 'f' fallback if missing, 'F' fallback on 9x, 's' stub */
    char nt_max;        /* our fallback also on NT up to this major version, even if
                           the export exists; 0 = only where it is missing */
    void **slot;        /* import pointer to patch */
    void *fallback;     /* our implementation, or 0 */
    void *fail;         /* returns 0 with ERROR_CALL_NOT_IMPLEMENTED */
};
#endif
