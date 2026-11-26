# MEGA#Markdown

MEGA#Markdown is a native long-form Markdown editor for the MEGA65, by retroCombs Media, LLC.

## Status

Proof of concept (v0.1). Not ready for everyday use yet. See [docs/POC-NOTES.md](docs/POC-NOTES.md) for what works, the limits, and what still needs checking.

## Target system

- MEGA65 ROM 920413 (the latest stable ROM, release package v0.97). Source: [ROM changelog](https://github.com/MEGA65/mega65-rom-public/blob/main/CHANGELOG.md)
- Core release 0.97 (`aaf4542`) or 0.97.2 (`03b24c6`, R6A boards), with HYPPO 1.02 / HDOS 1.03. Sources: [Release 0.97](https://mega65.atlassian.net/wiki/spaces/MEGA65/pages/725024771/Release+0.97+-+10th+Anniversary+Edition), [Release 0.97.2](https://mega65.atlassian.net/wiki/spaces/MEGA65/pages/725614593/Release+0.97.2+-+Bugfix+Release+for+the+MEGA65+R6A+board+revision)
- Xemu stable (master) for emulator testing.

## 40/80 columns

Like the C128 core for the MEGA65, the CAPS LOCK key sets the display width: key down is 80 columns, key up is 40 columns. In Xemu, which does not pass CAPS LOCK through, press F7 to switch. See `docs/POC-NOTES.md` for the source.

## Build

Run `bash build.sh` on Linux (x86-64; it fetches the Linux llvm-mos SDK) with `curl`, `git`, `cmake` and Python 3 (`pip install d64` for the D81 step). It produces `build/mega-markdown.prg` and `build/mega-markdown.d81`.

## AI-use disclosure

This project is developed with help from AI tools. All code and docs are reviewed by retroCombs Media, LLC.

## Tip

If you enjoy MEGA#Markdown, a tip helps cover its creation and the cost of AI token usage.

🙏 Tip me on PayPal: https://paypal.me/stevencombs

## License

MIT. See [LICENSE](LICENSE). The bundled 8x8 font data comes from font8x8 by Daniel Hepper (public domain).
