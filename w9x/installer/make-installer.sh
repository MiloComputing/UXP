#!/bin/bash
# Package a built tree into the Windows 9x installer and a zip.
#   make-installer.sh <objdir> <unicows.dll> <outdir>
# Run "./mach package" first. CC: a MinGW compiler for the setup plug-in.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
OBJ=$1; UNICOWS=$2; OUT=$3
[ -n "$OUT" ] || { echo "usage: $0 <objdir> <unicows.dll> <outdir>"; exit 1; }
SRC=$(cd "$HERE/../.." && pwd)
VER=$(sed -n 's/^Version=//p' "$OBJ/dist/bin/application.ini" | tr -d '\r')
# not just any package: an old one may still be there after a version change
PKG="$OBJ/dist/darkside-$VER.win32.7z"
[ -f "$PKG" ] || { echo "$PKG is missing: run ./mach package"; exit 1; }
BR="$SRC/application/palemoon/branding/darkside"
W=$(mktemp -d)
7z x -y -o"$W" "$PKG" > /dev/null
# Windows 95 can't load DLLs with a TLS directory
python3 "$SRC/w9x/tools/notls.py" "$W/darkside" > /dev/null
# fixed, non-overlapping DLL bases: no load-time relocation on 9x
python3 "$SRC/w9x/tools/rebase.py" "$W/darkside" > /dev/null
cp "$UNICOWS" "$W/darkside/unicows.dll"
sed 's/$/\r/' "$HERE/README-W9X.TXT" > "$W/darkside/README-W9X.TXT"
{ cat "$HERE/license-header.txt"; echo; cat "$SRC/nsprpub/LICENSE"; echo; echo; cat "$SRC/modules/freetype2/docs/GPLv2.TXT"; } | tr -d "\r\f" | sed 's/$/\r/' > "$W/darkside/LICENSE.TXT"
cp "$BR/firefox.ico" "$W/darkside/setup.ico"
cp "$BR/wizWatermark.bmp" "$W/darkside/setup-side.bmp"
cp "$BR/wizHeader.bmp" "$W/darkside/setup-header.bmp"
mkdir -p "$OUT" "$W/plugin"
# no C library, no TLS directory: it has to load on a bare Windows 95
${CC:-i686-w64-mingw32-gcc} -Os -s -shared -nostdlib -Wl,-e,_DllEntry@12 \
  "$HERE/w9xsetup.c" -o "$W/plugin/w9xsetup.dll" -lkernel32 -lgdi32 -luser32
makensis -V2 -DSRCDIR="$W/darkside" -DVERSION="$VER" \
  -DPLUGINDIR="$W/plugin" -DOUTFILE="$OUT/darkside-$VER-setup.exe" "$HERE/darkside-w9x.nsi"
rm "$W/darkside/setup.ico" "$W/darkside/setup-side.bmp" "$W/darkside/setup-header.bmp"
(cd "$W" && rm -f "$OUT/darkside-$VER.zip" && zip -qr -9 "$OUT/darkside-$VER.zip" darkside)
rm -rf "$W"
ls -la "$OUT"
