#!/usr/bin/env bash
# Build MEGA#Markdown POC: fetches llvm-mos SDK + mega65-libc into ./toolchain
# (if missing), compiles build/mega-markdown.prg and build/mega-markdown.d81.
set -euo pipefail
cd "$(dirname "$0")"
TC="$PWD/toolchain"
LLVM_MOS_URL="https://github.com/llvm-mos/llvm-mos-sdk/releases/download/v23.4.0/llvm-mos-linux.tar.xz"
MEGA65_LIBC_COMMIT="49f2f115d3d45da9475f00a34250587df472fe3a"
mkdir -p "$TC" build
if [ ! -x "$TC/llvm-mos/bin/mos-mega65-clang" ]; then
  curl -fsSL "$LLVM_MOS_URL" | tar xJ -C "$TC"
fi
if [ ! -f "$TC/mega65-libc-install/lib/libmega65libc.a" ]; then
  rm -rf "$TC/mega65-libc"
  git clone -q https://github.com/MEGA65/mega65-libc.git "$TC/mega65-libc"
  git -C "$TC/mega65-libc" checkout -q "$MEGA65_LIBC_COMMIT"
fi
# The stock DMA list is a 20-byte zero-page object. Keep it in normal BSS
# so llvm-mos zero page stays below BASIC 65's live $80-$FF area.
if ! grep -q 'section(".bss.dmalist")' "$TC/mega65-libc/src/memory.c"; then
  python3 - "$TC/mega65-libc/src/memory.c" <<'PY'
import pathlib, sys
p = pathlib.Path(sys.argv[1])
t = p.read_text()
old = """#ifdef __clang__
volatile struct dmagic_dmalist dmalist;
"""
new = """#ifdef __clang__
__attribute__((section(".bss.dmalist")))
volatile struct dmagic_dmalist dmalist;
"""
if old not in t:
    raise SystemExit("mega65-libc memory.c dmalist declaration changed")
p.write_text(t.replace(old, new, 1))
PY
  cmake -S "$TC/mega65-libc" -B "$TC/mega65-libc/build" \
    -DCMAKE_PREFIX_PATH="$TC/llvm-mos" -DCMAKE_INSTALL_PREFIX="$TC/mega65-libc-install" >/dev/null
  cmake --build "$TC/mega65-libc/build" --target mega65libc -j4 >/dev/null
  cmake --install "$TC/mega65-libc/build" >/dev/null
fi
# v1.04: ZX0 compressor (Einar Saukas, BSD-3-Clause) for the store
ZX0_COMMIT="ecde3a2ae05061fe06469ed46df81a33b7de7d86"
if [ ! -x "$TC/zx0/src/zx0" ]; then
  rm -rf "$TC/zx0"
  git clone -q https://github.com/einar-saukas/ZX0.git "$TC/zx0"
  git -C "$TC/zx0" checkout -q "$ZX0_COMMIT"
  cc -O2 -o "$TC/zx0/src/zx0" "$TC/zx0/src/zx0.c" "$TC/zx0/src/optimize.c" "$TC/zx0/src/compress.c" "$TC/zx0/src/memory.c"
fi
# MM_CFLAGS: optional extra flags for the resident code (tests only, e.g.
# MM_CFLAGS=-DMM_BENCH for tests/xemu/bench_typing.py; never in a release)
CC="$TC/llvm-mos/bin/mos-mega65-clang"
INC="-I $TC/mega65-libc-install/include"
# SDK default -mlto-zp=110 lets llvm-mos fill $22-$8F. BASIC 65 V920413
# keeps $80-$FF live, so stop the compiler at $80 ($22-$7F = 94 bytes).
ZP=-mlto-zp=94
# The overlays are built without LTO so all their code and strings land in
# their overlay sections (ld/link.ld). v1.04 (M2): preview, ui, format and
# menus use -fnonreentrant (no function in them recurses or is called back
# from resident code while another of them runs); their static call frames
# share one 256-byte union at $1F00 (ld/link.ld). files.c stays reentrant:
# its frames (280 bytes) would not fit and it saved only 24 bytes.
"$CC" -Oz -fno-lto -fnonreentrant -Wall -Wextra $INC -c -o build/preview.o src/preview.c
"$CC" -Oz -fno-lto -fnonreentrant -Wall -Wextra $INC -c -o build/ui.o src/ui.c
"$CC" -Oz -fno-lto -Wall -Wextra $INC -c -o build/files.o src/files.c
"$CC" -Oz -fno-lto -Wall -Wextra $INC -c -o build/d81.o src/d81.c
"$CC" -Oz -fno-lto -Wall -Wextra $INC -c -o build/d81dir.o src/d81dir.c
"$CC" -Oz -fno-lto -fnonreentrant -Wall -Wextra $INC -c -o build/format.o src/format.c
"$CC" -Oz -fno-lto -fnonreentrant -Wall -Wextra $INC -c -o build/menus.o src/menus.c
# io.c calls the KERNAL. Build it without LTO so those calls go through
# the $0400 wrappers instead of being inlined as jsr $FFxx.
"$CC" -Oz -fno-lto -Wall -Wextra $INC -c -o build/io.o src/io.c
"$CC" -Oz $ZP -flto ${MM_CFLAGS:-} -Wl,--no-check-sections -Wall -Wextra -Wl,-Map,build/mega-markdown.map \
  -I "$TC/mega65-libc-install/include" \
  -o build/mega-markdown.prg src/editor.c src/buffer.c src/undo.c src/video.c build/io.o src/font.c src/menu.c src/stage3.c src/sys.s src/kwrap.s build/preview.o build/ui.o build/files.o build/d81.o build/d81dir.o build/format.o build/menus.o \
  "$TC/llvm-mos/mos-platform/commodore/lib/save-basic.o" \
  -T "$PWD/ld/link.ld" -L "$TC/llvm-mos/mos-platform/mega65/lib" -L "$TC/mega65-libc-install/lib" -lmega65libc
python3 tools/packstore.py build/mega-markdown.prg.elf build/mega-markdown.prg \
  "$TC/llvm-mos/bin/llvm-objcopy" "$TC/llvm-mos/bin/llvm-readelf" "$TC/zx0/src/zx0"
ls -l build/mega-markdown.prg
# D81 (needs Python 3 and the "d64" package: pip install d64)
python3 tools/mkd81.py build/mega-markdown.prg build/mega-markdown.d81
