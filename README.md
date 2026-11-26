# MEGA#Markdown

MEGA#Markdown is a native long-form Markdown editor for the MEGA65, by retroCombs Media, LLC.

## Status

v1.0 in progress. **Stage 1 (core editing engine) is done**: 20-step undo/redo, mark/copy/cut/paste, find & replace, go to line, heading outline, live word and character counts, on top of the proof of concept's word wrap, auto-lists, 40/80 columns and floppy/SD save. See [docs/V1-STAGE1-NOTES.md](docs/V1-STAGE1-NOTES.md). Stage 2 (menus, mouse, preview) and Stage 3 (preferences, themes, sounds, file browser) are next. The proof of concept notes are in [docs/POC-NOTES.md](docs/POC-NOTES.md).

## Target system

- MEGA65 ROM 920413 (the latest stable ROM, release package v0.97). Source: [ROM changelog](https://github.com/MEGA65/mega65-rom-public/blob/main/CHANGELOG.md)
- Core release 0.97 (`aaf4542`) or 0.97.2 (`03b24c6`, R6A boards), with HYPPO 1.02 / HDOS 1.03. Sources: [Release 0.97](https://mega65.atlassian.net/wiki/spaces/MEGA65/pages/725024771/Release+0.97+-+10th+Anniversary+Edition), [Release 0.97.2](https://mega65.atlassian.net/wiki/spaces/MEGA65/pages/725614593/Release+0.97.2+-+Bugfix+Release+for+the+MEGA65+R6A+board+revision)
- Xemu stable (master) for emulator testing.

## 40/80 columns

Like the C128 core for the MEGA65, the CAPS LOCK key sets the display width: key down is 80 columns, key up is 40 columns. In Xemu, which does not pass CAPS LOCK through, press F7 or CTRL+W (or MEGA+4) to switch. See `docs/POC-NOTES.md` for the source.

## Keys

- Help: CTRL+A (or F1)
- 80/40: CAPS LOCK position, or CTRL+W / MEGA+4 / F7
- Undo / redo: CTRL+Z / CTRL+Y (or MEGA+Z / MEGA+Y), 20 steps
- Mark (start selection): CTRL+K; copy / cut / paste: CTRL+C / CTRL+X / CTRL+V (MEGA+ the same letters). With no selection, copy and cut take the whole line.
- Find / find next: CTRL+F / CTRL+N. Replace: CTRL+E (Y, N, A = all, ESC)
- Go to line: CTRL+G (`$` = end). Heading outline: CTRL+O
- Save / load floppy: CTRL+D / CTRL+L (or F3 / F4)
- Save / load SD: CTRL+B / CTRL+R (or F5 / F6). `NOTES.MD` must already exist on the card and be bigger than the text (for example 64 KB of spaces).
- Quit: ESC or CTRL+Q (twice if unsaved). ESC first clears a selection.
- Lists: start a line with `* `, `- `, `+ ` or `1. `; RETURN adds the next marker, and RETURN on an empty marker ends the list.

Full table: [docs/V1-STAGE1-NOTES.md](docs/V1-STAGE1-NOTES.md#keys).

## Screenshots

From Xemu (Open ROMs). More in [docs/POC-NOTES.md](docs/POC-NOTES.md#screenshots-xemu-open-roms).

![Current build at startup in Xemu: 40 columns, because Xemu reports CAPS LOCK as up (C128-core behavior).](docs/images/poc-c128-01-start-40col.svg)

*Current build at startup in Xemu: 40 columns, because Xemu reports CAPS LOCK as up (C128-core behavior).*

![Earlier build: a long document with soft wrap at 80 columns.](docs/images/2026-11-25_xemu-04-longform-80col.svg)

*Earlier build: a long document with soft wrap at 80 columns.*

![The SD file loaded back with F6 after an F5 save; the junk typed after saving is gone.](docs/images/poc-c128-03-sd-load.svg)

*The SD file loaded back with F6 after an F5 save; the junk typed after saving is gone.*

## Build

Run `bash build.sh` on Linux (it builds one `.prg`, about 29 KB, plus a `.d81` copy) (x86-64; it fetches the Linux llvm-mos SDK) with `curl`, `git`, `cmake` and Python 3 (`pip install d64` for the D81 step). It produces `build/mega-markdown.prg` and `build/mega-markdown.d81`. Xemu tests: [tests/xemu/README.md](tests/xemu/README.md).

## AI-use disclosure

This project is developed with help from AI tools. All code and docs are reviewed by retroCombs Media, LLC.

## Tip

If you enjoy MEGA#Markdown, a tip helps cover its creation and the cost of AI token usage.

🙏 Tip me on PayPal: https://paypal.me/stevencombs

## License

MIT. See [LICENSE](LICENSE). The bundled 8x8 font data comes from font8x8 by Daniel Hepper (public domain).
