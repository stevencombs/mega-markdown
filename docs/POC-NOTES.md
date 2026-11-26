# MEGA#Markdown proof of concept v0.1: notes

Status: proof of concept, built and tested on Nov 25, 2026. Everything marked **VERIFY** still needs checking on Steven's Xemu (with the real MEGA65 ROM) or on real MEGA65 hardware.

## Target versions (latest official releases, checked Nov 25, 2026)

- **MEGA65 ROM 920413** (stable). The official ROM changelog says it is the latest stable ROM, in release package v0.97, declared stable on April 27, 2025, and that it needs the v0.97 core or the Xemu "stable" build from April 23, 2025 or later. Source: [mega65-rom-public CHANGELOG.md](https://github.com/MEGA65/mega65-rom-public/blob/main/CHANGELOG.md)
- **ROM 920423** is the newest **beta** ROM in the same changelog. The POC targets the stable 920413; 920423 is untested (**VERIFY** if Steven runs the beta).
- **Core release 0.97** (commit `aaf4542`, May 1, 2025) and **0.97.2** (commit `03b24c6`, Sep 28, 2025, an R6A-only compatibility patch with no other changes). Both list **HYPPO 1.02, HDOS 1.03**, Freezer 0.40 and ROM 920413. Sources: [Release 0.97 wiki page](https://mega65.atlassian.net/wiki/spaces/MEGA65/pages/725024771/Release+0.97+-+10th+Anniversary+Edition), [Release 0.97.2 wiki page](https://mega65.atlassian.net/wiki/spaces/MEGA65/pages/725614593/Release+0.97.2+-+Bugfix+Release+for+the+MEGA65+R6A+board+revision), [mega65-core releases](https://github.com/MEGA65/mega65-core/releases)
- Toolchain: llvm-mos SDK **v23.4.0** (Oct 26, 2026) and mega65-libc commit `49f2f115` (Sep 18, 2025). Both are pinned in `build.sh`.

## Fixes after Steven's first Xemu test (Nov 25, 2026)

Steven's report: F3 (floppy save) locked up, the function keys other than the help key did nothing, and 40/80 would not switch. He sent a 384 KB chip RAM dump taken after the hang.

What the dump showed:
- **ROM: 920417, not 920413.** The dump holds `BASIC 65 V920417`, `ROM-V 920417` and `MEGA65 CBDOS 920417`. This is a beta ROM between the 920413 stable and the 920423 beta in the official changelog. **VERIFY** which ROM Steven means to use; the fixed build was tested on 920417.
- **Where it hung:** the whole CPU stack page (`$0100-$01FF`) was filled with one repeating frame holding `P=$35` (B flag set) and the return address `$CE28`, which means a BRK at `$CE26` was running again and again. The BRK vector at `$0316` is `$CE26`, inside the `$C000-$CFFF` KERNAL ROM area.
- **Root cause (confirmed):** the llvm-mos start-up code (`unmap-basic`) writes `$01=$3E` and `$D030=$44`. That unmaps the ROM at `$C000-$CFFF` (and BASIC at `$A000-$BFFF`). The KERNAL jumps into `$C000-$CFFF` code during OPEN, so it ran plain RAM (zeros, which are BRK). The BRK handler is in the same unmapped area, so it looped until the stack wrapped. The Open ROMs hang on the box had the same cause.
- **Editor state was fine:** the text buffer at `$40000` held Steven's 10 lines intact, and the status line read `NOTES.MD* L10 C1 40c`. The program never reached the drive status read, so it hung on the first KERNAL call (the scratch command).

Fixes in this build:
- **KERNAL mapping:** new `kernal_enter` / `kernal_leave` helpers in `src/sys.s` restore `$01=$3F` and `$D030=$64` (what BASIC had, and what llvm-mos itself restores on exit) around every floppy operation, then put the editor's mapping back.
- **C stack moved:** the stock llvm-mos `link.ld` puts the C soft stack at `$D000`, growing down into `$C000-$CFFF`, which the KERNAL ROM covers while it runs. `ld/link.ld` (used by `build.sh`) moves it to `$A000` and limits the program to `$2001-$97FF`.
- **Floppy load read nothing:** closing the command channel (15) makes CBM DOS close every file on the drive, and the old load closed it after OPEN. Load now keeps channel 15 open until the data file is closed. It also reads the drive status before clearing the document, so "62, FILE NOT FOUND" leaves your text alone.
- **Error paths:** if channel 15 will not open, the editor shows `DISK: NO DRIVE 8 (MOUNT A D81)` instead of carrying on. The save loop stops on a device or timeout status bit. **Not covered:** a hang inside the KERNAL itself, which the editor cannot time out. **VERIFY** with no D81 attached (Xemu on the box always has a default disk in drive 8, so this case could not be tested).
- **Keys without function keys:** every command now also has a CTRL key, and 40/80 also has MEGA+4. In Xemu, MEGA is the left Alt (Option on a Mac) key. The codes come from the `$D610` CTRL and MEGA tables in [matrix_to_ascii.vhdl](https://github.com/MEGA65/mega65-core/blob/development/src/vhdl/matrix_to_ascii.vhdl) and Xemu's copy in `targets/mega65/input_devices.c`, and none clash with an editing key:
  - Help: F1, F2 or CTRL+A
  - 80/40: F7, F8, CTRL+W or MEGA+4
  - Save floppy: F3 or CTRL+D
  - Load floppy: F4 or CTRL+L
  - Save SD: F5 or CTRL+B
  - Load SD: F6 or CTRL+R
- **Function keys:** the editor reads the hardware typing queue at `$D610`, not the KERNAL, so BASIC's KEY macros cannot get in the way. That queue gives `$F1`-`$FE` for F1-F14 with any ROM. The fixed build reads F1, F3, F4 and F7 correctly in Xemu 20260129235930 with ROM 920417. Best explanation for the original report (**hypothesis**): macOS treats F1-F12 as brightness and media keys unless you hold fn or turn on "Use F1, F2, etc. keys as standard function keys", so some keys never reached Xemu. The F3 hang then stopped everything else. The CTRL keys work either way.

Tested on the box in Xemu **20260129235930-master** (the same build Steven upgraded to; his first report was on 20250423185422-master). The ROM was **920417**, taken from Steven's RAM dump with Xemu's `-rom` option. It stays on the box and is not in the repo.
- Floppy round trip: typed two lines, CTRL+D printed "SAVED TO FLOPPY", the D81 read back on the box held exactly that text, typed junk, then CTRL+L and F4 both loaded the saved text. F3 saved without hanging.
- SD round trip with CTRL+B and F6: saved, typed junk, reloaded.
- CTRL+W, F7 and CTRL+A / F1 all worked. On ROM 920417, `RUN` started the PRG by itself after injection.
- MEGA+4 was not pressed in the test (**VERIFY**).

## What was tested, and on what (first build)

- Emulator: Xemu **stable (master) build 20260129235930**, Linux, from [the Xemu download page](https://github.lgb.hu/xemu/). Its built-in Hyppo reported itself as `HEAD,20250618.10,aaf4542~`, so it comes from the same core line as release 0.97.
- **ROM used on the box: Open ROMs (`DEV.210824.FC.1`), not ROM 920413.** The closed MEGA65 ROM needs an owner login on the MEGA65 Filehost, and the ROM diff needs an original C65 ROM, so neither was available on the build box. Everything below that depends on the KERNAL or BASIC 65 is therefore **VERIFY on ROM 920413**.
- The PRG was injected with Xemu's `-prg` option and started with `SYS 8224` (Open ROMs does not run the llvm-mos BASIC stub, which starts with `BANK 0`). On the real ROM, `RUN` should work (**VERIFY**).
- Screenshots of the box run are kept outside the repo (see the PR description).

## What works in Xemu (box test)

- Full-screen editor with soft wrap at the screen width, a block cursor, and a status bar (file name, unsaved `*`, line, column, character count, 80/40 mode, messages).
- Typing, RETURN, DEL (backspace), INST (delete right, SHIFT+DEL), TAB (4 spaces).
- Cursor keys in all four directions across wrapped rows, HOME (line start), CLR (SHIFT+HOME, top of document).
- Scrolling through a long document (30 wrapped paragraphs, about 2,600 characters, typed without losing keys).
- 80/40-column switching: starts in 40 columns in Xemu (CAPS LOCK reads as up, matching the C128 core), and **F7** switches to 80 and back (the Xemu fallback; see the 40/80 key section).
- **SD card load and save of `NOTES.MD`** through Hyppo, as a round trip: load, edit, save, type junk, reload. This used Xemu's in-memory virtual SD card (`-virtsd`), so nothing was written to a real card.
- Help screen (F1) with the publisher, MIT license, tip line and AI-use line.

## Not working or not tested yet

- **Floppy / D81 save and load (F3 / F4):** fixed and tested on ROM 920417 in Xemu (see the fixes section). Under Open ROMs, save still hangs. **VERIFY** on ROM 920413 and on a real floppy.
- **Running from the D81 (`RUN "*"` or `DLOAD`)**: the D81 was checked by reading it back on the box (the PRG inside matches byte for byte), but it was not booted. **VERIFY**.
- **CAPS LOCK as the 40/80 key: not testable in Xemu.** Xemu does not report CAPS LOCK in `$D611` (its keymap has CAPSLOCK unmapped, and its `$D611` code has no CAPS bit). **VERIFY on real hardware.**
- ESC twice (quit by jumping through the reset vector) was not tested. **VERIFY**.
- Real hardware: nothing has run on a MEGA65 yet.

## Screenshots (Xemu, Open ROMs)

All taken on the build box in Xemu with the free Open ROMs, not ROM 920413. Each image is a PNG screenshot inside an SVG file, because the GitHub tools I have can only commit text files.

![Current build at startup in Xemu: 40 columns, because Xemu reports CAPS LOCK as up (C128-core behavior).](images/poc-c128-01-start-40col.svg)

*Current build at startup in Xemu: 40 columns, because Xemu reports CAPS LOCK as up (C128-core behavior).*

![F7 (the Xemu fallback) switches to 80 columns.](images/poc-c128-02-f7-80col.svg)

*F7 (the Xemu fallback) switches to 80 columns.*

![The SD file loaded back with F6 after an F5 save; the junk typed after saving is gone.](images/poc-c128-03-sd-load.svg)

*The SD file loaded back with F6 after an F5 save; the junk typed after saving is gone.*

![The F1 help screen with the CAPS LOCK line (down 80, up 40).](images/poc-c128-04-help.svg)

*The F1 help screen with the CAPS LOCK line (down 80, up 40).*

![Earlier build (toggle version, started in 80 columns) at startup.](images/2026-11-25_xemu-01-start-80col.svg)

*Earlier build (toggle version, started in 80 columns) at startup.*

![Earlier build: saving NOTES.MD to the SD card with F5.](images/2026-11-25_xemu-02-sd-save.svg)

*Earlier build: saving NOTES.MD to the SD card with F5.*

![Earlier build: NOTES.MD reloaded from the SD card with F6.](images/2026-11-25_xemu-03-sd-reload.svg)

*Earlier build: NOTES.MD reloaded from the SD card with F6.*

![Earlier build: a long document with soft wrap at 80 columns.](images/2026-11-25_xemu-04-longform-80col.svg)

*Earlier build: a long document with soft wrap at 80 columns.*

![Earlier build: the same document at 40 columns.](images/2026-11-25_xemu-05-longform-40col.svg)

*Earlier build: the same document at 40 columns.*

![Earlier build: the F1 help screen.](images/2026-11-25_xemu-06-help.svg)

*Earlier build: the F1 help screen.*

![Earlier build: CLR (SHIFT+HOME) jumps to the top of the document.](images/2026-11-25_xemu-07-top-of-document.svg)

*Earlier build: CLR (SHIFT+HOME) jumps to the top of the document.*

## The 40/80 key (CAPS LOCK, modelled on the C128 core)

Steven asked for the SHIFT LOCK key, like the C128 core's 40/80 key. Here is what the official sources say:

- **SHIFT LOCK is a latched left SHIFT.** In the MEGA65 core, the keyboard CPLD flips a `shiftlock_toggle` on each SHIFT LOCK press and ANDs it into the left SHIFT line, and it drives the SHIFT LOCK LED ([mk2_to_mk1.vhdl](https://github.com/MEGA65/mega65-core/blob/development/src/vhdl/mk2_to_mk1.vhdl)). A program sees exactly the same thing as a held left SHIFT (`$D611` bit 0), and while it is on, everything you type is shifted. So it cannot be a clean 40/80 key.
- **CAPS LOCK has its own bit.** `$D611` bit 6 (`MCAPS`) is "CAPS LOCK key state (immediate; read only)" ([c65uart.vhdl](https://github.com/MEGA65/mega65-core/blob/development/src/vhdl/c65uart.vhdl)), and the User's Guide keyboard appendix lists the same bit for MODKEY.
- **The C128 core uses CAPS LOCK.** In the C128 core for the MEGA65 ([eilers/c128Mega65](https://github.com/eilers/c128Mega65), `CORE/vhdl/main.vhd` and `config.vhd`), the default is "real Caps Lock is the 40/80 key", key 72 is "the real Caps Lock key and stays down on its own", and F9 can latch the other function. On the C128, the 40/80 key is a latching key, and CAPS LOCK is the MEGA65's latching key. **VERIFY** that this repo is the C128 core Steven uses (I could not find a MJoergen C128 repo).

What the POC does:

- The editor matches the C128 core: **the CAPS LOCK key's position sets the mode. Down (latched) = 80 columns, up (released) = 40 columns.** It reads the key at startup and starts in that mode, then follows the key whenever it changes.
- Source for the mapping: in [eilers/c128Mega65 `CORE/vhdl/main.vhd`](https://github.com/eilers/c128Mega65/blob/main/CORE/vhdl/main.vhd), the 40/80 sense `d4080_sel_s` is active-low and commented "'1' = released (40 columns, ...)", and with the default "Caps Lock Key: 40/80" setting the real Caps Lock drives that sense. So released = 40 and down = 80, the same as a real C128's 40/80 DISPLAY key. **VERIFY** on real hardware that the key feels the same as in the C128 core.
- **F7** flips the mode for Xemu. If you use F7 and then move CAPS LOCK, the key's new position wins.
- Trade-off: CAPS LOCK normally makes the typing queue send capital letters (`matrix_to_ascii.vhdl` clears bit 5 for a-z when CAPS LOCK is on). The editor undoes that when SHIFT is not held, so letters still come out as typed and you use SHIFT for capitals. CAPS LOCK cannot also be used for capitals.
- **F7** is a fallback toggle, because Xemu cannot send CAPS LOCK. In Xemu the key always reads as up, so the editor starts in 40 columns; press F7 for 80.
- **VERIFY** on real hardware: the bit reads as expected, the case fix-up works, and the key feels right as a 40/80 key.

## Saving to the SD card (limits)

- Shipped Hyppo (1.02 / HDOS 1.03) cannot create files. `mkfile` is marked "implementation started" in `dos.asm` for both the 0.97 release tag and the current development branch. `writefile` only writes sectors of a file that already exists and stops at its current length ([dos.asm at release-0.97.0](https://github.com/MEGA65/mega65-core/blob/release-0.97.0/src/hyppo/dos.asm)).
- So `NOTES.MD` **must already exist** on the SD card (create it on the Mac first, as a plain text file in the root folder, in 8.3 upper case). Make it bigger than the text you plan to write, for example 64 KB of spaces.
- Save writes the text from the start of the file and fills the rest with spaces, because the file's length cannot change. Load strips those trailing spaces again. In Obsidian, the file will have trailing spaces at the end.
- If the text is longer than the file, the save stops and says `SD: FILE TOO SMALL, TEXT CUT OFF`.
- The file is looked up in Hyppo's current directory (root by default). **VERIFY** on hardware.
- **VERIFY with a spare SD card first.** `writefile` writes raw sectors. It worked in Xemu's virtual SD card, but it has not been tried on a real card.

## Saving to floppy / D81 (limits)

- Device 8, file `NOTES.MD` as a SEQ file. Save scratches the old copy, then writes a new one. Load reads it back, dropping CR bytes.
- After each disk call, the editor shows the drive's status message (for example `DISK: 00, OK,00,00`).
- The name is sent as upper-case PETSCII, so it should list as `notes.md` in lower-case mode. **VERIFY** that a name with a dot works on the real drive (this is already on the feasibility note's VERIFY list).

## Memory and limits

- Text buffer: a gap buffer in chip RAM banks 4 and 5 (`$40000`-`$5EFFF`, 126,975 characters). The User's Guide memory chapter says a program that does not use BASIC bitmap graphics can use all of banks 4 and 5. The status bar shows `BUFFER FULL` when it fills up. Attic RAM is not used in v0.1.
- Font: the program's own 8x8 ASCII font (public-domain font8x8 by Daniel Hepper) at `$5F000`. It is used for `#`, `*`, `_`, `` ` ``, `[`, `]`, `{`, `}`, `|` and `~`, which PETSCII lacks. The MEGA65 ROM font is not used.
- Screen at `$0800`, colour RAM at `$FF80000`. CPU at 40 MHz. Interrupts are off while editing and on only during KERNAL disk calls.
- Fixed file name (`NOTES.MD`); no file browser, menus, mouse, undo, preview, word wrap, clock or word count in v0.1.
- Keys are read from the hardware typing queue (`$D610`). It holds only a few keys, so the screen is redrawn only when the queue is empty.

## How to load it in Xemu on the Mac

PRG (quickest):

1. Start Xemu's MEGA65 emulator (xmega65) with the MEGA65 ROM 920413 installed as usual.
2. Drag `mega-markdown.prg` onto the Xemu window and pick **Run/inject as PRG**, or start Xemu from Terminal with `-prg path/to/mega-markdown.prg`.
3. If it does not start by itself, type `RUN` and press RETURN.

D81:

1. Attach `mega-markdown.d81` as drive 8: drag it onto the Xemu window and pick **Mount as D81**, or right-click and choose **Disks / Cart**, then **Drive-8**, then **Attach D81**, or start Xemu with `-8 path/to/mega-markdown.d81`.
2. Type `DIR` to check it lists `mega-markdown`.
3. Type `RUN "MEGA-MARKDOWN"` (or `DLOAD "MEGA-MARKDOWN"` then `RUN`).

To try SD saving, first put a pre-made `NOTES.MD` in the root of Xemu's SD card (with the SD card manager in M65Connect, `mega65_ftp`, or Xemu's own tools), then press F6 (or CTRL+R) to load it and F5 (or CTRL+B) to save. For floppy, attach any D81 as drive 8 and use F3 / CTRL+D to save and F4 / CTRL+L to load. On a Mac, hold fn for the function keys, or use the CTRL keys.

In Xemu the editor starts in 40 columns; use **F7** or **CTRL+W** for 80/40 (Xemu does not pass CAPS LOCK through). On real hardware, CAPS LOCK down = 80 columns, up = 40. Xemu maps keys by position, so on a Mac keyboard some shifted symbols land on different keys than their printed labels.

## Build

`bash build.sh` downloads llvm-mos SDK v23.4.0 and mega65-libc (pinned commit) into `toolchain/`, then builds `build/mega-markdown.prg` and `build/mega-markdown.d81`. The D81 step needs Python 3 and `pip install d64`. `tools/mkfont.py` regenerates `src/font.c` from `tools/font8x8_basic.h`.

## AI-use disclosure

This proof of concept was written with help from AI tools and reviewed for retroCombs Media, LLC. Every hardware claim above is linked to an official source, or marked VERIFY.
