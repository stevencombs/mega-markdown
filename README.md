# MEGA#Markdown v0.7 Beta

**MEGA#Markdown** is a native long-form Markdown editor for the MEGA65, published by retroCombs Media, LLC. Write in 40 or 80 columns with soft word wrap, drop-down menus, a 1351 mouse, live counts, a styled Preview, four themes, autosave with crash recovery, and a file browser for both the floppy (D81) and the SD card. It all comes in **one single `.prg`**, so it fits in a MEGA65 Freezer slot.

**Beta.** MEGA#Markdown v0.7 is a Beta, not yet a stable 1.0. Bug reports are welcome at [https://github.com/stevencombs/mega-markdown](https://github.com/stevencombs/mega-markdown).

## New in v0.7 Beta

- **Graceful exit to BASIC `READY.`** ESC, CTRL+Q, RUN/STOP, MEGA+Q and File > Quit restore the MEGA65 screen, charset and KERNAL state and return to the BASIC 65 `READY.` prompt. MEGA+Q and File > Quit always ask first: unsaved text gets Save / Discard / Cancel, and a clean document asks `QUIT MEGA#MARKDOWN? ARE YOU SURE? [Y]ES [N]O`. Only Yes leaves; Escape, RUN/STOP, N or Cancel stays in the editor. Quitting still marks the crash-recovery copy clean.

## New in v1.04

- **Task lists:** GitHub-style `- [ ]` / `- [x]` items (also `[X]`, `*` and `+` bullets, nested). **MEGA+5** or Format > Task item adds `- [ ] ` to the line, and on a task line ticks or unticks the box (one undo step each). Preview shows an open box or a ticked box in place of the brackets.
- **Faster typing:** when a keystroke only changes the row the cursor is on (typing, DEL or INST/DEL inside a line, with no selection), the editor redraws just that row and the status bar instead of the whole screen. In Xemu, typing in a long paragraph is about 4-6 times faster, and a key in a short line takes about 1 ms (see `docs/V1-RELEASE-NOTES.md`).
- **Faster HOME and line jumps in long lines:** finding the start of a line now reads the text 256 bytes at a time by DMA instead of one byte at a time.
- **Smaller program:** the overlay store is now packed with ZX0 (Einar Saukas, BSD-3) and unpacked to the same place in bank 1 at start-up, and three overlays use `-fnonreentrant` (their local variables live in a small frame at `$1F00`). The `.prg` is 50,658 bytes (53,956 in v1.03), leaving 4,383 bytes of room for new features (1,085 before). It is still one single `.prg`.

## New in v1.03

- **SHIFT + cursor keys select text.** Hold SHIFT and press RIGHT / LEFT / DOWN / UP: the selection starts at the cursor and grows or shrinks as you move (reversed, in yellow, `SEL` in the status bar). Cursor keys without SHIFT clear it. Copy, cut, paste over it, DEL, typing over it and every Format item work on it. Use the **left SHIFT** with LEFT / UP (the MEGA65 sends those two keys as right SHIFT + RIGHT / DOWN).
- **A MEGA shortcut for every Format item**, shown on the right of the Format menu with the MEGA glyph: MEGA+1/2/3 headings, MEGA+B bold, MEGA+I italic, MEGA+T inline code, MEGA+M code block, MEGA+* bullet list, MEGA++ numbered list, MEGA+@ blockquote, MEGA+J link, MEGA+S image and the new **Horizontal rule** item, MEGA+-.
- **Help is a window** like Preferences and the file selector: CTRL+A / F1 (or Help > Keys) opens a framed window over your text (44 columns wide in 80-column mode, the full screen width in 40) with 3 pages; page 3 lists the selection keys and the Format shortcuts. Any key turns the page, and the editor comes back as it was after page 3.
- **Faster, leaner code** (optimization pass): screen rows no longer need a software multiply (a row-offset table), the editor redraw reuses the row it already read by DMA, and Preferences, the file selector and Help share one resident window helper. The 32-bit multiply and the 16-bit modulo routines are gone, and the low code region has 868 bytes free (475 before).

## New in v1.02

