# MEGA#Markdown v1.0, Stage 2: menus, Format, Preview

Built and tested on Nov 26, 2026 (build string `1.0-s2`). Items marked **VERIFY** still need checking on real MEGA65 hardware.

## Test setup

Same as Stage 1: Xemu `20260129235930-master`, Steven's private ROM (kept outside the repo, never committed), a FAT32 SD image with `NOTES.MD` = `tests/xemu/preview-doc.md` padded with spaces to 64 KB, and the built `.d81` for the DLOAD test.

- `tests/xemu/stage2_test.py`: **90 checks passed, 0 failed**.
- `tests/xemu/stage1_test.py` (regression): **59 checks passed, 0 failed**.

## What Stage 2 adds

- **Menu bar on row 0:** `File Edit Format View Prefs Help`, with the MEGA65 start-screen colour stripes (red, orange, yellow, green, light blue, purple); in 80 columns the title `MEGA#Markdown` is also shown. Text starts on row 1, the status bar stays on row 24.
- **Drop-down menus:** CTRL+P / MEGA+P opens them; LEFT/RIGHT switch menus (wrapping), UP/DOWN move, RETURN runs, ESC closes. A custom MEGA-key glyph is shown next to MEGA shortcuts. There is no bottom shortcut hint bar.
- **Sprite highlight bar:** VIC-IV sprites 1-3 (64-pixel-wide, behind the text) form the bar over the active item; it moves 8 pixels per item and is hidden when the menu closes.
- **1351 mouse:** polled each frame; the pointer (sprite 0) stays hidden until the mouse moves, and polling with no mouse doesn't lock up the editor.
- **Format menu (12 items):** Heading 1-3, Bold, Italic, Inline code, Code block, Bullet list, Numbered list, Blockquote, Link, Image. With a selection, it wraps the text or prefixes or numbers the selected lines. Without one, it inserts a template with the placeholder selected, so typing replaces it. Each Format action is one undo step. MEGA+B / MEGA+I are shortcuts.
- **Preview (CTRL+U):** headings without `#` in rainbow accents (H1 yellow with a solid rule, H2 orange with a dashed rule, H3 light blue), bold (light red), italic (light green), inline code (reversed), links (cyan and underlined, URL hidden), bullets with a glyph and nested indents, nested numbered lists, block quotes with purple bars (one bar per level, repeated on wrapped rows), fenced code with a grey bar and dashed fences, `[IMG: alt]` placeholders, and `---` rules. Works in 40 and 80 columns (CTRL+W switches). UP/DOWN scroll one row, LEFT/RIGHT page, HOME goes to the top, CLR goes to the last page, ESC returns to the editor with the cursor and document unchanged.
- **Packaging:** a single `.prg` that loads with one plain `LOAD`/`DLOAD` + `RUN` (the high code region at `$A000` is part of the same file), plus a `.d81` holding it.

## Bugs fixed while finishing Stage 2

1. **Preview froze Xemu (and would corrupt memory on hardware).** The MEGA65 DMA treats a count of 0 as 64 KB. Rendering a blank row (`rlen = 0`) did `lcopy(..., COLRAM+row, 0)`, which wrote 64 KB past colour RAM (`$FF88000`, "Unhandled memory write"). A full-width row did the same through `lfill(..., cols - rlen = 0)`. Both calls are now skipped when the length is 0. The same guard was added to `clear_rows()` (`to == from`) and the editor's selection highlight (`b == a`).
2. **CLR in Preview jumped so only the last row showed**, at the top of an otherwise empty screen, so LEFT (page up) still showed the end. CLR now shows the last full page, with the last row at the bottom.
3. **Test updates:** the quote check now expects the bar on wrapped rows (the intended look), and the Stage 1 wrap and outline checks read from row 2, since row 0 is now the menu bar.

## Memory map (Stage 2 build)

| Region | Range | Used | Free |
|---|---|---|---|
| Low code + rodata + data image | `$2001-$9C1A` | 31.0 KB | **485 bytes** before the stack at `$9E00` |
| Soft stack | `$9E00-$9FFF` | 512 bytes | - |
| High code (`HI_CODE`, RAM under BASIC) | `$A000-$CF81` | 12,162 bytes | **126 bytes** before `$D000` |
| Variables (`.data/.bss/.noinit`) | `$1600-$1C5B` | 1,628 bytes | **932 bytes** before `$2000` |
| Text buffer / undo / headings | attic and extended banks (`$40000`+) | - | - |

PRG size: 44,931 bytes. **Stage 3 needs more code space**: the options are to move more modules or rodata (menu strings, help text) into another bank and copy them in on demand, to use `$D000-$DFFF` (I/O shadow; tricky), or to load overlays from the `.d81` or SD.

## Still to check (VERIFY)

- 1351 mouse with a real mouse moving: Xemu was only tested with no mouse movement (polling safety and a hidden pointer).
- Sprite bar alignment and colours on a real VIC-IV / HDMI output.
- `poc_fix_test.py` was not re-run (Stage 1's tests cover the same 40-column edge and line counter checks).
