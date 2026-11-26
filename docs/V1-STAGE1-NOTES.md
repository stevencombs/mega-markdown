# MEGA#Markdown v1.0, Stage 1: core editing engine

Built and tested on Nov 26, 2026. Items marked **VERIFY** still need checking on real MEGA65 hardware.

## Test setup

- Xemu `20260129235930-master` (commit `40dfef0`), HYPPO `HEAD,20250618.10,aaf4542~` (Xemu built-in).
- Steven's ROM: embedded version string **`V999422`** (`BASIC 65 V999422`, `MEGA65 CBDOS 99942…`, and the start-up banner reads `MEGA65 HW IEC TEST ROM 2026-07-06`). It is not one of the numbered releases (920413 / 920417 / 920423); Xemu does not recognise it as a known ROM. The ROM file is kept outside the repo and is never committed (`.gitignore` blocks `*.rom`, `*.ROM`, `*.bin`).
- A FAT32 SD image holding a 64 KB `NOTES.MD`, and a blank `.d81` as unit 8.
- `tests/xemu/stage1_test.py` drives Xemu with `xdotool` and reads the real document, `cur_line` and screen RAM through Xemu's uartmon. Result: **59 checks passed, 0 failed**.

## Program layout

Single `.prg` (load address `$2001`, BASIC `SYS` header), also packed on `mega-markdown.d81` as `MEGA-MARKDOWN`.

| Source | What it holds |
|---|---|
| `src/mm.h` | Memory map, shared declarations |
| `src/buffer.c` | Gap buffer, exact line tracking, word count |
| `src/undo.c` | 20-step undo/redo |
| `src/editor.c` | Display, wrap, lists, selection/clipboard, find/replace, go-to-line, outline, keys, main loop |
| `src/video.c` | VIC-IV mode set (40/80), screen helpers, keyboard queue |
| `src/io.c` | Floppy (KERNAL) and SD (Hyppo) save/load |
| `src/sys.s` | Hyppo traps, KERNAL mapping helpers |
| `src/font.c` | ASCII font, glyphs 0-127 (128-255 are built inverted at start-up) |

Memory (bank 0): program `$2001-$9467` (29,801 bytes: code 26,343, read-only data 3,419), variables `$9500-$9981`, 638 bytes free, C soft stack `$9C00-$9FFF` (1 KB).