- **MEGA+LEFT / MEGA+RIGHT** jump a word back / forward; **MEGA+UP / MEGA+DOWN** jump to the top / bottom of the document. (They were CTRL+cursor keys in v1.01; CTRL+cursor keys no longer jump.)
- **The file selector is a window** like Preferences: File > Open... / Save as... show the floppy or SD card list in a framed window over your text, with the `[.md only: On/Off]` header and the key hint inside it. ESC (or picking a file) puts the editor back.
- **Line numbers** (Prefs > Preferences..., Line numbers: Off / On, Off by default, saved in `MM.CFG`): a 5-column gutter on the left with the line number on the first row of each line and a blank gutter on wrapped rows, so Go to line (CTRL+G) is easy to aim. Text wraps at 75 columns (35 in 40-column mode) while it is on.

## New in v1.01

- **`.md only` filter** in the File Open / Save as selector: press **M** to show only `.md` files (floppy and SD card).
- A new single-colour **MEGA key glyph** next to MEGA shortcuts in the menus.
- **Preferences is a window** over the editor or the preview (press **P** in the preview). Theme changes show live behind it.
- **SID sounds are On** by default. The About page shows **retroCombs.com**.

## Features

- **Editing:** soft word wrap in 40 and 80 columns, auto-continuing `*` / `-` / `+` / `1.` lists, 20-step undo and redo, SHIFT+cursor selection, mark / copy / cut / paste, find, find next, replace (one at a time or all), go to line, and a heading outline.
- **Menus:** `File Edit Format View Prefs Help` drop-down menus (CTRL+P / MEGA+P or a mouse click), a sprite highlight bar, a single-colour MEGA key glyph next to MEGA shortcuts, and the MEGA65 start-screen colour stripes.
- **Format menu:** headings 1-3, bold, italic, inline code, code block, bullet and numbered lists, block quote, link, image, horizontal rule, each with a MEGA+key shortcut. Each one wraps a selection or inserts a template.
- **Preview (CTRL+U):** headings in rainbow colours with rules, bold, italic, code, links, nested lists, block quotes, fenced code, image placeholders and rules, in 40 or 80 columns.
- **Loading screen:** balanced MEGA65 rainbow strips on both sides of the title (it can be turned off in Prefs).
- **Preferences** (a framed window over the editor or the preview, with live theme changes): 4 editor themes (Classic MEGA65 Blue is the default, then Dark Charcoal, Retro Amber and Retro Green), a preview theme you pick separately, LF or CRLF line endings, autosave on or off with an interval (5 minutes by default), SID sounds (On by default), the loading screen, an On/Off switch for each status bar item, and Line numbers (Off by default). They're saved as `MM.CFG` on the floppy.
- **Status bar:** file name and unsaved `*`, line and column, word and character counts, autosave indicator, and the date and clock from the MEGA65 real-time clock.
- **Files:** File > New / Open... / Save / Save as... / Quit. Open and Save as use a selector window for the floppy (mounted `.d81` or physical disk) and the SD card, highlight `.md` files, and accept the keyboard or the 1351 mouse. A Save / Discard / Cancel prompt appears before unsaved text is lost.
- **Autosave and recovery:** unsaved text is copied to Attic RAM at the interval you set. After a crash and a reset, the next start offers to bring it back.

## Screenshots (Xemu, MEGA65 ROM)

![Loading screen, 80 columns](docs/images/v1-01-loading-screen-80col.svg)

![File browser, floppy](docs/images/v1-07-file-browser-floppy.svg)

![Retro Amber theme with the autosave indicator](docs/images/v1-09-autosave-indicator-amber.svg)

## Quick start

1. Copy `mega-markdown.d81` to your SD card (or mount it in Xemu as drive 8).
2. Reset with that disk mounted. `AUTOBOOT.C65` starts `MEGA-MARKDOWN`. You can also type `DLOAD "MEGA-MARKDOWN"` and `RUN`.
3. Press any key on the loading screen. CTRL+P opens the menus, and CTRL+A shows the keys.

### Freezer slot quick-load

Because MEGA#Markdown is one `.prg`, you can keep it in a Freezer slot:

1. Load and run it once (step 2 above).
2. Press and hold RESTORE to open the Freezer, choose a slot, and save the state there.
3. Later, open the Freezer, pick that slot and resume. You're back in the editor right away.

Note: the Freezer does not save Attic RAM, so an autosave recovery copy doesn't survive in a frozen state. Everything else (text, settings, overlays) lives in chip RAM and comes back with the slot.

### Xemu

Use Xemu master (tested with `20260129235930-master`) and a MEGA65 ROM image that you supply (ROMs are never in this repo). `xemu-xmega65 -8 mega-markdown.d81`, then `DLOAD "MEGA-MARKDOWN"` and `RUN`. Or `-prg mega-markdown.prg` to inject it. Xemu doesn't pass CAPS LOCK through, so use CTRL+W (or MEGA+4 / F7) for 80/40.

