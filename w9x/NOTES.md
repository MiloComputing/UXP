# Notes on Windows 95, NT 3.51 and NT 4.0

How these systems differ from Windows 98, Me and 2000, how to test on them, and
what is still open. Tested with Windows 95 OSR 2, NT 3.51 SP5 and NT 4.0 SP6a in
QEMU, never on real old hardware.

## Rules for changes

- `GetVersion() & 0x80000000` means 9x. `LOBYTE(GetVersion()) < 5` means 9x or NT
  before Windows 2000.
- Every run-time check for SSE must also ask `MozOSSavesSSE()`
  (`mfbt/OSSavesSSE.h`), and every check for AVX `MozOSSavesAVX()`. 95 and NT before
  5.0 don't save the SSE registers when they switch threads, and nothing before Windows
  7 saves the AVX ones. MMX is fine. See "SSE drivers" below.
- Build with `-march=pentium2`. With `pentium3` the compiler puts SSE instructions
  everywhere, and they crash on NT 4. After changing `-march`, delete the objdir, or at
  least `config.cache`: configure keeps the old flags otherwise.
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
| Transparent images | An installed `msimg32.dll` (from Windows Me) draws them at the wrong height. We don't use it | `cairo-win32-surface.c`, `apis.txt` (`f4`) |
| Text | Glyphs of symbol fonts are numbered by character code; bitmap fonts claim characters they lack | `gdi32/cmap.c` |
| Random numbers | CryptoAPI refuses `CRYPT_SILENT`, as on 9x | `advapi32/random.c` |
| Default browser | No per-user classes, so it needs an administrator | `nsWindowsShellService.cpp` |
| Version check | `VerifyVersionInfo` of SP6a says NT 4 is not at least 4.0 | `apis.txt` (`f4`) |
| Idle wait | `MsgWaitForMultipleObjectsEx` exists but refuses `MWMO_INPUTAVAILABLE` (error 87). The browser then never slept, used all the processor time and starved its workers | `apis.txt` (`f4`) |

Names such as `gdi32/cmap.c` are below `compat/src/fb/`. NT 4 does not preload the DLLs: a cold
start took 43-57 s without and 125-127 s with it in the VM.

### NT 3.51

| Area | Difference | Handled in |
|---|---|---|
| DLLs | No `crypt32`, `iphlpapi`, `ws2_32`; no usable `msvcrt` | `apis.txt`, setup |
| Functions | Some are exported but not implemented | `nt351.c` in gdi32, user32, shell32 |
| Threads | `CreateThread` crashes without an address for the thread id | `kernel32/fixes.c` |
| Text | Draws characters, not glyph numbers. Glyphs without a character stay blank | `gdi32/cmap.c` |
| Text | An installed `usp10.dll` (from Office, for example) gives wrong widths, so letters overlapped. We don't use it for fonts | `gdi32/glyphs.c`, `apis.txt` (`f3`) |
| Web fonts | Google's font swaps G, y and the comma for glyphs that have no character, and those can't be drawn. We add characters for them when the font is loaded | `w9xf_add_chars` in `gdi32/cmap.c` |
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

### Windows 98 and Me

| Area | Difference | Handled in |
|---|---|---|
| Printing | Printer drivers (`PSCRIPT.DRV` among them) print nothing for glyph indices, only characters. On a printer `ExtTextOutW` gets characters from the font's character table; a glyph without one (a ligature) prints as a space | `gdi32/fontlog.c`, `gdi32/cmap.c` |
| Printing | No `GetFontUnicodeRanges` (2000 and later; NT 4 neither), which cairo needs to turn glyphs back into characters for a printer. Made from the font's character table | `gdi32/cmap.c` |
| File dialogs | unicows.dll gives the hook of a multiple-file dialog a temporary copy of `OPENFILENAME` (own buffer, `nMaxFile` 0). Freeing that buffer broke the dialog: Enter did nothing. 9x skips that and gets a 32K buffer | `nsFilePicker.cpp` |
| Folder dialog | 98 SE's ignores `BFFM_SETSELECTIONW`, so it didn't open in the given folder. 9x sends `BFFM_SETSELECTIONA` | `nsFilePicker.cpp` |
| Painting | The compositor draws into a buffer that keeps the last frame; only the changed area is copied to the window, nothing when nothing changed | `WinCompositorWidget.cpp` |
| Links for other programs | Before XP (2000 and NT 4 too) there is no `SHParseDisplayName`. A scheme registered as a URL protocol is handed to `ShellExecuteEx` with the URL escaped to ASCII | `nsMIMEInfoWin.cpp` |
| Crash log | `C:\w9xcrash.txt` keeps the reports of every version run on the computer. Each report starts with the program's version and the link time and address of the main modules | `resolve_impl.h` |

### ClearType on 98 and Me (Revolutions Pack)

