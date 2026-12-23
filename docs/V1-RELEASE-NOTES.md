# MEGA#Markdown v1.0 / v1.01 / v1.02 / v1.03 / v1.04 / v0.7 Beta: release notes

v0.7 Beta built on Dec 23, 2026 (build string `0.7 Beta`), on top of v1.04 (build string `1.04`, Dec 2, 2026), v1.03 (build string `1.03`, Nov 27, 2026), v1.02 (build string `1.02`), v1.01 (build string `1.01`) and v1.0 (build string `1.0`), built on Nov 26, 2026. Published by retroCombs Media, LLC. MIT License.

MEGA#Markdown v0.7 is a Beta, not yet a stable 1.0. Bug reports are welcome at https://github.com/stevencombs/mega-markdown.

## v0.7 Beta: graceful exit, disk access, and Save as

The earlier v1.05 label is now v0.7 Beta.

v1.05 keeps the v1.04 editor and changes how it quits. ESC, CTRL+Q, RUN/STOP, MEGA+Q and File > Quit no longer jump through the reset vector. The editor restores sprites, the VIC-IV charset and screen pointers, KERNAL banking and BASIC zero page, then returns to the BASIC 65 `READY.` prompt. Unsaved text still gets the Save / Discard / Cancel prompt, and quitting still marks the Attic RAM recovery copy clean.

- **MEGA+Q and File > Quit always confirm.** A clean document asks `QUIT MEGA#MARKDOWN? ARE YOU SURE? [Y]ES [N]O`. Only Y leaves. N, C, ESC and RUN/STOP stay in the editor. A dirty document still uses Save / Discard / Cancel. ESC, CTRL+Q and RUN/STOP still quit a clean document at once, and ESC still clears a selection first.
- **Prompts after returning to BASIC.** Leaving a KERNAL call unmaps ROM at `$C000`, so MEGA+Q still shows its confirmation after SYS starts the editor again.
- **Hardware exit and floppy I/O.** VIC-IV registers are saved and restored through the 28-bit I/O window, including CHARPTR, SCRNPTR, COLPTR, LINESTEP and CHRCOUNT, so quitting returns to a normal BASIC 65 screen on a real MEGA65. After a floppy or SD call the editor restores those registers and redraws, including when the floppy is a mounted `.d81`.
- **File menu.** File contains New, Open..., Save, Save as... and Quit. The separate floppy and SD save/load items are gone; Open and Save as choose the drive.
- **File selector mouse.** The 1351 pointer stays live in the file list. Hover highlights a row, a click selects it, and a second click on that row opens it. `[OPEN]`, `[CANCEL]`, and page buttons work too.
- **AUTOBOOT.C65.** `mega-markdown.d81` holds `MEGA-MARKDOWN` first and `AUTOBOOT.C65` second. `AUTOBOOT.C65` is the one-line BASIC program `10 RUN "MEGA-MARKDOWN"`. `BOOT` finds it by name, and `LOAD "*",8` still loads the editor.
- **Startup on ROM 920413.** `boot_save` reads the BASIC VIC-IV registers through `$0FFD3xxx` and leaves MAP, `$01` and the VIC-IV knock unchanged, matching the build that already ran on real hardware.
- **Preview ESC.** Leaving Preview restores the editor VIC-IV pointers, colours and screen, and drops a leftover ESC so it cannot be read as Quit.

- **Version strings:** `0.7 Beta` on the loading screen, status bar, About and Help.
- **Quit on ROM 920413.** BASIC zero page is restored before CINT, and the visible screen at `$0800` is cleared after the BASIC charset and palette come back, so Discard reaches `READY.`.
- **Mounted `.d81`.** `kernal_enter` clears MAP before CBDOS calls. Directory reads stop on EOF, an error, or a line cap, so `READING DIRECTORY...` cannot hang. A failed floppy save shows the DOS status.
- **Save as.** The window has a filename field and a `[SAVE]` button. File > Save on a new document opens Save as. Esc cancels without changing the name. Keyboard Up/Down works while the mouse pointer sits in the list.

## v1.04: Tier 2 optimizations (smaller, faster typing) + task lists

v1.04 makes the program smaller and typing faster, and adds one feature Steven asked for: GitHub-style task lists. Everything else works as in v1.03.

