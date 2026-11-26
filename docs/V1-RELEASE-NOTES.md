# MEGA#Markdown v1.0 / v1.01: release notes

v1.01 built and tested on Nov 26, 2026 (build string `1.01`), on top of v1.0 (build string `1.0`, the same day). Published by retroCombs Media, LLC. MIT License.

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

TEST_RESULTS_V101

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

## Memory map (v1.01 build)

| Region | Range | Used | Free |
|---|---|---|---|
| BASIC header + low code + rodata + `.data` image | `$2001-$9DFC` | 32.0 KB | 3 bytes before `$9E00` (full: new code goes high or into an overlay) |
| Soft stack | `$9E00-$9FFF` | 512 bytes | - |
| Resident high code (`HI_CODE`: menus + frame, find/replace, go to, outline, status bar, Stage 3 helpers) | `$A000-$B6A4` | 5,797 bytes | 347 bytes before `$B800` |
| **Overlay window** (code runs here, RAM while we run) | `$B800-$CFFF` | max 5,819 bytes (Preview) | 325 bytes |
| **Compressed store in the PRG** (`MMZ` + LZ stream) | `$B800-$EE07` | 13,832 bytes | 2,296 bytes before `$F6FF` |
| **Store image** (unpacked; addresses the linker gives the overlays) | `$B800-$FC42` | 17,475 bytes | 957 bytes before `$FFFF` |
| - `.ovp` Preview overlay | image `$B800` | 5,819 bytes | |
| - `.ovu` UI overlay (help, About, loading screen, Prefs window, prompts) | image `$CEBB` | 5,499 bytes | |
| - `.ovx` file browser + Format + CTRL+cursor moves | image `$E436` | 5,133 bytes | |
| - font (copied to `$5F000`) | image `$F843` | 1,024 bytes | |
| Variables (`.data/.bss/.noinit`) | `$1600-$1C73` | 1,652 bytes | reserved region ends `$1DFF` |
| Hyppo transfer page (file name, dirent) | `$1E00-$1EFF` | - | - |
| Store copy (overlays are DMA-copied from here) | bank 1 `$12000-$16442` | | |
| File browser list (128 x 32 bytes) | bank 1 `$17000-$17FFF` | | |
| Text buffer, undo, clipboard, font, outline, sprites | banks 4-5 (as Stage 2) | | |
| Autosave recovery copy | Attic RAM `$8000000+` | | |

**PRG:** 52,745 bytes, `$2001-$EE07`. BASIC 65 `DLOAD` loads a PRG anywhere in BASIC program text (`$2001-$F6FF`, User's Guide memory map) into bank-0 RAM, including the RAM under I/O (`$D000-$DFFF`) and under the KERNAL; the tests compare `$D000-$EE07` after a real `DLOAD` and the unpacked bank-1 store byte for byte. `main()` first copies `.data` to `$1600` and unpacks the store. (v1.0 for comparison: 54,086 bytes, `$2001-$F344`, store copied uncompressed, stamp byte `$5A` at the end.)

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
3. **Bank 1 `$12000-$17FFF`** (BASIC arrays/strings) used while we run: after quitting to BASIC, use `NEW`/`CLR` before running another BASIC program.
4. **RTC** date and clock on R3/R4/R5/R6 boards (I2C RTC mirrored at `$FFD7110`). The hours mask `& $3F` assumes 24-hour mode.
5. **Attic RAM recovery** after a real reset (Attic RAM is HyperRAM/SDRAM; Nexys boards have none, so recovery is silently skipped).
6. **SID sounds:** check by ear (Xemu tests can only check that `sound()` ran).
7. **CRLF and `MM.CFG` on a real 1581 or the internal drive** (checked byte for byte on D81 images only).
8. **SD browser:** `readdir` on a real FAT32 card with long file names (names over 16 characters are skipped).
9. From Stage 2: 1351 mouse movement, sprite bar alignment on real VIC-IV/HDMI, and `etherload` flags.
10. **v1.01 CTRL+cursor keys on the real keyboard:** that MODKEY (`$D60A`) shows a SHIFT bit for the dedicated cursor-left and cursor-up keys together with CTRL (the User's Guide says they are right SHIFT + right / down on the C65 matrix; checked in Xemu only).
11. **v1.01 MEGA key glyph:** compare it with Steven's reference image on a real screen (designed from a description of the image).
12. **v1.01 store unpack at start-up** on real hardware: reading the compressed store under I/O and the KERNAL with 32-bit `[zp],z` pointers (checked byte for byte in Xemu after `DLOAD`), and how long it takes (it is instant in Xemu).
