#!/usr/bin/env python3
"""List imports in PE files that Windows Me can't satisfy.

  me_imports.py [--summary] [--98se | --95 | --nt4 | --nt351] file_or_dir ...

--98se checks against Windows 98 Second Edition's DLLs (98se-exports.json)
instead of Windows Me's; --nt4 against a plain Windows NT 4.0 SP6a install
without Internet Explorer 4 or later (nt4-exports.json); --95 against Windows 95
OSR 2 (95b-exports.json) and --nt351 against NT 3.51 (nt351-exports.json).
msvcrt.dll is not part of Windows 95: its list is the one from the OSR 2 CD.

For every DLL/EXE, reports:
  MISSING  dll!func   export doesn't exist in the Me system DLL
  NODLL    dll        DLL isn't part of Windows Me (or isn't in our list)
  WSTUB    dll!funcW  Unicode API that exists on Me only as a failing stub
                      (needs unicows / the compat layer); not used for NT
DLLs that ship next to the program (found in the scanned dirs) are skipped.
"""
import json, os, sys, collections
import pefile

HERE = os.path.dirname(os.path.abspath(__file__))
TARGETS = {'--98se': '98se', '--95': '95b', '--nt4': 'nt4', '--nt351': 'nt351'}
TARGET = next((v for k, v in TARGETS.items() if k in sys.argv), 'me')
NT = TARGET.startswith('nt')
EXPORTS = json.load(open(os.path.join(HERE, TARGET + '-exports.json')))
EXPORTS = {k: set(v) for k, v in EXPORTS.items()}

# Unicode APIs that really work on Win9x (implemented, not stubs).
REAL_W = set('''
EnumResourceLanguagesW EnumResourceNamesW EnumResourceTypesW ExtTextOutW
FindResourceExW FindResourceW GetCharWidthW GetCommandLineW
GetTextExtentExPointW GetTextExtentPoint32W GetTextExtentPointW
lstrlenW MessageBoxExW MessageBoxW MultiByteToWideChar TextOutW
WideCharToMultiByte
'''.split())  # the Unicode APIs Microsoft documents as implemented on 9x

SYS = set(EXPORTS)
# Present on Me but outside our extracted list; treat as fine
SYS |= {'unicows.dll'}


def scan(path, local):
    pe = pefile.PE(path, fast_load=True)
    pe.parse_data_directories(directories=[
        pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_IMPORT'],
        pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT']])
    out = []
    for attr, kind in (('DIRECTORY_ENTRY_IMPORT', ''), ('DIRECTORY_ENTRY_DELAY_IMPORT', 'delay ')):
        for e in getattr(pe, attr, []):
            dll = e.dll.decode().lower()
            if dll in local:
                continue
            if dll not in EXPORTS:
                if dll.startswith('api-ms-') or dll not in SYS:
                    out.append((kind + 'NODLL', dll, ''))
                continue
            for imp in e.imports:
                if imp.name is None:
                    continue
                n = imp.name.decode()
                if n not in EXPORTS[dll]:
                    out.append((kind + 'MISSING', dll, n))
                elif not NT and n.endswith('W') and n not in REAL_W and dll in (
                        'kernel32.dll', 'user32.dll', 'gdi32.dll', 'advapi32.dll',
                        'shell32.dll', 'comdlg32.dll', 'winspool.drv', 'winmm.dll',
                        'version.dll', 'mpr.dll', 'secur32.dll', 'rasapi32.dll',
                        'oledlg.dll', 'msvfw32.dll', 'avicap32.dll', 'sensapi.dll'):
                    out.append((kind + 'WSTUB', dll, n))
    return out


def main():
    args = sys.argv[1:]
    summary = '--summary' in args
    args = [a for a in args if a != '--summary' and a not in TARGETS]
    files = []
    for a in args:
        if os.path.isdir(a):
            for r, _, fs in os.walk(a):
                files += [os.path.join(r, f) for f in fs if f.lower().endswith(('.dll', '.exe'))]
        else:
            files.append(a)
    local = {os.path.basename(f).lower() for f in files}
    agg = collections.Counter()
    for f in sorted(files):
        try:
            res = scan(f, local)
        except pefile.PEFormatError:
            continue
        if not res:
            continue
        if not summary:
            print('== %s' % f)
            for k, d, n in res:
                print('  %-14s %s%s' % (k, d, ('!' + n) if n else ''))
        for k, d, n in res:
            agg[(k, d, n)] += 1
    if summary:
        for (k, d, n), c in sorted(agg.items()):
            print('%-14s %s%s  (%d)' % (k, d, ('!' + n) if n else '', c))


if __name__ == '__main__':
    main()
