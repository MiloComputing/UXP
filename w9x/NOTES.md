# Notes on Windows 95, NT 3.51 and NT 4.0

How these systems differ from Windows 98, Me and 2000, how to test on them, and
what is still open. Tested with Windows 95 OSR 2, NT 3.51 SP5 and NT 4.0 SP6a in
QEMU, never on real old hardware.

## Rules for changes

- `GetVersion() & 0x80000000` means 9x. `LOBYTE(GetVersion()) < 5` means 9x or NT
  before Windows 2000.
- Every run-time check for SSE must also ask `MozOSSavesSSE()`
  (`mfbt/OSSavesSSE.h`). 95 and NT before 5.0 don't save the SSE registers when they
  switch threads. MMX is fine.
- Build with `-march=pentium2`. With `pentium3` the compiler puts SSE instructions
  everywhere, and they crash on NT 4. After changing `-march`, clobber: `js/src` and
  NSS keep their old objects otherwise.
- Setup may use `SetShellVarContext all` only on NT. With user profiles off, the
  default, Windows 98 leaves the All Users folder out of the Start menu.
- After merging from upstream, look for new `cpuid` checks, `HWND_MESSAGE` windows and
  `Local\` or `Global\` object names, and run the import checks below.

## What the systems lack

### NT 4.0 and older

| Area | Difference | Handled in |
|---|---|---|
| DLLs | Without IE 4: no `shlwapi`, `usp10`, `msimg32` or `wininet`. Everything from them must be bound on first call | `compat/apis.txt` |
| Startup | Object names with `Local\` are refused | `nsNativeAppSupportWin.cpp` |
| Windows | No message-only windows; startup hung without a replacement | `message_pump_win.cc`, `WindowsMessageLoop.cpp` |
| Windows | No layered windows: see-through ones are drawn opaque | `nsWindow.cpp` |
| File dialogs | The Windows 2000 size of `OPENFILENAME` is refused | `nsFilePicker.cpp` |
| Text | Without `usp10.dll` we read the font's character table. No line breaks inside words of Thai and similar scripts | `gdi32/cmap.c` |
| Text | Glyphs of symbol fonts are numbered by character code; bitmap fonts claim characters they lack | `gdi32/cmap.c` |
| Random numbers | CryptoAPI refuses `CRYPT_SILENT`, as on 9x | `advapi32/random.c` |
| Default browser | No per-user classes, so it needs an administrator | `nsWindowsShellService.cpp` |
| Version check | `VerifyVersionInfo` of SP6a says NT 4 is not at least 4.0 | `apis.txt` (`f4`) |

Names such as `gdi32/cmap.c` are below `compat/src/fb/`. NT 4 does not preload the DLLs: a cold
start took 43-57 s without and 125-127 s with it in the VM.

### NT 3.51

| Area | Difference | Handled in |
|---|---|---|
| DLLs | No `crypt32`, `iphlpapi`, `ws2_32`; no usable `msvcrt` | `apis.txt`, setup |
| Functions | Some are exported but not implemented | `nt351.c` in gdi32, user32, shell32 |
| Threads | `CreateThread` crashes without an address for the thread id | `kernel32/fixes.c` |
| Text | Draws characters, not glyph numbers. Glyphs without a character, such as ligatures in web fonts, stay blank | `gdi32/cmap.c` |
| Text | No UTF-8 conversion | `kernel32/utf8.c` |
| Images | `StretchDIBits` counts the rows of a top-down image from the top | `cairo-win32-surface.c` |
| File dialogs | An Explorer-style dialog can't have a hook; the initial directory's string is written to; several files are separated by spaces | `nsFilePicker.cpp` |
| Files | No `GetNamedSecurityInfoW` | `osfile_win_front.jsm` |
| Painting | A second Composer window stayed black without one more repaint | `nsWindowGfx.cpp` |
| Random numbers | No CryptoAPI, see below | `advapi32/random.c` |
| Folders | The shell knows no special folders | `shell32/folders.c` |
| Shell | No folder picker, file icons, tray icon or recycle bin | not replaced |
| Setup | Asking NSIS for the desktop or the Start menu crashes: it makes a Program Manager group | `darkside-w9x.nsi` |

### Windows 95

| Area | Difference | Handled in |
|---|---|---|
| DLLs | Can't load one with a TLS directory at run time (error 1114), and MinGW puts one into every DLL. We remove it and call the TLS callbacks from our own entry point, which must not be exported | `tools/notls.py`, `kernel32/dllentry.c` |
| DLLs | No `crypt32`, `iphlpapi`, `setupapi`, `ws2_32`; no usable `msvcrt` | `apis.txt`, setup |
| unicows | It needs ANSI functions that 95 lacks | `w9x_ansi_missing` in `resolve_impl.h` |
| Locks | `TryEnterCriticalSection`: other lock layout than 98 | `kernel32/critsec.c` |
| Text | No UTF-8 conversion | `kernel32/utf8.c` |
| Text | No Tahoma: Arial replaces the bitmap fonts | `gfxGDIFontList.cpp` |
| Folders | No "Application Data" or "My Documents" before IE 4 or Office | `shell32/folders.c` |
| Colours | Reports a default monitor profile, so images with a colour profile look slightly different | as intended |
| Setup | NSIS's `System` plug-in has a TLS directory | `installer/w9xsetup.c` |

`msvcrt.dll`: neither 95 nor NT 3.51 comes with it, and the one on the OSR 2 CD (4.00)
lacks `_lock`, `_unlock` and `__lc_codepage`. Users install it with the Visual C++ 6.0
`vcredist.exe`. Setup looks for the functions, not the version: NT 4 SP6a's 4.20 has
them. Tried: 6.00.8397 on 95, 6.10.8924 on NT 3.51.

### ClearType on 98 and Me (Revolutions Pack)

Revolutions Pack turns on ClearType in GDI with Microsoft Reader's rasterizer
(`ctras.dll`). GDI then draws glyphs wider than `GetGlyphOutline` and Uniscribe
measure them (14 px Arial: m 13 instead of 11, W 15 instead of 13), so text placed by
those widths runs together. Only character measurements (`GetTextExtentPoint32`,
`GetCharABCWidths`) give the ClearType widths. With smoothing on and the type set to
ClearType, `GetCharWidthI` and `GetTextExtentPointI` measure each glyph through its
character (`w9xf_ct_widths` in `gdi32/cmap.c`); a glyph without one keeps its outline
width. `SPI_GETFONTSMOOTHINGTYPE` gives 2 there but returns FALSE.

### Random numbers on NT 3.51

HTTPS keys depend on them. `random.c` hashes (SHA-256) cycle counter readings around
memory, disk and scheduler work with system state, and replaces its key after every
request. It is also used where CryptoAPI refuses to work.

## Building

GCC 13 (Ubuntu 24.04) and GCC 16.2.1 (i586, from
[mingw-build](https://github.com/Alex313031/mingw-build)) both work. With the latter:

- Define `_WIN32_WINNT=0x0A00`; it defaults to `0x0400`.
- C needs `-fpermissive`.
- `compat/build.sh` takes it from `W9X_PREFIX` and `W9X_SYSLIB`.

For `make-installer.sh`, `CC` must be the plain compiler, not the `mgw-gcc` wrapper.

A digit after a mode in `apis.txt` also uses our fallback where the export exists: `f4`
on NT 4 and older, `f3` on NT 3.x only.

## Testing

- `compat/me_imports.py` with `--95`, `--nt351`, `--nt4`, `--98se` and without an
  option (Me). Only `msvcrt.dll` functions may be missing, on 95. It can't see
  functions that are only stubs in the system's DLLs.
- Run on two processors: `pentium2` shows that no SSE is needed, `pentium3,+sse2` that
  it is left alone.
- Include a plain start. `-no-remote` skips the code for the startup mutex.
- `compat/test/`: `nt4fb.c`, `w95fb.c`, `ostier.c`, `glyphtest.c`, `ssetest.c`,
  `nt4sys.c`. **Run `nt4fb vm` and `nt4sys vm` in a throwaway VM only**, as they change
  the system. On 9x, `unicows.dll` must be in the same folder.
- NT 4 can't read the FAT32 disk that `vm/mkxfer.sh` makes: use FAT16 (type 06). Its CD
  has the Cirrus and PCnet drivers.
- Me may not find the PCI bus (16 colours, no network). Device Manager > Plug and Play
  BIOS > Update Driver > show all hardware > "PCI bus", then restart.
- To find SSE code that isn't guarded, use a CPU on which NT 4 leaves SSE off:
  `VMCPU=pentium3,+sse2,vendor=AuthenticAMD`. With the default CPU `intlfxsr.sys` turns
  SSE on, and unguarded code works. `ssetest.c` must report exception `c000001d`.

## Open

- Measure the random number generator on real hardware.
- Without SSE2 the optimizing JavaScript compiler is off. The JavaScript test took about
  30 s on NT 4 and 2-3 s on Me in the VM. Drivers can add the missing support, and
  Darkside could use SSE when one is running. How to tell that reliably is open; trying
  an SSE instruction is not enough.
  - `intlfxsr.sys` comes with NT 4.0 SP6a, probably for Intel processors only. Six
    threads kept their registers for 20 s in the VM (`ssetest.c`).
  - [WINSIMD](https://github.com/ages2001/WINSIMD) for 95 and NT 3.1-4.0, not tried. It
    is GPL-3.0: don't copy or link its code or headers; users install it themselves.
- Ogg Theora crashes on 98 SE and Me with SSE2, also before this work.
  `oc_aligned_malloc()` in `media/libtheora/lib/internal.c` needs 8-byte aligned blocks,
  and `malloc` there can return 4-byte aligned ones.
- 98 SE: two of four setup runs ended in a blue screen (`VXD ENABLE(04) + 000011C2`)
  after everything was installed. Both were started from a batch file that exported
  registry keys first. Cause unknown.
- 98 SE and Me: a multiple-file dialog does nothing on Enter after two typed names. On
  98 SE the folder dialog doesn't start in the given folder.
- `mailto:` and similar links for other programs can't work before Windows XP
  (`nsMIMEInfoWin.cpp` needs `SHParseDisplayName`). Seen in the code, not tried.
- The splash screen picture says "for Windows 98 and Me".
- Not tested: real hardware, printing, mail and chat with a server, 95 before OSR 2 (it
  also lacks `ole32.dll`), 95 on a processor with SSE, Quick Launch on NT 4, setting the
  default browser on NT 3.51.