Chip RAM (banks 4-5, free for programs that do not use the BASIC bitmap graphics system, per the User's Guide memory chapter):

| Range | Use |
|---|---|
| `$40000-$53FFF` | Text gap buffer (80 KB) |
| `$54000-$55FFF` | Undo operation records |
| `$56000-$5BFFF` | Undo text (24 KB) |
| `$5C000-$5EFFF` | Clipboard (12 KB) |
| `$5F000-$5F7FF` | Font |
| `$5F800-$5FFFF` | Heading outline table |

**Stage 2 note:** bank 0 is nearly full. Menus, mouse and preview will need code moved out of `$2001-$9BFF` (for example code in `$A000-$BFFF`, which is RAM while the editor runs and only needs the BASIC ROM back during KERNAL disk calls), or overlays. To be designed and tested in Stage 2.

## Keys

| Keys | Action |
|---|---|
| CAPS LOCK | Down = 80 columns, up = 40 (like the C128 core) |
| CTRL+W, MEGA+4, F7 | Switch 80/40 |
| CTRL+A, F1 | Help (2 pages) |
| CTRL+Z, MEGA+Z | Undo (20 steps) |
| CTRL+Y, MEGA+Y | Redo |
| CTRL+K, MEGA+K | Mark: start a selection at the cursor (again or ESC clears it) |
| CTRL+C, MEGA+C | Copy selection (no selection: the whole line) |
| CTRL+X, MEGA+X | Cut selection (no selection: the whole line) |
| CTRL+V, MEGA+V | Paste |
| CTRL+F, MEGA+F | Find (any case) |
| CTRL+N, MEGA+N | Find next (wraps to the top) |
| CTRL+E / CTRL+H, MEGA+E / MEGA+H | Replace: Y = replace, N = skip, A = all, ESC = stop |
| CTRL+G, MEGA+G | Go to line (`$` = end of document) |
| CTRL+O, MEGA+O | Heading outline: UP/DOWN, RETURN jumps, ESC back |
| CTRL+D / CTRL+L, F3 / F4 | Save / load floppy (unit 8) |
| CTRL+B / CTRL+R, F5 / F6 | Save / load SD `NOTES.MD` |
| ESC, CTRL+Q, RUN/STOP | Clear selection; else quit (twice if unsaved) |

In Xemu, CTRL is the left Ctrl key and MEGA is the left Alt key (Xemu's C= / MEGA mapping). Xemu maps keys by position, so `*` is the host `]` key.

The CTRL codes come from the `$D610` CTRL table in mega65-core `matrix_to_ascii.vhdl` (the same table is in Xemu `input_devices.c`); MEGA+letter gives the letter code with bit 7 set. CTRL+C and RUN/STOP both give `$03`, and CTRL+Q and cursor down both give `$11`, so the editor checks the CTRL bit in `$D611`; MEGA+C is the unambiguous copy key. **VERIFY** on real hardware that the CTRL bit is still set when the key is read.

## How the features work

- **Line counter:** kept inside the gap buffer. Every byte that crosses the gap, is inserted or is deleted is checked for a newline, so the line number is always 1 + the newlines before the cursor and cannot underflow (`L65533` is gone). The earlier counting loop was also miscompiled by llvm-mos 23.4 (the 16-bit counter was never returned); the new loop counts per 256-byte block in an 8-bit counter.
- **40-column left edge:** the text start (`TEXTXPOS`, `$D04C/$D04D`) is set to the VIC-IV side border width (`$D05C/$D05D`) for 40 columns instead of mega65-libc's `$4E`, which started 2 pixels inside the border. 80 columns keep `$50`. Checked in Xemu by register read-back and screenshots. **VERIFY** on a real display.
- **Undo/redo:** each change is recorded as an insert or delete with its text. Steps: a typed word (with its space), a RETURN (including the list marker it adds or removes), a run of up to 32 backspaces, a cut, a paste, a whole replace session. The oldest step is dropped when a 21st starts or space runs out; an edit too big for the 24 KB history clears it and says so.
- **Selection and clipboard:** the selection is shown reversed in yellow. Typing, DEL or RETURN replace a selection. The clipboard holds up to 12 KB.
- **Find & replace:** case-insensitive. Find starts at the cursor and wraps to the top. Replace works through the whole document from the top; Y/N/A/ESC per match; the session is one undo step.
- **Heading outline:** lists lines starting with 1-6 `#` and a space (up to 96 headings), indented by level.
- **Word and character count:** characters = document length. Words = runs between spaces/tabs/newlines that contain a letter or digit, so a lone `*`, `-` or `#` is not a word. The word count is recounted in the background while no key is waiting (a `~` shows while it is catching up).
- **Typing speed:** the hardware typing queue holds only 5 keys in Xemu, so the redraw now stops as soon as a key arrives and finishes once the queue is empty. No keys were lost in the 30-word burst test.
- **SD file name:** Hyppo `setname` needs the name at the start of a page in the bottom 32 KB of bank 0; the name is copied to `$0100` first, as mega65-libc's `open()` does.

## Still to VERIFY on real hardware

- ROM `920413` (stable) and the hardware itself. Stage 1 was tested only with Steven's `V999422` ROM in Xemu.
- CAPS LOCK 40/80 switching (Xemu reports CAPS LOCK as always up).
- CTRL+C / CTRL+Q read-back timing (see Keys).
- 40-column left edge on a real monitor.
- SD writes on a real card (use a spare card) and floppy I/O on a real drive.
- Typing-queue size on real hardware (the redraw now yields to keys either way).
