#!/bin/bash
# Build the w9xcompat import libraries into out.new/lib.
set -e
cd "$(dirname "$0")"
# Another toolchain: set W9X_PREFIX (up to and including the last dash) and
# W9X_SYSLIB (its import library directory).
export W9X_PREFIX=${W9X_PREFIX:-i686-w64-mingw32-}
export W9X_SYSLIB=${W9X_SYSLIB:-/usr/i686-w64-mingw32/lib}
P=$W9X_PREFIX
SYS=$W9X_SYSLIB
# The sources use newer constants; some toolchains default to NT 4 headers.
CFLAGS="-O2 -march=pentium -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -Isrc -Wall -Wno-unused-function -fno-asynchronous-unwind-tables"
# Build into out.new and swap at the end, so links running meanwhile never
# see a half-built library.
rm -rf out.new; mkdir -p out.new/fb out.new/lib
# fallbacks: src/fb/<dll>/*.c -> out.new/fb/<dll>__<name>.o
for d in src/fb/*/; do
  [ -d "$d" ] || continue
  dll=$(basename "$d")
  for c in "$d"*.c; do
    [ -f "$c" ] || continue
    ${P}gcc $CFLAGS -c "$c" -o "out.new/fb/${dll}__$(basename "${c%.c}").o"
  done
done
python3 gen.py apis.txt out.new out.new/fb
for d in out.new/gen/*/; do
  dll=$(basename "$d")
  ${P}as -o "$d/thunks.o" "$d/thunks.s"
  ${P}gcc $CFLAGS -c "$d/table.c" -o "$d/table.o"
  cp "$SYS/lib$dll.a" "out.new/lib/lib$dll.a"
  members=$(awk -v d="$dll" '$1==d{print $2}' out.new/gen/members.txt | sort -u)
  [ -n "$members" ] && ${P}ar d "out.new/lib/lib$dll.a" $members
  objs="$d/thunks.o $d/table.o"
  for f in out.new/fb/${dll}__*.o; do [ -f "$f" ] && objs="$objs $f"; done
  ${P}ar rs "out.new/lib/lib$dll.a" $objs
done
rm -rf out.old; [ -d out ] && mv out out.old; mv out.new out; rm -rf out.old
echo "built: $(ls out/lib | tr '\n' ' ')"
