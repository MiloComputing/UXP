#!/usr/bin/env python3
"""Remove the TLS directory from DLLs, so that Windows 95 can load them.

  notls.py file_or_dir ...

Only touches DLLs whose entry point is w9x_DllEntry (compat/src/fb/kernel32/
dllentry.c), which then calls the TLS callbacks itself. Such DLLs must not have
real thread-local data; GCC's is emulated, so the .tls section is a stub.
"""
import os, sys
import pefile

# text that dllentry.c puts into the DLL
MARK = b'w9x_DllEntry handles TLS callbacks'


def fix(path):
    pe = pefile.PE(path, fast_load=True)
    if not pe.is_dll():
        return
    d = pe.OPTIONAL_HEADER.DATA_DIRECTORY[9]
    if not d.VirtualAddress:
        return
    name = os.path.basename(path)
    if MARK not in pe.__data__[:]:
        print('%s: other entry point, left alone: Windows 95 cannot load it' % name, file=sys.stderr)
        return
    pe.parse_data_directories([9])
    t = pe.DIRECTORY_ENTRY_TLS.struct
    if t.EndAddressOfRawData - t.StartAddressOfRawData + t.SizeOfZeroFill > 8:
        sys.exit('%s: has thread-local data' % name)
    d.VirtualAddress = d.Size = 0
    pe.OPTIONAL_HEADER.CheckSum = pe.generate_checksum()
    data = pe.write()
    pe.close()
    open(path, 'wb').write(data)
    print('%s: TLS directory removed' % name)


for a in sys.argv[1:]:
    if os.path.isdir(a):
        for r, _, fs in os.walk(a):
            for f in sorted(fs):
                if f.lower().endswith('.dll'):
                    fix(os.path.join(r, f))
    else:
        fix(a)
