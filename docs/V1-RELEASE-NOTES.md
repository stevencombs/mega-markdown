# MEGA#Markdown v1.0: release notes

Built and tested on Nov 26, 2026 (build string `1.0`). Published by retroCombs Media, LLC. MIT License.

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

## Memory map (v1.0 build)

| Region | Range | Used | Free |
|---|---|---|---|
| BASIC header + low code + rodata + `.data` image | `$2001-$9CDD` | 31.4 KB | 290 bytes before `$9E00` |
| Soft stack | `$9E00-$9FFF` | 512 bytes | - |
| Resident high code (`HI_CODE`: menus, find/replace, go to, outline, status bar, Stage 3 helpers) | `$A000-$B6BC` | 5,821 bytes | 323 bytes before `$B800` |
| **Overlay window** (code runs here, RAM while we run) | `$B800-$CFFF` | max 5,690 bytes (Preview) | 454 bytes |
| **Load-time store** (in the PRG: overlay images + font) | `$B800-$F343` | 15,172 bytes | 955 bytes before `$F6FF` |
| - `.ovp` Preview overlay | load `$B800` | 5,690 bytes | |
| - `.ovu` UI overlay (help, About, loading screen, Prefs, prompts) | load `$CE3A` | 4,454 bytes | |
| - `.ovx` file browser + Format overlay | load `$DFA0` | 4,004 bytes | |
| - font (copied to `$5F000`) | load `$EF44` | 1,024 bytes | |
| Stamp byte (`$5A` = store not yet copied) | `$F344` | 1 byte | |
| Variables (`.data/.bss/.noinit`) | `$1600-$1C6F` | 1,648 bytes | reserved region ends `$1DFF` |
| Hyppo transfer page (file name, dirent) | `$1E00-$1EFF` | - | - |
| Store copy (overlays are DMA-copied from here) | bank 1 `$12000-$15B43` | | |
| File browser list (128 x 32 bytes) | bank 1 `$17000-$17FFF` | | |
| Text buffer, undo, clipboard, font, outline, sprites | banks 4-5 (as Stage 2) | | |
| Autosave recovery copy | Attic RAM `$8000000+` | | |

**PRG:** 54,086 bytes, `$2001-$F344`. BASIC 65 `DLOAD` loads a PRG anywhere in BASIC program text (`$2001-$F6FF`, User's Guide memory map) into bank-0 RAM, including the RAM under I/O (`$D000-$DFFF`) and under the KERNAL. This was checked in Xemu by comparing `$D000-$F343` after a real `DLOAD`. `main()` first copies `.data` to `$1600` and the store to bank 1. The store is copied only when the stamp byte is `$5A`, so a second `RUN` without reloading is safe, because the window then holds an overlay rather than the store. Overlays are compiled without LTO, so their string literals land in the overlay too.

## Bugs found and fixed in Stage 3

1. **`.data` was never initialized** (present since Stage 1). The linker script puts `.data` at `$1600`, but the llvm-mos Commodore start-up code has no copy step, so initial values (`mark = NO_MARK`, the mouse position, and the new preferences and file name) started as whatever was in RAM. `main()` now copies them from the PRG image.
2. **Overlay load addresses overlapped** (`AT>store` with a fixed VMA gave every overlay LMA `$B800`). They now use explicit `AT()` addresses, and `tools/packstore.py` writes each section at its load address and checks that it fits.
3. **Overlay objects were LLVM bitcode** (the llvm-mos driver defaults to LTO), so the linker's per-file rules didn't match. They're now built with `-fno-lto`.
4. **Hyppo transfer page moved from `$0100` to `$1E00`.** The 87-byte `readdir` dirent would have overwritten the bottom of the CPU stack page, which the KERNAL can also use.
5. **SID registers can't be read back** (Xemu returns `$FF`), so the test now uses a `snd_n` counter that `sound()` increments.
6. **Test harness:** `xm.py` can now leave other Xemu processes running (`MM_NOKILL=1`) and stops only its own process. Stage 1's quit test answers the new prompt with D, and Stage 2's File-menu check expects New on row 2.

## Test results (Xemu 20260129235930-master, Steven's ROM `V999422`, ROM kept outside the repo)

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
