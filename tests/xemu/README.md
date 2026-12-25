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

## v1.04 suite

```sh
# sd.img = 64 KB NOTES.MD in root; data.d81 = a copy of build/mega-markdown.d81
python3 tests/xemu/v104_test.py build/mega-markdown.prg build/mega-markdown.prg.elf \
    out/ sd.img data.d81
```

`v104_test.py` checks the Tier 2 changes: the bank-1 store after start-up is
byte-identical to `build/mega-markdown.prg.store.bin` (ZX0 unpack); typing,
DEL and INST/DEL in 80 and 40 columns with line numbers off and on redraw only
the cursor row (a marker poked into another row must survive) and the whole
screen (characters, colours, gutter) matches a Python model of the word wrap;
edits that reflow the text and RETURN fall back to a full redraw with no
leftovers; SHIFT selection, Preview, Preferences, the file selector and Help
leave a clean screen; long paragraphs (4,000+ characters, HOME) work; and
task lists: Preview boxes in 80 and 40 columns, MEGA+5 add / tick / untick,
undo / redo, Format > Task item, Help page 3 and a floppy save / load.
Run all six suites for a release (v104, v103, v101, v1_full, stage1, stage2).

### Typing benchmark

```sh
MM_CFLAGS=-DMM_BENCH bash build.sh   # test-only build with the bench hook
python3 tests/xemu/bench_typing.py build/mega-markdown.prg build/mega-markdown.prg.elf \
    sd.img data.d81 "label"
```

It prints video frames ($D7FA, PAL) and ms per key for typing and DEL in short
lines and at the end of a 4,000-character paragraph, in 80 and 40 columns.
Rebuild without `MM_CFLAGS` for a release.

## v1.03 suite

```sh
# sd.img = 64 KB NOTES.MD in root; data.d81 = a copy of build/mega-markdown.d81
python3 tests/xemu/v103_test.py build/mega-markdown.prg build/mega-markdown.prg.elf \
    out/ sd.img data.d81
```

`v103_test.py` first logs the raw `$D610` / `$D60A` / `$D60F` / `$D611` values
for the cursor keys with and without SHIFT (CPU stopped with uartmon `t1`),
then checks SHIFT + cursor selection (start, extend, shrink, plain cursor keys
clearing it and never selecting, the yellow highlight, right SHIFT, 80 and 40
columns), Copy / Cut / DEL / typing / MEGA+B / Format menu on a SHIFT
selection with one undo step each, Mark selections still growing with plain
cursor keys, every Format MEGA+key shortcut (and MEGA+. still typing `|`),
the Format menu showing all 13 shortcuts in 80 and 40 columns, version 1.03
(status bar, loading screen, About, Help page 3), the floating Help window
(frame, title, colours and text placement on all 3 pages in 80 and 40
columns, editor text kept around it, clean redraw on close) and overlay
swaps with the new menu overlay.

## v1.01 / v1.02 suite

```sh
# sd.img = 64 KB NOTES.MD in root (the test adds README.TXT with mcopy);
# data.d81 = a copy of build/mega-markdown.d81
python3 tests/xemu/v101_test.py build/mega-markdown.prg build/mega-markdown.prg.elf \
    out/ sd.img data.d81
```

`v101_test.py` checks the v1.01 and v1.02 changes: MEGA+LEFT/RIGHT word jumps
and MEGA+UP/DOWN document jumps (v1.02; CTRL+cursor no longer jumps; Xemu
sends MEGA for the host Alt key), the File Open selector as a framed window
over the editor (frame, header, hint row, text around it, ESC restores it,
80 and 40 columns) with the `.md only` filter (M) on floppy and SD, the
MEGA-key glyph bytes in the font and in the menus, the About page
(`retroCombs.com`, `1.02`), SID sounds On by default, the Preferences window
over the editor and the preview, and the v1.02 Line numbers gutter (numbers
on first rows, blank on wrapped rows, wrap at 75 / 35, cursor and Go to line
alignment, scrolling, live toggle behind the Prefs window).
Run `v1_full_test.py`, `stage1_test.py` and `stage2_test.py` as well.

## v1.0 stability suite

```sh
# ROM 920413 recommended; D81 is the build image with AUTOBOOT.C65
python3 tests/xemu/v10_stability_test.py build/mega-markdown.prg \
    build/mega-markdown.prg.elf build/mega-markdown.d81 out/
```

`v10_stability_test.py` is the repeatable v1.0 gate: `.prg` load + `RUN`,
`.d81` `BOOT` / `AUTOBOOT.C65`, File menu limited to New / Open... / Save /
Save as... / Quit, Open/Save/Save as on floppy and SD, keyboard and 1351
mouse dialogs, Esc cancel, Preview (`CTRL+U`), Attic RAM autosave and
Recovery Mode, and Quit. Recovery Mode and `.prg` Quit run on a `DLOAD` +
`RUN` session so a hard reset is not confused with Xemu `-prg` re-inject.
On a `.prg`, Quit returns to `READY.`. On an autoboot `.d81`,
`system_reset()` reloads `AUTOBOOT.C65`. Xemu `20261205130457` uses a
Unix-domain `-uartmon` socket; connect after onboarding. Unhandled memory
traps are read from the Xemu log (do not pass `-skipunhandledmem`).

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