Revolutions Pack turns on ClearType in GDI with Microsoft Reader's rasterizer
(`ctras.dll`). GDI then draws glyphs wider than `GetGlyphOutline` and Uniscribe
measure them (14 px Arial: m 13 instead of 11, W 15 instead of 13), so text placed by
those widths runs together. Only character measurements (`GetTextExtentPoint32`,
`GetCharABCWidths`) give the ClearType widths. With the smoothing type set to ClearType,
`GetCharWidthI` and `GetTextExtentPointI` measure each glyph through its
character (`w9xf_ct_widths` in `gdi32/cmap.c`); a glyph without one keeps its outline
width. Only the smoothing type counts: GDI goes on drawing ClearType with smoothing
switched off. `SPI_GETFONTSMOOTHINGTYPE` gives 2 there but returns FALSE.

### Random numbers on NT 3.51

HTTPS keys depend on them. `random.c` hashes (SHA-256) cycle counter readings around
memory, disk and scheduler work with system state, and replaces its key after every
request. It is also used where CryptoAPI refuses to work.

### SSE drivers

A driver can make 95 and older NT save the SSE registers. Darkside doesn't look for one
by name: at start-up, before `xul.dll` is loaded, it tests whether threads keep their
registers (`mozglue/build/OSSSEProbe.cpp`). It passes the answer to all DLLs in the
environment variables `MOZ_OS_SAVES_SSE` and `MOZ_OS_SAVES_AVX`. With SSE2 the optimizing
JavaScript compiler is on as well. `MOZ_DISABLE_SSE=1` turns SSE off on 95 and older NT,
and AVX on everything before Windows 7.

The AVX part also runs on 98, Me, 2000, XP and Vista, if something switched AVX on. It
doesn't cover AVX-512, which stays off there.

Tried in QEMU with one processor. None of their code is in Darkside.

| Driver | System | Result |
|---|---|---|
| `intlfxsr.sys`, comes with NT 4.0 SP6a, Intel processors only | NT 4 | SSE used |
| [WINSIMD](https://github.com/ages2001/WINSIMD) 1.2 | NT 3.51 | SSE and AVX used |
| WINSIMD 1.2 | 2000, XP | AVX used; refused with its saving turned off (`ContextGuard` = 0) |
| WINSIMD 1.2 | NT 4 | registers kept (test program only) |
| WINSIMD 1.2 | 95 OSR 2 | SSE not used: if the last thread that used SSE has ended, the next new one loses its registers once |
| [sse351](https://github.com/TimofeyLednev/sse351) 1.0 | NT 3.51 | registers kept (test program only) |
| [simd95](https://github.com/JHRobotics/simd95) 1.1 | 95 | SSE not used: it switches SSE on, but nothing saves the registers |
| simd95 1.1 | 98 SE | AVX refused, for the same reason; SSE is fine (test program only) |

WINSIMD is GPL-3.0: don't copy or link its code or headers.

### WebAssembly

It needs SSE2, so it works on 98 and Me with a Pentium 4 or newer, and on 95 and older NT
only with a driver that passes the test above. The engine catches memory faults in
WebAssembly code with `AddVectoredExceptionHandler`, which came with XP. Where that is
missing (`compat` has a failing stub), `js/src/wasm/WasmSignalHandlers.cpp` does this
instead:

- Every call into WebAssembly puts a handler on the thread's own chain (`fs:0`).
- No other thread suspends the script to interrupt it. The code checks the interrupt flag
  at the start of functions and loops, and runs `ud2` if it is set. The handler sends that
  to the engine's interrupt code.

`HaveFaultHandling()` says whether WebAssembly can work, `HaveSignalHandlers()` still
whether the XP way is in use. asm.js takes the same path.

`w9x/compat/test/wasmtest.cfg` runs the engine's own WebAssembly tests in the browser; how
to is at its top.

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
- The test for SSE and AVX drivers has not run on more than one processor or on real
  hardware, and its AVX part not on Vista.
- Seen on 2000 and XP (there also with 35.0.0): when the browser opens maximized (the default
  on screens up to 600 pixels high), the window or its content can stay at about
  610x450. Restoring and maximizing it by hand helps.
- 98 SE: two of four setup runs ended in a blue screen (`VXD ENABLE(04) + 000011C2`)
  after everything was installed. Both were started from a batch file that exported
  registry keys first. Cause unknown.
- Printing on Me (Apple Color LaserWriter, PostScript to a file): images print, text
  doesn't. A page of text comes out blank, and the PostScript has no drawing at all, so
  Darkside sends nothing for the text; cairo's printer text path isn't reached either
  (`GetFontUnicodeRanges` is never called). The GDI side works when called directly
  (see the table above). Cause not found yet.
- Not tested: real hardware, printing on a real printer, mail and chat with a server, 95 before OSR 2 (it
  also lacks `ole32.dll`), 95 on a processor with SSE, Quick Launch on NT 4, setting the
  default browser on NT 3.51.
