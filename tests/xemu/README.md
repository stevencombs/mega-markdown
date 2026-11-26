# Xemu tests

Repeatable checks that run MEGA#Markdown in Xemu and read the real document,
the line counter and screen RAM back through Xemu's uartmon.

Needs: `xemu-xmega65` (tested with 20260129235930-master), `xdotool`,
ImageMagick (`import`, `convert`), an Xvfb display, Python 3, and a MEGA65
ROM image **that you supply** (ROMs are never committed).

```sh
Xvfb :91 -screen 0 1280x1024x24 &
export MM_ROM=/path/outside/the/repo/MEGA65.ROM MM_DISPLAY=:91
export NM=toolchain/llvm-mos/bin/llvm-nm
# SD image with a 64 KB NOTES.MD in the root, and a blank D81 for unit 8
python3 tests/xemu/stage1_test.py build/mega-markdown.prg build/mega-markdown.prg.elf \
    out/ sd.img data.d81
```

`poc_fix_test.py` covers the two PoC v0.1 fixes (40-column left edge and the
line counter).

## v1.0 suite

```sh
# data.d81 = a copy of build/mega-markdown.d81 (it must hold MEGA-MARKDOWN for
# the DLOAD + RUN after the simulated crash); sd.img = 64 KB NOTES.MD in root
python3 tests/xemu/v1_full_test.py build/mega-markdown.prg build/mega-markdown.prg.elf \
    out/ sd.img data.d81
python3 tests/xemu/stage1_test.py build/mega-markdown.prg build/mega-markdown.prg.elf out/ sd.img blank.d81
python3 tests/xemu/stage2_test.py build/mega-markdown.prg build/mega-markdown.prg.elf \
    build/mega-markdown.d81 out/ sd-preview.img
```

`v1_full_test.py` needs `mtools` (`mcopy`) and the `d64` Python package to
check the saved bytes (LF vs CRLF, `MM.CFG`) on the disk images after Xemu
stops. Set `MM_NOKILL=1` to stop the harness from killing other Xemu
processes when it starts.
