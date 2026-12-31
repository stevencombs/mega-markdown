# MEGA#Markdown — v0.7 Beta

### *"Let's markdown like it's 1992!"*

**A native long-form Markdown editor for the MEGA≡65 — published by retroCombs Media, LLC.**

> **Visit the official home page:** **[retrocombs.com/mega-markdown](https://retrocombs.com/mega-markdown/)**
>
> - **[Official Product Page & Downloads →](https://retrocombs.com/mega-markdown/)**
> - **[Online User's Guide & Hands-On Tutorial →](https://retrocombs.com/mega-markdown/guide/)**
> - **[Development Roadmap →](https://retrocombs.com/mega-markdown/roadmap/)**

---

> [!WARNING]
> **BETA SOFTWARE (`v0.7 Beta`) — NOT AT STABLE 1.0 YET**
>
> MEGA#Markdown is currently in active **Beta (`v0.7`)** and is **not** at a stable `1.0` release yet. Real-hardware MEGA≡65 testing is underway right now, and you may run into rough edges or bugs (especially around disk I/O and ROM differences). Back up anything important before editing.
>
> **Beta testers wanted!** Have a real MEGA≡65 or Xemu? Take MEGA#Markdown for a spin and help us squash bugs before `1.0`:
> - **[Report a bug or hardware finding in Issues](https://github.com/stevencombs/mega-markdown/issues)**
> - **[Share feedback, ideas & test notes in Discussions](https://github.com/stevencombs/mega-markdown/discussions)**

---

## Watch the 1980s Commercial Promo

[![Watch the MEGA#Markdown v0.7 Beta 1980s Commercial Promo on YouTube](https://img.youtube.com/vi/Bcqt3TPB62s/hqdefault.jpg)](https://youtu.be/Bcqt3TPB62s)

**[Watch on YouTube →](https://youtu.be/Bcqt3TPB62s)** · **[Visit retrocombs.com/mega-markdown →](https://retrocombs.com/mega-markdown/)**

---

## What is MEGA#Markdown?

**MEGA#Markdown** is a native long-form Markdown editor built specifically for the MEGA≡65. Write in 40 or 80 columns with soft word wrap, drop-down menus, 1351 mouse support, live word and character counts, a styled Preview, four color themes, autosave with Attic RAM crash recovery, and a built-in file browser for floppy (`.d81`) and SD card files — all packed into **one single `.prg`** that fits in a MEGA≡65 Freezer slot.

For the full feature tour, printable 3.5" floppy label, physical disk instructions, and classic Commodore-style User's Guide, head to **[retrocombs.com/mega-markdown](https://retrocombs.com/mega-markdown/)**.

## Highlights

- **Long-form Markdown editing:** Soft word wrap in 40 or 80 columns, auto-continuing bullet/numbered/task lists (`- [ ]` / `- [x]`), 20-step undo and redo, `SHIFT` + cursor selection, copy/cut/paste, find and replace, go-to-line, and heading outline.
- **Classic drop-down menus & shortcuts:** `File Edit Format View Prefs Help` (`CTRL+P` / `MEGA+P` or 1351 mouse click) plus `MEGA+key` shortcuts for headings, bold, italic, code, lists, blockquotes, links, images, and rules.
- **Styled Preview (`CTRL+U`):** Rainbow headings, bold, italic, code blocks, nested lists, task checkboxes, blockquotes, and rules in 40 or 80 columns.
- **Four built-in themes:** Classic MEGA≡65 Blue, Dark Charcoal, Retro Amber, and Retro Green — with separate editor and preview themes, optional line numbers, SID key-click sounds, and preferences saved to `MM.CFG`.
- **Autosave & crash recovery:** Periodically backs up unsaved text to Attic RAM and offers recovery after an unexpected reset.

## Quick Start

Full setup instructions, downloads, and the hands-on tutorial live at **[retrocombs.com/mega-markdown/guide/](https://retrocombs.com/mega-markdown/guide/)**.

1. Grab the latest `v0.7 Beta` `.d81` or `.prg` from **[Releases](https://github.com/stevencombs/mega-markdown/releases)** (or **[retrocombs.com/mega-markdown](https://retrocombs.com/mega-markdown/)**).
2. Copy `mega-markdown.d81` to your MEGA≡65 SD card (or mount it in Xemu as drive 8).
3. Run `BOOT` (or `DLOAD "MEGA-MARKDOWN"` then `RUN`).
4. SD card Save overwrites an existing file only (`SD: OVERWRITE EXISTING FILE ONLY`).
5. Press `CTRL+P` for menus, `CTRL+U` for Preview, and `CTRL+A` (or `F1`) for the built-in Help window.
6. Quit with File > Quit or `CTRL+Q`. ESC backs out of menus, dialogs and prompts. RUN/STOP does nothing.

## Screenshots (Xemu)

![Loading screen, 80 columns](docs/images/v1-01-loading-screen-80col.svg)

![File browser, floppy](docs/images/v1-07-file-browser-floppy.svg)

![Retro Amber theme with the autosave indicator](docs/images/v1-09-autosave-indicator-amber.svg)

## Building from Source

```bash
bash build.sh
```

Requires Linux x86-64 with `curl`, `git`, `cmake`, Python 3, and `pip install d64`. The script fetches `llvm-mos` and `mega65-libc` and produces `build/mega-markdown.prg` and `build/mega-markdown.d81`. See [tests/xemu/README.md](tests/xemu/README.md) for the Xemu test harness and [docs/USER-MANUAL.md](docs/USER-MANUAL.md) for the repo copy of the manual.

## AI-Use Disclosure

MEGA#Markdown is built with help from AI tools (code, tests, and docs), directed and reviewed by retroCombs Media, LLC.

## Support the Project

If you enjoy MEGA#Markdown, a tip helps cover development and AI token costs:

Tip on PayPal: [paypal.me/stevencombs](https://paypal.me/stevencombs)

## License

MIT License. Copyright (c) 2026–2027 retroCombs Media, LLC. See [LICENSE](LICENSE). The bundled 8x8 font comes from `font8x8` by Daniel Hepper (public domain).
