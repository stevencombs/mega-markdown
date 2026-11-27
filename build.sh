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
  cmake -S "$TC/mega65-libc" -B "$TC/mega65-libc/build" \
    -DCMAKE_PREFIX_PATH="$TC/llvm-mos" -DCMAKE_INSTALL_PREFIX="$TC/mega65-libc-install" >/dev/null
  cmake --build "$TC/mega65-libc/build" --target mega65libc -j4 >/dev/null
  cmake --install "$TC/mega65-libc/build" >/dev/null
fi
CC="$TC/llvm-mos/bin/mos-mega65-clang"
INC="-I $TC/mega65-libc-install/include"
# The two overlays are built without LTO so all their code and strings
# land in their overlay sections (ld/link.ld).
"$CC" -Oz -fno-lto -Wall -Wextra $INC -c -o build/preview.o src/preview.c
"$CC" -Oz -fno-lto -Wall -Wextra $INC -c -o build/ui.o src/ui.c
"$CC" -Oz -fno-lto -Wall -Wextra $INC -c -o build/files.o src/files.c
"$CC" -Oz -fno-lto -Wall -Wextra $INC -c -o build/format.o src/format.c
"$CC" -Oz -fno-lto -Wall -Wextra $INC -c -o build/menus.o src/menus.c
"$CC" -Oz -flto -Wl,--no-check-sections -Wall -Wextra -Wl,-Map,build/mega-markdown.map \
  -I "$TC/mega65-libc-install/include" \
  -o build/mega-markdown.prg src/editor.c src/buffer.c src/undo.c src/video.c src/io.c src/font.c src/menu.c src/stage3.c src/sys.s build/preview.o build/ui.o build/files.o build/format.o build/menus.o \
  -T "$PWD/ld/link.ld" -L "$TC/llvm-mos/mos-platform/mega65/lib" -L "$TC/mega65-libc-install/lib" -lmega65libc
python3 tools/packstore.py build/mega-markdown.prg.elf build/mega-markdown.prg \
  "$TC/llvm-mos/bin/llvm-objcopy" "$TC/llvm-mos/bin/llvm-readelf"
ls -l build/mega-markdown.prg
# D81 (needs Python 3 and the "d64" package: pip install d64)
python3 tools/mkd81.py build/mega-markdown.prg build/mega-markdown.d81