- **Task lists (new).** `- [ ] item` and `- [x] item` lines (also `[X]`, the `*` and `+` bullets, and indented / nested items) are task items.
  - **Preview:** the bullet and the brackets become one box glyph, then a space and the text (wrapped lines hang under the text, like other list items). An open task is glyph `$88` in yellow (the list-marker colour), a done task glyph `$F8` in green. Both glyphs already exist: the font's top 128 glyphs are the reversed copies of glyphs 0-127 that `video_init` makes, so `$88` is the reversed bullet `G_BULLET` (`$08`): a box with a round hole, and `$F8` is the reversed `x`: a box with an x cut out. No new font data and no PETSCII codes are involved (the editor uses its own ASCII font). As on GitHub, a box needs a space or the line end after `]`, and `-[ ]` (no space after the bullet) or `- [y]` stay ordinary text / bullets.
  - **Format > Task item, MEGA+5** (14th Format item, `CMD_TASK` = `$DB`). On each line the selection touches (or the cursor's line): a plain line gets `- [ ] ` in front, a bullet line gets `[ ] ` after its bullet, and a task line ticks (`[ ]` to `[x]`) or unticks (`[x]` / `[X]` to `[ ]`) its box. So the one shortcut adds, ticks and unticks; each press is one undo step (undo / redo checked in Xemu).
  - **Why MEGA+5:** every letter already had a MEGA job (A-I, K, L, N-R, U-Z commands; J, M, S, T Format items), and MEGA+1 / 2 / 3 are the headings and MEGA+4 is 80/40. MEGA+5 gives `$98` (the MEGA table in `matrix_to_ascii.vhdl`, the same in Xemu's `input_devices.c`), which the editor did not use. MEGA+6 to MEGA+9 (`$99`, `$9A`, `$9B`, `$92`) stay free. **VERIFY** item 22: MEGA+5 on the physical keyboard.
  - **Editor:** the editor has no Markdown syntax colouring (all text is the theme's text colour), so task lines look like any other text there; there is nothing to colour differently.
  - **Help page 3** lists `MEGA+5 task item` and `MEGA+5 on a task ticks/unticks [x]`; `README.md` and the user's manual (3.1 shortcuts, new 3.2 Task lists, Chapter 4 Preview) describe it.
  - **Cost:** the task code is small by design: `task_line()` copies the start of the line into a 48-byte buffer and works with 8-bit indexes, and the Format loop that prefixes lines is shared with the other prefix items (a first version with 32-bit positions was about 1,100 bytes and overflowed the menu overlay). Task lists add 490 bytes to the PRG: menu overlay +689 bytes (`task_line` 508), Preview overlay +128, UI overlay (Help text) +57; the menu overlay frame grows from 50 to 104 bytes (the line buffer).

- **M1: ZX0 store compression.** `tools/packstore.py` now packs the overlay/font store with ZX0 (format v2, Einar Saukas' optimal compressor, BSD-3-Clause, `https://github.com/einar-saukas/ZX0`, pinned to commit `ecde3a2` and built by `build.sh`; it is not stored in this repo). `store_unpack` in `sys.s` is a new 45GS02 ZX0 v2 decoder (314 bytes, moved to the resident `$A000` region; the v1.01 LZ decoder was 193 bytes of low code) and unpacks to bank 1 `$12000` exactly as before. The build checks the round trip with a Python decoder that follows the same steps as the assembly and writes the expected bank-1 image (`<prg>.store.bin`); `v1_full_test.py` and `v104_test.py` compare bank 1 in Xemu with it byte for byte after `DLOAD`/`RUN`. The `MMZ` magic, the second-`RUN` guard and the `$F6FF` limit are unchanged. On its own, M1 took the packed store from 16,061 to 12,503 bytes.
- **M3: redraw only the changed row.** When a key only changes the row the cursor is on (typing a character other than RETURN, DEL / backspace that doesn't join lines, INST/DEL forward that doesn't remove a line end, no selection, no Mark), `redraw()` draws just that row (text, colours, line-number gutter) and the status bar. It first checks that the row still starts at the same place and that the next row starts where it did, shifted by the change in text length; if the wrap changed, the window scrolled, a selection is shown, the columns or the gutter changed, or a window / menu / mouse action ran, it falls back to the full redraw. The row drawing is one `noinline` helper (`draw_row()`) shared by both paths. Closing Preferences, the file selector or Help always forces a full redraw (a bug found while testing: the first build could leave pieces of a closed window on screen).
- **M4: faster `line_start()`.** Finding the start of a line (HOME, cursor up/down, Go to line, the redraw's top row) used to read the text one byte at a time through the cache; it now reads 256-byte blocks back by DMA and scans them with an 8-bit loop. With the cursor 4,026 characters into a paragraph, HOME is instant in Xemu.
- **M2: `-fnonreentrant` on the Preview, UI and Format/menu overlays** (`preview.c`, `ui.c`, `format.c`, `menus.c`; no function in them recurses or is called back from resident code while another of them runs. `files.c` stays reentrant: its frames, 280 bytes, would not fit in 256 and it saved only 24 bytes). Their local variables move from the soft stack into a static frame, which removes the stack-pointer code from every function: Preview 375 bytes smaller, UI 328, menus 326. The frames can't use the scarce `$1600-$1DFF` variable region, so each overlay gets its own frame at `$1F00-$1FFF` (only one overlay is in the window at a time, so the three frames overlap: Preview 55, UI 204, menus 50 bytes). The MEGA65 User's Guide memory chapter lists `$1F00-$1FFF` as free for programs that do not use the BASIC bitmap graphics system, and none of these overlays keeps anything in its frame between calls. `ld/link.ld` checks each frame fits in 256 bytes and that the variables still end below the Hyppo page at `$1E00`. **VERIFY** item 18 covers KERNAL/DOS use of the page on real hardware. M2 costs about 120 bytes of packed store (the smaller code packs less well) for 1,029 bytes of overlay space.
- **Version strings:** `1.04` on the loading screen, status bar, About and Help.
- **Test-only hooks:** `build.sh` passes `MM_CFLAGS` (empty for a release) so `MM_CFLAGS=-DMM_BENCH bash build.sh` builds the typing benchmark (`tests/xemu/bench_typing.py`). Release builds don't contain it.

### v1.04 memory map, before and after

"Tier 2" is the v1.04 build before task lists (the first PR #4 build); "v1.04" is the final build.

| Item | v1.03 | Tier 2 | v1.04 (final) | v1.03 to v1.04 |
|---|---|---|---|---|
| PRG size | 53,956 bytes (`$2001-$F2C2`) | 50,658 bytes (`$2001-$E5E0`) | 51,148 bytes (`$2001-$E7CA`) | -2,808 bytes |
| Room before `$F6FF` (DLOAD limit) | 1,085 bytes | 4,383 bytes | 3,893 bytes | +2,808 bytes |
| Low code end / free before `$9E00` | `$9A9B` / 868 bytes | `$9AE1` / 798 bytes | `$9A9E` / 865 bytes | -3 bytes |
| Resident high code end / free before `$B800` | `$B405` / 1,018 bytes | `$B491` / 878 bytes | `$B449` / 950 bytes | -68 bytes |
| `.ovp` Preview overlay | 5,826 bytes (318 free) | 5,451 bytes (693 free) | 5,579 bytes (565 free) | -247 bytes |
| `.ovu` UI overlay | 5,655 bytes (489 free) | 5,327 bytes (817 free) | 5,384 bytes (760 free) | -271 bytes |
| `.ovx` file selector | 2,550 bytes | 2,550 bytes | 2,550 bytes | 0 |
| `.ovm` menus + Format | 5,360 bytes (784 free) | 5,034 bytes (1,110 free) | 5,723 bytes (421 free) | +363 bytes |
| Store image (unpacked) | 20,415 bytes | 19,386 bytes | 20,260 bytes | -155 bytes |
| Store in the PRG (packed, with `MMZ`) | 16,061 bytes (LZ) | 12,623 bytes (ZX0) | 13,185 bytes (ZX0) | -2,876 bytes |
| Variables end / free before `$1E00` | `$1C9F` / 352 bytes | `$1CAB` / 340 bytes | `$1CAB` / 340 bytes | -12 bytes |
| Overlay frames at `$1F00` (overlapping) | none | Preview 55, UI 204, menus 50 bytes | Preview 56, UI 204, menus 104 bytes | new |
| Zero page used | 110 bytes | 110 bytes | 110 bytes | 0 |

The low and high code sizes move by tens of bytes between builds even where the code did not change: with full LTO the linker re-decides which globals live in zero page, which changes the size of the code that uses them.

### v1.04 typing speed (Xemu, measured)

`tests/xemu/bench_typing.py` on test builds with the benchmark hook (`MM_CFLAGS=-DMM_BENCH`; v1.03 = main `e20c87f` + the same hook). The hook feeds keys straight to the editor (sounds off) and redraws after each one, counting video frames on `$D7FA` (CPU:FRAMECOUNT, PAL 50 Hz, 20 ms a frame). Short lines: 4 rounds of 40 keys; paragraph: 40 keys at the end of one 4,000-character paragraph. These are Xemu numbers (**VERIFY** item 21).

| Case | v1.03 | v1.04 | Speed-up |
|---|---|---|---|
| 80 col, typing in a short line (line numbers off / on) | 3.50 / 3.50 ms per key | 1.00 / 0.88 ms per key | about 3.5x |
| 80 col, DEL in a short line (off / on) | 3.50 / 3.50 ms | 1.00 / 1.00 ms | 3.5x |
| 40 col, typing in a short line (off / on) | 2.88 / 3.00 ms | 1.00 / 1.00 ms | about 3x |
| 40 col, DEL in a short line (off / on) | 3.00 / 3.12 ms | 1.00 / 1.00 ms | about 3x |
| 80 col, typing at the end of a 4,000-character paragraph | 93.5 ms | 14.5 ms | 6.4x |
| 80 col, DEL at the end of the paragraph | 94.0 ms | 14.5 ms | 6.5x |
| 40 col, typing at the end of the paragraph | 132.0 ms | 33.0 ms | 4.0x |
| 40 col, DEL at the end of the paragraph | 98.0 ms | 20.0 ms | 4.9x |

The v1.04 column is the Tier 2 build; the final build with task lists measured the same in every case (80 col, line numbers on, typing: 8 frames instead of 7, 1.00 ms per key; logs `bench-v104-final.txt` and `bench-v104-tasks.txt`). Short-line numbers are close to the 1-frame resolution of the counter (8 frames per 160 keys). In the long paragraph most of the remaining time is finding the top row and the cursor row, not drawing.

### v1.04 tests

Xemu `20260129235930-master`, Steven's ROM `V999422` (ROM kept outside the repo), against the final 51,148-byte PRG (with task lists):

| Suite | Result |
|---|---|
| `tests/xemu/v104_test.py` (new: ZX0 store, single-row redraw, reflow, windows, long paragraphs, task lists) | 179 passed, 0 failed |
| `tests/xemu/v103_test.py` (SHIFT selection, Format shortcuts incl. Task item, Help window) | 163 passed, 0 failed |
| `tests/xemu/v101_test.py` (v1.01 + v1.02) | 100 passed, 0 failed |
| `tests/xemu/v1_full_test.py` (v1.0 features, bank-1 store check) | 78 passed, 0 failed |
| `tests/xemu/stage1_test.py` (Stage 1 regression) | 59 passed, 0 failed |
| `tests/xemu/stage2_test.py` (Stage 2 regression) | 90 passed, 0 failed |
| **Total** | **669 passed, 0 failed** |

`v104_test.py`, `v101_test.py`, `v1_full_test.py`, `stage1_test.py` and `stage2_test.py` ran in parallel on separate Xvfb displays (starts 25 s apart); `v103_test.py` ran on its own afterwards. (In the Tier 2 run, with all six in parallel, `v103_test.py` once stalled waiting on Xemu's monitor socket after 87 passing checks; run alone it passed. The Tier 2 build passed 629 / 629: v104 139, v103 163, v101 100, v1_full 78, stage1 59, stage2 90; that stalled log is kept as `tier2/logs/v103-test-log-hung-run1.txt` in the artifacts folder.)

Logs and screenshots: `/workspace/mega-markdown-v1-20261126/v1.04/`. New suite `tests/xemu/v104_test.py`: the bank-1 store byte-identical to the build's `store.bin`; typing, DEL and INST/DEL in 80 and 40 columns with line numbers off and on, checked as single-row redraws (a marker character poked into another row must survive) with the whole screen (characters, colours and the gutter) compared with a Python model of the word wrap; edits that change the wrap (reflow) and RETURN falling back to a full redraw with no leftovers; SHIFT selection, Preview, Preferences, the file selector and Help, then typing again with a clean screen; long paragraphs (4,000+ characters, typing at the end, HOME). Task lists (section 5, 40 checks): the Preview boxes (glyph, colour, column, text position) for `-`, `*`, `+`, `[x]`, `[X]` and nested items, and non-tasks (`- [y]`, `-[ ]`) in 80 and 40 columns; MEGA+5 adding the prefix, ticking and unticking, on bullets, indented tasks and a 3-line selection; undo / redo; Format > Task item and its menu row; Help page 3; a floppy save / load round trip that previews with both boxes. `v103_test.py` now expects 14 Format items (Task item, MEGA+5). The other suites only changed their version strings to `1.04`, and `v1_full_test.py` unpacks the store with `packstore.decompress`. `xm.py` now also stops the `uartmon` Xemu it started if a run times out.

## v1.03: SHIFT + cursor selection, Format shortcuts

- **SHIFT + cursor keys select text.** SHIFT + RIGHT / LEFT / DOWN / UP put the selection anchor at the cursor (if nothing is selected) and move the cursor, so the selection grows and shrinks; it is drawn reversed with yellow colour RAM and the status bar shows `SEL`. Cursor keys without SHIFT clear a SHIFT selection (and the selections Find and the Format placeholders make) and move as usual; a **Mark** selection (CTRL/MEGA+K) still grows with the plain cursor keys, as before. Copy, Cut, Paste, DEL / INST, typing and all Format commands use the selection (one undo step each).
  - **How the MEGA65 sends the keys** (`matrix_to_ascii.vhdl`, User's Guide keyboard appendix, and logged in Xemu by `v103_test.py` with the CPU stopped): the C65 cursor LEFT and UP keys are sent as **right SHIFT + cursor RIGHT / DOWN** on the matrix. So the typing queue (`$D610`) and MODKEY (`$D60A` bits 0-1) give:

    | Key | `$D610` | `$D60A` & 3 | `$D60F` (while down) |
    |---|---|---|---|
    | LEFT | `$9D` | `$02` (the built-in right SHIFT) | `$01` |
    | RIGHT | `$1D` | `$00` | `$00` |
    | UP | `$91` | `$02` | `$02` |
    | DOWN | `$11` | `$00` | `$00` |
    | left SHIFT + LEFT | `$9D` | `$03` | `$01` |
    | left SHIFT + RIGHT | `$9D` | `$01` | `$00` |
    | left SHIFT + UP | `$91` | `$03` | `$02` |
    | left SHIFT + DOWN | `$91` | `$01` | `$00` |

    `$D611` (held now) mirrors the same bits while the keys are down and is `$00` once they are up. So `$9D` / `$91` alone can't tell plain LEFT / UP from SHIFT + RIGHT / DOWN; `editor.c` `shift_sel()` decides from the event's MODKEY: `$01` (left SHIFT only) = select right / down; `$03` = select left / up, unless `$D60F` says the left / up key is up while the matrix (`$D614 = 0`, `$D613` bit 2 / 7) shows cursor right / down down (right SHIFT + RIGHT / DOWN in Xemu, which reports host right SHIFT as both bits); `$02` = plain LEFT / UP, unless the C65 left / up key is up (`$D60F`), the matrix cursor right / down key is down and right SHIFT is held (`$D611` bit 1): right SHIFT + RIGHT / DOWN on a real keyboard. `$1D` / `$11` with a SHIFT bit select right / down. Plain LEFT and UP therefore never select. Limitation: **right SHIFT + LEFT / UP** can't be told from plain LEFT / UP (both are just the right SHIFT bit), so they move without selecting: use the left SHIFT for those two.
- **MEGA+key shortcuts for every Format item**, shown right-aligned in the Format menu with the single-colour MEGA glyph (all drop-down boxes are one column wider, so the longest label has 2 spaces before its shortcut):

  | Format item | Shortcut | Key code / test |
  |---|---|---|
  | Heading 1 | MEGA+1 | `$81` (MEGA+0 gives `$81` too) |
  | Heading 2 | MEGA+2 | `$95` |
  | Heading 3 | MEGA+3 | `$96` |
  | Bold | MEGA+B | `$C2` (since Stage 2) |
  | Italic | MEGA+I | `$C9` (since Stage 2) |
  | Inline code | MEGA+T | `$D4` |
  | Code block | MEGA+M | `$CD` |
  | Bullet list | MEGA+* | `*` + MEGA bit |
  | Numbered list | MEGA++ | `+` + MEGA bit |
  | Blockquote | MEGA+@ | `@` + MEGA bit |
  | Link | MEGA+J | `$CA` |
  | Image | MEGA+S | `$D3` |
  | Horizontal rule (new item) | MEGA+- | `-` + MEGA bit |

  The letters and digits were the free MEGA codes (MEGA+4 is 80/40, MEGA+A-I, K, L, N-R, U-Z are taken; MEGA+H is a second Replace key). `*`, `+`, `@` and `-` type the same character with or without MEGA, so taking them with the MEGA bit loses nothing; MEGA+. (`|`), MEGA+: / ; (`{` `}`), MEGA+, (`~`), MEGA+/ (`\`), MEGA+= (`_`) and MEGA+left-arrow (`` ` ``) keep typing their characters. Each shortcut runs the same `format_ov()` code as the menu item: one undo step, wrapping / prefixing the selection.
- **Horizontal rule** (new Format item): `---` on a line of its own after a blank line (so it isn't read as a heading underline); the cursor goes below it.
- **Help** has 3 pages (`HELP 1/3`); page 3 lists the selection keys and the Format shortcuts. **Help is a floating window** (Tier 1 pass below), like Preferences and the file selector: a 23-row frame on rows 1-23, 44 wide and centred in 80 columns (the editor text stays visible on both sides), the full 40 in 40 columns. Each page's first line is the frame title (page 2 got a `HELP 2/3` title), 21 text rows sit inside; any key turns the page and the editor is redrawn when Help closes. About uses the same window over the loading screen.
- **Tier 1 optimization pass** (from the v1.03 optimization review; every number measured on the build):
  - **Row-offset table** `row_off[25]` (`video.c`, filled by `set_mode()`): `row_off[y] = y * cols` replaces 35 `y * cols` row-address multiplies (16- and 32-bit) in the editor, menus, windows, preview and status bar. `__mulsi3` (109 bytes) is gone and no row address needs a software multiply. Cost: 50 bytes of variables.
  - **No modulo:** the three `%` operations (menu item / menu wrap, autosave minute wrap) are compares, so `__umodhi3` (157 bytes) is gone.
  - **`redraw()` reads `rowbuf`:** `next_row()` already DMA-reads each screen row, so the redraw loop takes the characters from that buffer instead of about 1,840 `char_at()` calls (32-bit compares each) per full 80-column screen.
  - **Shared resident window helpers** (`menu.c`, hi code): `win_open()` (frame + title in the accent colour), `win_row()` (one padded row) and `win_inv()` (highlight bar), used by Preferences, the file selector and Help; `ui.c` `put_c` / `pw_text` now use the resident `cell()` / `draw_text_at()`.
  - Result (v1.03 before the pass -> final): low code 475 -> **868 bytes free**; `.ovu` 93 -> **489 bytes free** with Help windowed; `.ovx` 3,201 -> 3,594 free; hi code 1,467 -> 1,018 free (the shared helpers); PRG 53,927 -> 53,956 bytes.
- **Memory: a fourth overlay and a tighter PRG.** The drop-down menus (`menus.c`, new), the Format code and the MEGA+cursor jumps moved into a new menu overlay (`.ovm`); the menu tables stay resident. The file-selector overlay now holds only the file selector. Because the hi region was padded to `$B800` in the PRG, the compressed store now starts right after the resident hi code (`__hi_end`, `TRIM(hi)` in `ld/link.ld`; `store_unpack` and `main()` find the magic there), so free hi space is no longer wasted. The font is first in the store image (its address must stay 16-bit) and the overlays are found by offset (`__ov?_off`), because the store image now runs past `$FFFF`. The store copy in bank 1 grew to `$12000-$172CD` (`$16FBE` after the Tier 1 pass), so the file-browser list moved from `$17000` to **`$18000`**.

### v1.03 tests

Xemu `20260129235930-master`, Steven's ROM `V999422` (ROM kept outside the repo), against the final 53,956-byte PRG (after the Tier 1 pass and the Help window):

| Suite | Result |
|---|---|
| `tests/xemu/v103_test.py` (v1.03: raw key registers, SHIFT selection, Format shortcuts, menu display, version, overlays, Help window) | 163 passed, 0 failed |
| `tests/xemu/v101_test.py` (v1.01 + v1.02) | 100 passed, 0 failed |
| `tests/xemu/v1_full_test.py` (v1.0 features) | 78 passed, 0 failed |
| `tests/xemu/stage1_test.py` (Stage 1 regression) | 59 passed, 0 failed |
| `tests/xemu/stage2_test.py` (Stage 2 regression) | 90 passed, 0 failed |
| **Total** | **490 passed, 0 failed** |

Logs and screenshots: `/workspace/mega-markdown-v1-20261126/v1.03/`. Test changes for v1.03: help now has 3 pages (stage 1/2 and v1.0 suites page through 3), the version strings are `1.03`, and `v1_full_test.py` finds the compressed store at `__hi_end`. The Tier 1 pass added 35 Help-window checks to `v103_test.py` (frame corners / sides / colours and title on all 3 pages in 80 and 40 columns, text placement, editor text visible around the window, clean redraw and status bar after closing); the first v1.03 build passed 455 / 455 before the pass.

## v1.02: MEGA+cursor keys, file selector window, line numbers

- **MEGA+cursor keys (replacing v1.01's CTRL+cursor keys).** MEGA+RIGHT / MEGA+LEFT jump a word forward / back, MEGA+DOWN / MEGA+UP to the end / top of the document; in the preview MEGA+UP/DOWN go to the top / last page and MEGA+LEFT/RIGHT page up / down. CTRL+cursor keys no longer jump (CTRL+Q still quits).
  - How the keys are read (checked in Xemu by logging `$D610` / `$D60A` / `$D611` for each key): MEGA is **bit 3 (`$08`)** of MODKEY (`$D60A`, and of `$D611`), not bit 5 (`$20` is NO SCROLL). With MEGA held the typing queue gives **`$ED` for cursor right and `$EE` for cursor down**; cursor left / up add the right-SHIFT bit (`$D60A = $8A`), as on the C65 matrix. `$ED`/`$EE` are also the About / New menu command codes, so the MEGA+cursor check runs before the menu-code filter and needs the MEGA bit in MODKEY.
- **File selector as a window.** File > Open... / Save as... show the list in a framed window centred over the editor, like Preferences: 56 x 18 in 80 columns (rows 3-20), 38 x 18 in 40. Title `OPEN FILE` / `SAVE AS` in the frame, the header `FLOPPY (UNIT 8)` / `SD CARD` with `[.md only: On/Off]` (same column for both drives), 13 file rows with the highlight bar inside the frame, and the key hint (`UP/DOWN choose  RETURN open  M .md only  ESC cancel`; `UP/DN RETURN open M .md only ESC` in 40 columns; Save as on the floppy: `UP/DOWN  RETURN save  N new name  M .md only  ESC`). The text stays visible around it and is redrawn when the window closes (ESC, a file, or N + a new name).
- **Line numbers (Preferences, Off by default).** New item 14 `Line numbers: Off / On`, saved in `MM.CFG` (now 15 bytes; a 14-byte `MM.CFG` from v1.0 / v1.01 still loads, with line numbers Off). When On, a 5-column gutter (4-digit right-aligned number + a space, in the theme's menu / frame colour) shows the logical line number on the first screen row of each line and stays blank on wrapped rows. Word wrap, the cursor, selection, Go to line and mouse clicks use the 75-column (35 in 40 columns) text area. It changes live behind the Preferences window over the editor. Numbers past 9,999 show their last 4 digits.
  - How: `redraw()` sets `gut` (0 or 5) and `tw` (`cols - gut`) from `prefs.lnum`; `next_row()` wraps at `tw`. The first row's number is `cur_line` minus the line ends between the top row and the cursor (`nl_before_gap()`, one DMA pass over at most a screenful), then a 4-digit decimal counter steps on each line end, so drawing needs no division.
- **Memory.** The low region was full, so `put_u32()` now converts by repeated subtraction and the 432-byte 32-bit division routine (`__udivmodsi4`) is gone; the gutter helpers live in the `$A000` region (`noinline`, so LTO keeps them there).
- **Test harness:** screenshots use one temporary file per X display, so the four suites can run in parallel on separate Xvfb displays (`MM_NOKILL=1`).

### v1.02 tests

Xemu `20260129235930-master`, Steven's ROM `V999422` (ROM kept outside the repo), against the final 53,261-byte PRG:

| Suite | Result |
|---|---|
| `tests/xemu/v101_test.py` (v1.01 + v1.02: MEGA+cursor keys, file selector window, `.md only`, glyph, About, sounds, Prefs window, line numbers) | 100 passed, 0 failed |
| `tests/xemu/v1_full_test.py` (v1.0 features, MM.CFG 15 bytes with line numbers) | 78 passed, 0 failed |
| `tests/xemu/stage1_test.py` (Stage 1 regression) | 59 passed, 0 failed |
| `tests/xemu/stage2_test.py` (Stage 2 regression) | 90 passed, 0 failed |
| **Total** | **327 passed, 0 failed** |

Logs and screenshots: `/workspace/mega-markdown-v1-20261126/v1.02/`.

## v1.01: quality-of-life update

- **CTRL+cursor keys.** CTRL+RIGHT jumps to the start of the next word, CTRL+LEFT to the start of the word before (letters, digits, `_` and bytes above 127 make up words; spaces, punctuation and line ends are skipped). CTRL+DOWN jumps to the end of the document and CTRL+UP to the top. In the preview, CTRL+UP/DOWN go to the top / last page.
  - How the keys are read: with CTRL held, the MEGA65 typing queue gives `$9D` for cursor right and `$91` for cursor down, the same codes as SHIFT (`matrix_to_ascii.vhdl` CTRL table, as mirrored in Xemu's `input_devices.c`). Cursor left and up are right SHIFT + cursor right / down on the C65 matrix (User's Guide, keyboard appendix). So `get_key()` now keeps **MODKEY (`$D60A` bits 0-6, "modifier keys held during the event")** with each key, and CTRL + `$9D`/`$91` with a SHIFT bit means left / up, without it right / down. CTRL+Q stays `$11` and still quits.
- **`.md only` filter** in the File Open / Save as browser (floppy and SD card): **M** toggles it, the header shows `[.md only: On/Off]`, the bottom bar shows the M key, and the setting lasts for the session. RETURN on a filtered list opens the right file.
- **Single-colour MEGA key glyph** in the menus (font slot 1): two mirrored halves, full height at the outer edges, sloping in to a 1-pixel gap in the middle, on rows 0-6 like the capitals (`$82 $C6 $EE $EE $EE $EE $EE $00`). It is drawn in one colour (light blue). The shape was drawn from the description of Steven's reference image (**VERIFY** against the original).
- **About page:** `retroCombs.com` added; version `1.01` on the loading screen, About page, status bar and help. The loading-screen strips stay balanced around the longer title.
- **SID sounds On by default** (still in Preferences and `MM.CFG`; an `MM.CFG` saved with sounds Off keeps them off).
- **Preferences is a framed window** (48 x 18 in 80 columns, 38 x 18 in 40) over the editor or the preview, which stay visible around it. The key hint (and the "saved" message) are inside the window, so the status bar stays visible. ESC closes it and the editor or preview comes back as it was (the preview resumes at the same scroll position). Live updates: changing the editor theme over the editor redraws the editor in the new colours behind the window; changing the preview theme over the preview swaps the theme colours in colour RAM behind the window; status bar items change live over the editor. In the preview, **P** (or CTRL+P / MEGA+P) opens the window.
- **Compressed overlay store (memory).** The v1.01 code did not fit: the overlay store would have ended 653 bytes past `$F6FF`, the top of what `DLOAD` loads. `tools/packstore.py` now compresses the store image (a small LZ: literal runs and 16-bit-offset matches, checked by a round trip at build time) behind the magic `MMZ` at `$B800`; `store_unpack` in `sys.s` (45GS02 `[zp],z` 32-bit pointers, about 150 bytes) unpacks it to bank 1 at `$12000` at start-up. The PRG got smaller (52,745 bytes) and has 2,296 bytes of room before `$F6FF`. A second `RUN` without reloading is still safe: the magic is cleared after unpacking, and the build checks that no overlay starts with `MMZ`.
- **Compiler workaround:** a C version of the unpacker was miscompiled by this llvm-mos build (the loop's 16-bit output counter was incremented in the wrong zero-page register, so it never advanced and start-up hung); that is why the unpacker is in assembly. Functions called once from `main()` (`ctrl_move`) are marked `noinline` so LTO doesn't pull them from the `$A000` region into the full low region.

### v1.01 tests

Xemu `20260129235930-master`, Steven's ROM `V999422`: `v101_test.py` 57 passed, `v1_full_test.py` 76 passed, `stage1_test.py` 59 passed, `stage2_test.py` 90 passed: **282 passed, 0 failed** (logs in `/workspace/mega-markdown-v1-20261126/v1.01/`).

## What v1.0 adds over Stage 2

- **One `.prg` with overlays** (memory map below). It loads with a single `DLOAD` + `RUN` (or Xemu `-prg`) and fits in a Freezer slot.
- **Loading screen:** MEGA65 start-screen rainbow strips (red, orange, yellow, green, light blue, purple), 4 characters per colour and 3 rows high, mirrored on both sides of `MEGA#Markdown v1.0` in 80 columns (1 per colour in 40). Below the title: `Published by retroCombs Media, LLC`, `Copyright (C) 2027 retroCombs Media, LLC - MIT License` and `Press any key...`. It shows at start-up (any key, or about 4 seconds; it can be turned off in Prefs) and from Help > About.
- **Preferences** (Prefs > Preferences...): editor theme (Classic MEGA65 Blue is the default; also Dark Charcoal, Retro Amber, Retro Green), a separate preview theme, LF/CRLF line endings, autosave on/off and interval (1-30 minutes, default 5), SID sounds, the loading screen, and an On/Off toggle for each status item (date, clock, counts, line/col, file name, autosave). Saved as `MM.CFG` (14 bytes, SEQ) on drive 8 and read at start-up. Prefs > Next theme cycles the themes.
- **Status bar:** the date (`26-NOV-2026`) and clock (`HH:MM`) from the RTC (`$FFD7110-$FFD7115`, BCD, per `iomap.txt`), refreshed every minute, plus the autosave indicator `AS` (`AS HH:MM` after an autosave, in 80 columns).
- **File menu:** New, Open..., Save, Save as..., then the Stage 2 floppy and SD items and Quit. The browser lists the floppy directory (KERNAL `$`) or the SD card root (Hyppo `opendir`/`readdir`/`closedir`, traps `$12`/`$14`/`$16`), highlights `.md` files, and handles UP/DOWN/RETURN/ESC. On the floppy, Save as... with **N** takes a new name. Saves and loads use the chosen name.
- **Unsaved-changes prompt** `UNSAVED CHANGES: [S]AVE [D]ISCARD [C]ANCEL` before New, Open and Quit. It replaces Stage 2's "press ESC twice".
- **Line endings:** with CRLF, floppy and SD saves write `CR LF`. Loads always drop `CR`.
- **Autosave + crash recovery:** when the text is unsaved and the interval has passed, the text is copied to Attic RAM (`$8000100`, with a header `MMR1` + length + flag at `$8000000`). On the next start the editor offers `RECOVER n BYTES FROM LAST TIME? Y/N`. Save, load, New and Quit mark the copy clean.
- **SID sounds** (off by default): a menu click, a typing tick and a save chime on SID 1 (`$D400-$D418`). When sounds are off, nothing is written to the SID.

## Memory map (v1.04 build)

| Region | Range | Used | Free |
|---|---|---|---|
| BASIC header + low code + rodata + `.data` image | `$2001-$9A9E` | 31,390 bytes (`.text` 29,837, `.rodata` 1,464, `.data` 55, `.zp.data` 12, header 22) | 865 bytes before `$9E00` |
| Soft stack | `$9E00-$9FFF` | 512 bytes | - |
| Resident high code (`HI_CODE`: menu bar, frame, window helpers and mouse, menu tables, find/replace, status bar, line-number gutter, SHIFT selection and Format key checks, Stage 3 helpers, v1.04 ZX0 store unpacker) | `$A000-$B449` | 5,194 bytes | 950 bytes before `$B800` |
| **Compressed store in the PRG** (`MMZ` + ZX0 stream, right after the hi code) | `$B44A-$E7CA` | 13,185 bytes | **3,893 bytes before `$F6FF`** |
| **Overlay window** (code runs here, RAM while we run) | `$B800-$CFFF` | max 5,723 bytes (menus + Format) | 421 bytes |
| **Store image** (unpacked; offsets from `$B800`) | `$B800-$10723` | 20,260 bytes | 4,316 bytes before bank 1 `$18000` |
| - font (copied to `$5F000`) | image `$B800` | 1,024 bytes | |
| - `.ovp` Preview overlay | image `$BC00` | 5,579 bytes | 565 bytes |
| - `.ovu` UI overlay (Help window, About, loading screen, Prefs window, prompts) | image `$D1CB` | 5,384 bytes | 760 bytes |
| - `.ovx` file selector window | image `$E6D3` | 2,550 bytes | 3,594 bytes |
| - `.ovm` menus + Format + MEGA+cursor jumps (v1.03) + task items (v1.04) | image `$F0C9` | 5,723 bytes | 421 bytes |
| Variables (`.data/.bss/.noinit`) | `$1600-$1CAB` | 1,708 bytes | 340 bytes before `$1E00` (region ends `$1DFF`) |
| Hyppo transfer page (file name, dirent) | `$1E00-$1EFF` | - | - |
| Overlay call frames (v1.04, `-fnonreentrant`; one overlay at a time) | `$1F00-$1FFF` | max 204 bytes (UI) | 52 bytes |
| Store copy (overlays are DMA-copied from here) | bank 1 `$12000-$16F23` | | |
| File browser list (128 x 32 bytes) | bank 1 `$18000-$18FFF` (v1.02: `$17000`) | | |
| Text buffer, undo, clipboard, font, outline, sprites | banks 4-5 (as Stage 2) | | |
| Autosave recovery copy | Attic RAM `$8000000+` | | |

**PRG:** 51,148 bytes, `$2001-$E7CA` (v1.04 Tier 2 before task lists: 50,658 bytes, `$2001-$E5E0`; v1.03: 53,956 bytes, `$2001-$F2C2`; first v1.03 build before the Tier 1 pass: 53,927 bytes, `$2001-$F2A5`; v1.02: 53,261 bytes, `$2001-$F00B`; v1.01: 52,745 bytes, `$2001-$EE07`). BASIC 65 `DLOAD` loads a PRG anywhere in BASIC program text (`$2001-$F6FF`, User's Guide memory map) into bank-0 RAM, including the RAM under I/O (`$D000-$DFFF`) and under the KERNAL; the tests compare the PRG bytes in `$D000-$DFFF` and above after a real `DLOAD` and the unpacked bank-1 store byte for byte. `main()` first copies `.data` to `$1600` and unpacks the store. (v1.0 for comparison: 54,086 bytes, `$2001-$F344`, store copied uncompressed.)

## Bugs found and fixed in Stage 3

1. **`.data` was never initialized** (present since Stage 1). The linker script puts `.data` at `$1600`, but the llvm-mos Commodore start-up code has no copy step, so initial values (`mark = NO_MARK`, the mouse position, and the new preferences and file name) started as whatever was in RAM. `main()` now copies them from the PRG image.
2. **Overlay load addresses overlapped** (`AT>store` with a fixed VMA gave every overlay LMA `$B800`). They now use explicit `AT()` addresses, and `tools/packstore.py` writes each section at its load address and checks that it fits.
3. **Overlay objects were LLVM bitcode** (the llvm-mos driver defaults to LTO), so the linker's per-file rules didn't match. They're now built with `-fno-lto`.
4. **Hyppo transfer page moved from `$0100` to `$1E00`.** The 87-byte `readdir` dirent would have overwritten the bottom of the CPU stack page, which the KERNAL can also use.
5. **SID registers can't be read back** (Xemu returns `$FF`), so the test now uses a `snd_n` counter that `sound()` increments.
6. **Test harness:** `xm.py` can now leave other Xemu processes running (`MM_NOKILL=1`) and stops only its own process. Stage 1's quit test answers the new prompt with D, and Stage 2's File-menu check expects New on row 2.

## v1.0 test results (Xemu 20260129235930-master, Steven's ROM `V999422`, ROM kept outside the repo)

See the logs in `/workspace/mega-markdown-v1-20261126/v1.0/`.

All three suites were run against the final 54,086-byte PRG in Xemu with the MEGA65 ROM V999422 (26 Nov 2026):

| Suite | Result |
|---|---|
| `tests/xemu/v1_full_test.py` (v1.0 features) | 75 passed, 0 failed |
| `tests/xemu/stage1_test.py` (Stage 1 regression) | 59 passed, 0 failed |
| `tests/xemu/stage2_test.py` (Stage 2 regression) | 90 passed, 0 failed |
| **Total** | **224 passed, 0 failed** |

## VERIFY on real hardware

1. **DLOAD into `$D000-$F6FF`** on a real MEGA65 with ROM 920413. Checked in Xemu with Steven's ROM `V999422` (HW IEC test ROM, 2026-07-06). Confirm that a 54 KB PRG loads under I/O on a real KERNAL.
2. **Freezer slot:** freeze and resume with the editor running (the store copy in bank 1 and the overlays are in chip RAM, so they should come back; the Attic RAM recovery copy does not, by design).
3. **Bank 1 `$12000-$18FFF`** (BASIC arrays/strings; v1.03 adds `$18000-$18FFF` for the file list) used while we run: after quitting to BASIC, use `NEW`/`CLR` before running another BASIC program.
4. **RTC** date and clock on R3/R4/R5/R6 boards (I2C RTC mirrored at `$FFD7110`). The hours mask `& $3F` assumes 24-hour mode.
5. **Attic RAM recovery** after a real reset (Attic RAM is HyperRAM/SDRAM; Nexys boards have none, so recovery is silently skipped).
6. **SID sounds:** check by ear (Xemu tests can only check that `sound()` ran).
7. **CRLF and `MM.CFG` on a real 1581 or the internal drive** (checked byte for byte on D81 images only).
8. **SD browser:** `readdir` on a real FAT32 card with long file names (names over 16 characters are skipped).
9. From Stage 2: 1351 mouse movement, sprite bar alignment on real VIC-IV/HDMI, and `etherload` flags.
10. **v1.02 MEGA+cursor keys on the real keyboard:** that the typing queue gives `$ED` / `$EE` for MEGA + cursor right / down with the MEGA bit (`$08`) in MODKEY (`$D60A`), and a SHIFT bit for the dedicated cursor-left and cursor-up keys (checked in Xemu only, where the host Alt key is MEGA).
11. **v1.01 MEGA key glyph:** compare it with Steven's reference image on a real screen (designed from a description of the image).
12. **v1.01 store unpack at start-up** on real hardware: reading the compressed store under I/O and the KERNAL with 32-bit `[zp],z` pointers (checked byte for byte in Xemu after `DLOAD`), and how long it takes (it is instant in Xemu).
13. **v1.02 line numbers** on a real screen: the gutter colour (theme menu / frame colour) is easy to read in all four themes.
14. **v1.03 SHIFT + cursor keys on the physical keyboard:** that the dedicated LEFT / UP keys give `$9D` / `$91` with MODKEY `$02` and set `$D60F` bit 0 / 1, and that left SHIFT + each of the four cursor keys selects in the right direction (MODKEY `$03` for LEFT / UP, `$01` for RIGHT / DOWN). Checked in Xemu only (`v103_test.py` logs the registers).
15. **v1.03 right SHIFT + RIGHT / DOWN** on the physical keyboard: MODKEY `$02` like a plain LEFT / UP, told apart by `$D60F` (left / up key up), the matrix cursor right / down key (`$D614 = 0`, `$D613` bit 2 / 7) and `$D611` bit 1. Check that a quick tap of plain LEFT / UP never selects (if the hardware clears `$D60F` before the built-in right SHIFT bit when the key comes up, a very fast tap could be taken as right SHIFT + RIGHT). Right SHIFT + LEFT / UP moving without selecting is expected (documented).
16. **v1.03 MEGA+1 / 2 / 3, T, M, J, S, *, +, @, -** on the physical keyboard give the codes in the table above (MEGA+digits are the C65 colour codes `$81`, `$95`, `$96`).
17. **v1.03 bank 1 `$18000-$18FFF`** for the file list: that nothing else (Freezer, DOS) uses it while the editor runs.
18. **v1.04 overlay frames at `$1F00-$1FFF`** on real hardware: that the KERNAL, DOS and the Freezer leave the page alone while the editor runs, in particular during floppy I/O from the UI overlay (Preferences save to `MM.CFG`, the loading screen) while its frame is live. The User's Guide says the page is free unless BASIC bitmap graphics are used; checked in Xemu only.
19. **v1.04 ZX0 unpack at start-up** on real hardware: reading the packed store under I/O and the KERNAL and writing bank 1 (byte-identical in Xemu), and how long it takes (ZX0 decodes more slowly than the v1.01 LZ; it looks instant in Xemu).
20. **v1.04 single-row redraw** on a real screen: no flicker or leftover characters when typing fast in 80 and 40 columns, with line numbers on and off, and after closing Preferences, the file selector and Help.
21. **v1.04 typing speed:** the benchmark numbers are Xemu measurements (`$D7FA` frames); real-hardware timing may differ slightly.
22. **v1.04 MEGA+5** (Format > Task item) on the physical keyboard gives `$98` with the MEGA bit in MODKEY, as in `matrix_to_ascii.vhdl` and Xemu, and the task boxes (`$88`, `$F8`) read well on a real screen in all four preview themes.
