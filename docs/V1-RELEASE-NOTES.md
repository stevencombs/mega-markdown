# MEGA#Markdown v1.0 / v1.01 / v1.02 / v1.03: release notes

v1.03 built and tested on Nov 27, 2026 (build string `1.03`), on top of v1.02 (build string `1.02`), v1.01 (build string `1.01`) and v1.0 (build string `1.0`), built on Nov 26, 2026. Published by retroCombs Media, LLC. MIT License.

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

## Memory map (v1.03 build)

| Region | Range | Used | Free |
|---|---|---|---|
| BASIC header + low code + rodata + `.data` image | `$2001-$9A9B` | 31,387 bytes (`.text` 29,838, `.rodata` 1,464, `.data` 51, header 22) | 868 bytes before `$9E00` |
| Soft stack | `$9E00-$9FFF` | 512 bytes | - |
| Resident high code (`HI_CODE`: menu bar, frame, window helpers and mouse, menu tables, find/replace, status bar, line-number gutter, SHIFT selection and Format key checks, Stage 3 helpers) | `$A000-$B405` | 5,126 bytes | 1,018 bytes before `$B800` |
| **Compressed store in the PRG** (`MMZ` + LZ stream, right after the hi code) | `$B406-$F2C2` | 16,061 bytes | **1,085 bytes before `$F6FF`** |
| **Overlay window** (code runs here, RAM while we run) | `$B800-$CFFF` | max 5,826 bytes (Preview) | 318 bytes |
| **Store image** (unpacked; offsets from `$B800`) | `$B800-$107BE` | 20,415 bytes | 4,161 bytes before bank 1 `$18000` |
| - font (copied to `$5F000`) | image `$B800` | 1,024 bytes | |
| - `.ovp` Preview overlay | image `$BC00` | 5,826 bytes | 318 bytes |
| - `.ovu` UI overlay (Help window, About, loading screen, Prefs window, prompts) | image `$D2C2` | 5,655 bytes | 489 bytes |
| - `.ovx` file selector window | image `$E8D9` | 2,550 bytes | 3,594 bytes |
| - `.ovm` menus + Format + MEGA+cursor jumps (v1.03) | image `$F2CF` | 5,360 bytes | 784 bytes |
| Variables (`.data/.bss/.noinit`) | `$1600-$1C9F` | 1,696 bytes | 352 bytes before `$1E00` (region ends `$1DFF`) |
| Hyppo transfer page (file name, dirent) | `$1E00-$1EFF` | - | - |
| Store copy (overlays are DMA-copied from here) | bank 1 `$12000-$16FBE` | | |
| File browser list (128 x 32 bytes) | bank 1 `$18000-$18FFF` (v1.02: `$17000`) | | |
| Text buffer, undo, clipboard, font, outline, sprites | banks 4-5 (as Stage 2) | | |
| Autosave recovery copy | Attic RAM `$8000000+` | | |

**PRG:** 53,956 bytes, `$2001-$F2C2` (first v1.03 build before the Tier 1 pass: 53,927 bytes, `$2001-$F2A5`; v1.02: 53,261 bytes, `$2001-$F00B`; v1.01: 52,745 bytes, `$2001-$EE07`). BASIC 65 `DLOAD` loads a PRG anywhere in BASIC program text (`$2001-$F6FF`, User's Guide memory map) into bank-0 RAM, including the RAM under I/O (`$D000-$DFFF`) and under the KERNAL; the tests compare `$D000-$F00B` after a real `DLOAD` and the unpacked bank-1 store byte for byte. `main()` first copies `.data` to `$1600` and unpacks the store. (v1.0 for comparison: 54,086 bytes, `$2001-$F344`, store copied uncompressed.)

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