### Real hardware

Tested in Xemu; see the VERIFY list in [docs/V1-RELEASE-NOTES.md](docs/V1-RELEASE-NOTES.md) for what still needs checking on a real MEGA65. Target: ROM 920413 (stable) or newer; the tests ran on Steven's ROM `V999422` (HW IEC test ROM, 2026-07-06).

### Moving files with mega65-tools

- **`m65`:** `m65 -F -4 -r mega-markdown.prg` resets the MEGA65, loads the `.prg` over the serial/JTAG link and runs it (User's Guide, transfer and debugging chapter).
- **`mega65_ftp`:** copies files to and from the SD card, for example `mega65_ftp -e -c 'put mega-markdown.d81' -c 'exit'` over Ethernet, or `get NOTES.MD` to take your text to a Mac or PC. It resets the MEGA65 to start the session, so save your text first.
- **`etherload`:** sends a `.prg` to the MEGA65 over Ethernet and runs it, for quick test loops. Check `etherload --help` for the flags in your mega65-tools version (**VERIFY**).

### SD card files

The MEGA65 Hyppo DOS can't create SD files or make them longer. To save on the SD card, the file must already exist and be bigger than your text. Make one on your Mac with `printf '%65536s' '' > NOTES.MD` and copy it to the root of the card. MEGA#Markdown pads the rest with spaces and trims them again on load. The floppy (D81) has no such limit: Save as... can make new files there.

## Keys

| Action | Keys |
|---|---|
| Menus | CTRL+P / MEGA+P, or click the menu bar |
| Select text | SHIFT + cursor keys (left SHIFT for LEFT / UP); cursor keys alone clear it |
| Word back / forward | MEGA+LEFT / MEGA+RIGHT |
| Top / bottom of the document | MEGA+UP / MEGA+DOWN (also CLR = top) |
| Help / About | CTRL+A / F1, Help > About |
| 80/40 columns | CAPS LOCK (down = 80), CTRL+W / MEGA+4 / F7 |
| Preview | CTRL+U / MEGA+U (P there = Preferences window) |
| Undo / redo | CTRL+Z / CTRL+Y |
| Mark, copy, cut, paste | CTRL+K, CTRL+C, CTRL+X, CTRL+V |
| Find, next, replace | CTRL+F, CTRL+N, CTRL+E |
| Go to line, outline | CTRL+G, CTRL+O |
| Floppy save / load | CTRL+D / CTRL+L (F3 / F4) |
| SD save / load | CTRL+B / CTRL+R (F5 / F6) |
| Headings 1 / 2 / 3 | MEGA+1 / MEGA+2 / MEGA+3 |
| Bold / italic | MEGA+B / MEGA+I |
| Inline code / code block | MEGA+T / MEGA+M |
| Bullet / numbered list | MEGA+* / MEGA++ |
| Blockquote / link / image | MEGA+@ / MEGA+J / MEGA+S |
| Horizontal rule | MEGA+- |
| Quit | ESC / CTRL+Q / RUN/STOP; MEGA+Q and File > Quit ask first |

The full guide is the [User's Manual](docs/USER-MANUAL.md).

## Build

`bash build.sh` on Linux x86-64 (needs `curl`, `git`, `cmake`, Python 3 and `pip install d64`). It fetches llvm-mos and mega65-libc and writes `build/mega-markdown.prg` (one file, 53,956 bytes, `$2001-$F2C2`; the overlay store inside it is compressed, follows the resident code, and is unpacked to bank 1 at start-up) and `build/mega-markdown.d81`. Tests: [tests/xemu/README.md](tests/xemu/README.md).

## Roadmap

- **v1.5:** live Markdown syntax highlighting in colour while you type.
- **After 1.0:** a Mac companion app, pushing documents over the network, and more than one document open at a time.

## AI-use disclosure

MEGA#Markdown is built with help from AI tools (code, tests and docs), directed and reviewed by retroCombs Media, LLC.

## Tip

If you enjoy MEGA#Markdown, a tip helps cover its creation and the cost of AI token usage.

🙏 Tip me on PayPal: https://paypal.me/stevencombs

## License

MIT License. Copyright (c) 2027 retroCombs Media, LLC. See [LICENSE](LICENSE). The bundled 8x8 font comes from font8x8 by Daniel Hepper (public domain).
