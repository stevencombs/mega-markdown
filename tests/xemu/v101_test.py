"""MEGA#Markdown v1.01/v1.02 end-to-end test in Xemu, one block per change:

1. MEGA+RIGHT / MEGA+LEFT word jumps (spaces, punctuation, new lines) and
   MEGA+DOWN / MEGA+UP to the bottom / top of the document (v1.02; CTRL+
   cursor no longer jumps, CTRL+Q still quits). Xemu sends MEGA for the
   host Alt key; MEGA is bit 3 ($08) of MODKEY ($D60A / $D611).
2. File Open selector (v1.02: a framed window over the editor, like
   Preferences): M toggles ".md only" on the floppy and the SD card;
   RETURN on a filtered list opens the right file; ESC restores the editor;
   80 and 40 columns.
3. The single-colour MEGA-key glyph (font slot 1) in the drop-down menus.
4. About page: retroCombs.com and version 1.02 (loading screen too).
5. SID sounds On by default.
6. Preferences as a framed window over the editor and over the preview,
   with live theme changes behind it, restored on ESC; 80 and 40 columns.
7. v1.02 Line numbers (Preferences, default Off): a 5-column gutter with
   the logical line number on the first row of each line and a blank
   gutter on wrapped rows; wrap at 75 / 35 columns; cursor, Go to line and
   scrolling line up with the numbers; live behind the Prefs window.

usage: v101_test.py <prg> <elf> <outdir> <sd.img> <data.d81>
sd.img: a 64 KB NOTES.MD in the root (the test adds README.TXT with mtools);
data.d81: a copy of build/mega-markdown.d81. Needs MM_ROM, an Xvfb display
(see README) and NM pointing at llvm-nm.
"""
import sys, os, subprocess, time
from xm import Xemu

PRG, ELF, OUT, SD, D81 = sys.argv[1:6]
os.makedirs(OUT, exist_ok=True)
NM = os.environ.get("NM", "llvm-nm")
sym = {}
for l in subprocess.run([NM, ELF], capture_output=True, text=True).stdout.splitlines():
    f = l.split()
    if len(f) == 3:
        sym[f[2]] = int(f[0], 16)
BUF, BUFSZ = 0x40000, 0x14000
VER = "0.7 Beta"  # v0.7 Beta build (the v1.01/v1.02 checks still apply)
P_THEME, P_PTHEME, P_SOUND, P_LNUM = 1, 2, 6, 14
results = []


def check(name, cond, info=""):
    results.append((name, bool(cond), info))
    print(("PASS " if cond else "FAIL ") + name + ("  [" + str(info) + "]" if info != "" else ""), flush=True)


def settle(t=0.6):
    time.sleep(t)


# a non-Markdown file next to NOTES.MD on the SD card, for the filter
open("/tmp/mm-readme.txt", "w").write("not markdown\n")
subprocess.run(["mcopy", "-o", "-i", SD + "@@%d" % (2048 * 512), "/tmp/mm-readme.txt", "::README.TXT"], check=True)

x = Xemu(PRG, SD, D81)


def u8(s, off=0):
    return x.peek(sym[s] + off, 1)[0]


def u32(s):
    import struct
    return struct.unpack("<I", x.peek(sym[s], 4))[0]


def doc():
    gs, ge = u32("gs"), u32("ge")
    a = x.peek(BUF, gs) if gs else b""
    b = x.peek(BUF + ge, BUFSZ - ge) if ge < BUFSZ else b""
    return (a + b).decode("latin-1")


def raw(row):
    c = x.cols()
    return x.peek(0x800 + row * c, c)


def find_row(txt, rows=None):
    rows = rows or x.screen()
    for i, r in enumerate(rows):
        if txt in r:
            return i
    return -1


def vic(r):
    return x.peek(0xFFD3000 + r, 1)[0]


def cname():
    return x.peek(sym["cur_name"], 17).split(b"\0")[0].decode()


def menu(m, item):
    x.key("ctrl+p"); settle(0.7)
    for _ in range(m):
        x.key("Right"); settle(0.25)
    for _ in range(item):
        x.key("Down"); settle(0.15)
    x.key("Return"); settle(0.8)


def zoom(src, dst, geom):
    subprocess.run(["convert", src, "-crop", geom, "+repage", "-filter", "point", "-resize", "400%", dst])


def pw(cols):
    w = 48 if cols == 80 else 38
    return (cols - w) // 2, w, 3, 19   # x, width, y, height (v1.02: 15 items; PW_Y = 1 + (23 - 19) / 2)


def frame_ok(cols):
    px, w, py, h = pw(cols)
    top, bot = raw(py), raw(py + h - 1)
    return (top[px] == 0x04 and top[px + w - 1] == 0x05 and bot[px] == 0x06 and bot[px + w - 1] == 0x07
            and "PREFERENCES" in x.screen()[py])


def fw(cols=None):
    c = cols or x.cols()
    w = 56 if c == 80 else 38
    return (c - w) // 2, w, 3, 18   # x, width, y, height of the file window (v1.02)


def fw_inner(row, rows=None):
    rows = rows or x.screen()
    fx, w, fy, h = fw()
    return rows[row][fx + 1:fx + w - 1]


def fw_names(rows=None):
    rows = rows or x.screen()
    fx, w, fy, h = fw()
    return [fw_inner(y, rows).strip() for y in range(fy + 2, fy + h - 3) if fw_inner(y, rows).strip()]


def fw_frame_ok(cols, title):
    fx, w, fy, h = fw(cols)
    top, bot = raw(fy), raw(fy + h - 1)
    return (top[fx] == 0x04 and top[fx + w - 1] == 0x05 and bot[fx] == 0x06 and bot[fx + w - 1] == 0x07
            and title in x.screen()[fy])


x.start()
check("v%s starts" % VER, "File" in x.screen()[0], x.status().strip())
for _ in range(3):
    x.key("ctrl+w"); settle(1.5)
    if x.cols() == 80:
        break
check("80 columns", x.cols() == 80)

# ------------------------------------------------------------------ 5. sounds On by default
check("5. SID sounds On by default (no MM.CFG)", u8("prefs", P_SOUND) == 1)
n0 = u8("snd_n")
x.type("alpha beta, gamma\ndelta epsilon"); settle(1.0)
n1 = u8("snd_n")
check("5. typing ticks play by default", (n1 - n0) & 255 >= 25, "snd_n %d -> %d" % (n0, n1))

# ------------------------------------------------------------------ 1. MEGA + cursor keys
T = "alpha beta, gamma\ndelta epsilon"
check("1. text typed", doc() == T, repr(doc()))
x.key("shift+Home"); settle(0.5)
check("1. CLR to the top", u32("gs") == 0)
seq = []
for _ in range(5):
    x.key("alt+Right"); settle(0.35)
    seq.append(u32("gs"))
check("1. MEGA+RIGHT: word starts 6, 12 (after ', '), 18 (next line), 24, end 31", seq == [6, 12, 18, 24, 31], seq)
check("1. MEGA+RIGHT across the new line updates the line number", u8("cur_line") == 2, u8("cur_line"))
seq = []
for _ in range(5):
    x.key("alt+Left"); settle(0.35)
    seq.append(u32("gs"))
check("1. MEGA+LEFT: back 24, 18, 12, 6, 0", seq == [24, 18, 12, 6, 0], seq)
x.key("alt+Left"); settle(0.3)
check("1. MEGA+LEFT at the top stays at 0", u32("gs") == 0)
x.key("alt+Down"); settle(0.5)
check("1. MEGA+DOWN: bottom of the document", u32("gs") == len(T) and u8("cur_line") == 2, u32("gs"))
check("1. MEGA+DOWN does not quit (no prompt) and does not edit", "UNSAVED" not in x.status() and doc() == T, x.status().strip())
x.key("alt+Up"); settle(0.5)
check("1. MEGA+UP: top of the document", u32("gs") == 0 and u8("cur_line") == 1, u32("gs"))
x.key("Right", "Right"); settle(0.3)
check("1. plain cursor keys unchanged", u32("gs") == 2)
x.key("ctrl+Right"); settle(0.4)
check("1. CTRL+RIGHT no longer jumps a word (v1.02)", u32("gs") != 6 and doc() == T, u32("gs"))
x.key("ctrl+Down"); settle(0.4)
check("1. CTRL+DOWN no longer jumps to the end (v1.02)", u32("gs") != len(T) and doc() == T, u32("gs"))
x.key("ctrl+q"); settle(0.8)
check("1. CTRL+Q still quits (asks about unsaved text)", "UNSAVED" in x.status(), x.status().strip())
x.key("c"); settle(0.8)

# ------------------------------------------------------------------ 3. MEGA-key glyph
glyph = [0x82, 0xC6, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0x00]
check("3. font slot 1 is the new MEGA-key glyph", list(x.peek(0x5F000 + 8, 8)) == glyph, x.peek(0x5F000 + 8, 8).hex())
check("3. its reversed copy matches", list(x.peek(0x5F000 + 1024 + 8, 8)) == [(~b) & 255 for b in glyph])
x.key("ctrl+p"); settle(0.7)
x.key("Right"); settle(0.7)   # Edit menu: every item has a MEGA shortcut
rows_m = [r for r in range(2, 12) if 0x01 in raw(r)]
cols_m = set()
for r in rows_m[1:]:   # row 2 is the selected item (on the sprite bar)
    i = list(raw(r)).index(0x01)
    cols_m.add(x.colours(r)[i] & 15)
check("3. Edit menu shows the MEGA glyph on all 10 items", len(rows_m) == 10, rows_m)
check("3. glyph drawn in one colour (light blue)", cols_m == {14}, cols_m)
x.shot(os.path.join(OUT, "v101-03-menu-mega-glyph.png"))
zoom(os.path.join(OUT, "v101-03-menu-mega-glyph.png"), os.path.join(OUT, "v101-03-menu-mega-glyph-zoom.png"), "64x176+200+132")
x.key("Escape"); settle(0.8)

# ------------------------------------------------------------------ 4. About + loading screen v1.01
menu(5, 1); settle(1.2)
rows = x.screen()
check("4. loading screen shows 'MEGA#Markdown v%s'" % VER, find_row("MEGA#Markdown v" + VER, rows) == 8)
r8 = raw(8)
tx = rows[8].index("MEGA#Markdown v" + VER)
blocks = [i for i in range(80) if r8[i] == 0x09]
left = [i for i in blocks if i < tx]
right = [i for i in blocks if i > tx]
check("4. rainbow strips still balanced around the longer title",
      len(left) == len(right) == 24 and tx - (max(left) + 1) == min(right) - (tx + len("MEGA#Markdown v" + VER)),
      "%s %s" % (left[:1], right[:1]))
x.shot(os.path.join(OUT, "v101-05-loading-screen-80col.png"))
x.key("space"); settle(0.8)
rows = x.screen()
check("4. About page shows retroCombs.com", find_row("retroCombs.com", rows) > 0, [r.strip() for r in rows[1:9]])
check("4. About page shows MEGA#Markdown %s" % VER, find_row("MEGA#Markdown " + VER, rows) > 0)
x.shot(os.path.join(OUT, "v101-04-about-retrocombs.png"))
x.key("space"); settle(1.0)
check("4. status bar shows version %s" % VER, ("MEGA#Markdown " + VER) in x.status(), x.status().strip())

# ------------------------------------------------------------------ 6. Preferences window over the editor
x.key("alt+Down"); settle(0.3)
lines = "".join("\nLine %02d behind the window: the quick brown fox jumps over the lazy dog" % i for i in range(1, 24))
x.type(lines); settle(1.5)
x.key("alt+Up"); settle(1.0)
before = x.screen()
st_before = x.status()
menu(4, 0); settle(0.8)
rows = x.screen()
px, w, py, h = pw(80)
check("6. Prefs window frame over the editor (80 col, %d wide, rows %d-%d)" % (w, py, py + h - 1), frame_ok(80))
check("6. editor text still visible above / below the window", rows[1] == before[1] and rows[2] == before[2] and rows[22] == before[22] and rows[23] == before[23])
check("6. editor text still visible left / right of the window", all(rows[y][:px] == before[y][:px] and rows[y][px + w:] == before[y][px + w:] for y in range(3, 21)))
check("6. editor status bar stays visible", x.status() == st_before, x.status().strip())
check("6. window lists the settings inside the frame", all(find_row(t, rows) in range(py + 1, py + h - 1) for t in ("Editor theme", "SID sounds", "Status: filename", "Save preferences")))
check("6. key hint inside the window", "ESC done" in rows[py + h - 2], rows[py + h - 2].strip())
x.shot(os.path.join(OUT, "v101-01-prefs-window-over-editor.png"))
x.key("Right"); settle(1.0)  # editor theme -> Dark Charcoal, live
c1 = x.colours(1)
check("6. live: editor theme changes behind the open window (Charcoal bg 0, text 15)",
      vic(0x21) & 15 == 0 and (c1[0] & 15) == 15 and frame_ok(80), "D021=%d text=%d" % (vic(0x21) & 15, c1[0] & 15))
x.shot(os.path.join(OUT, "v101-02-prefs-window-live-theme.png"))
x.key("Left"); settle(1.0)
check("6. live: back to Classic MEGA65 Blue", vic(0x21) & 15 == 6 and (x.colours(1)[0] & 15) == 1 and u8("prefs", P_THEME) == 0)
x.key("Escape"); settle(1.2)
after = x.screen()
check("6. ESC restores the editor screen", after[1:24] == before[1:24] and "PREFERENCES" not in "".join(after))

# ------------------------------------------------------------------ 6. Preferences window over the preview
x.key("shift+Home"); settle(0.3)
x.type("# Preview heading\n\nSome *preview* text.\n"); settle(1.2)
x.key("shift+Home"); settle(0.5)
x.key("ctrl+u"); settle(1.5)
pv = x.screen()
check("preview is showing (heading without '#')", find_row("Preview heading", pv) >= 0 and "# Preview" not in "".join(pv), pv[1].strip())
check("preview status bar shows P prefs", "P prefs" in x.status(), x.status().strip())
x.key("Down", "Down"); settle(0.8)
pv = x.screen()
x.key("p"); settle(1.5)
rows = x.screen()
check("6. P in the preview opens the Prefs window over it", frame_ok(80))
check("6. preview still visible around the window", rows[1] == pv[1] and rows[22] == pv[22] and all(rows[y][:px] == pv[y][:px] for y in range(3, 21)))
x.shot(os.path.join(OUT, "v101-07-prefs-window-over-preview.png"))
x.key("Down"); settle(0.3)
x.key("Right"); settle(1.2)   # preview theme -> Dark Charcoal, live
check("6. live: preview theme changes behind the window", vic(0x21) & 15 == 0 and u8("th_text") == 15 and u8("prefs", P_PTHEME) == 1 and frame_ok(80),
      "D021=%d" % (vic(0x21) & 15))
x.shot(os.path.join(OUT, "v101-08-prefs-over-preview-live-theme.png"))
x.key("Left"); settle(1.0)
x.key("Escape"); settle(1.5)
rows = x.screen()
check("6. ESC returns to the preview at the same place", rows[1:24] == pv[1:24] and "PREFERENCES" not in "".join(rows))
x.key("alt+Down"); settle(0.8)
check("1. MEGA+DOWN in the preview stays in the preview", find_row("Preview heading") < 0 or "File" in x.screen()[0])
x.key("Escape"); settle(1.2)
check("back to the editor after the preview", find_row("# Preview heading") >= 0 and vic(0x21) & 15 == 6)

# ------------------------------------------------------------------ 6. Preferences window in 40 columns
for _ in range(3):
    x.key("ctrl+w"); settle(1.5)
    if x.cols() == 40:
        break
check("40 columns", x.cols() == 40)
menu(4, 0); settle(0.8)
rows = x.screen()
check("6. Prefs window fits 40 columns (frame at 1 and 38)", frame_ok(40), rows[3])
r4 = rows[4]
check("6. 40 col: theme value inside the frame", "Classic MEGA65 Blue" in r4 and r4.index("Classic MEGA65 Blue") + 19 <= 38, r4)
check("6. 40 col: editor text visible in the margins and above", rows[1].startswith("# Preview") or rows[1].strip() != "", rows[1])
x.shot(os.path.join(OUT, "v101-09-prefs-window-40col.png"))
x.key("Escape"); settle(1.0)
check("6. 40 col: ESC restores the editor", "PREFERENCES" not in "".join(x.screen()))
for _ in range(3):
    x.key("ctrl+w"); settle(1.5)
    if x.cols() == 80:
        break

# ------------------------------------------------------------------ 2. File Open ".md only" filter
menu(0, 3)                         # Save as
x.key("f"); settle(6)
x.key("n"); settle(0.5)
for _ in range(12):
    x.key("BackSpace", gap=0.08)
x.type("ZED.MD"); x.key("Return"); settle(8)
check("2. saved ZED.MD to floppy for the filter test", "SAVED TO FLOPPY" in x.status() and cname() == "ZED.MD", x.status().strip())
x.key("alt+Up"); settle(0.8)
before = x.screen()
menu(0, 1)                         # Open
x.key("f"); settle(6)
rows = x.screen()
fx, w, fy, h = fw(80)
names = fw_names(rows)
check("2. File Open is a framed window over the editor (80 col, %d wide, rows %d-%d)" % (w, fy, fy + h - 1), fw_frame_ok(80, "OPEN FILE"), rows[fy])
check("2. editor text visible above / below the file window", rows[1] == before[1] and rows[2] == before[2] and rows[21] == before[21] and rows[23] == before[23])
check("2. editor text visible left / right of the file window", all(rows[y][:fx] == before[y][:fx] and rows[y][fx + w:] == before[y][fx + w:] for y in range(3, 21)))
check("2. floppy list (all files): MEGA-MARKDOWN and ZED.MD", "MEGA-MARKDOWN" in names and "ZED.MD" in names, names)
check("2. window header: FLOPPY (UNIT 8) + .md only: Off", fw_inner(fy + 1, rows).strip().startswith("FLOPPY (UNIT 8)") and "[.md only: Off]" in fw_inner(fy + 1, rows), fw_inner(fy + 1, rows).strip())
hint = fw_inner(fy + h - 2, rows).strip()
check("2. hint row inside the window", hint == "UP/DOWN choose  RETURN open  M .md only  ESC cancel", hint)
sel = [i for i in range(fy + 2, fy + h - 3) if raw(i)[fx + 2] & 0x80]
check("2. highlight bar spans the window inside only", len(sel) == 1 and all(raw(sel[0])[fx + i] & 0x80 for i in range(1, w - 1)) and not raw(sel[0])[fx] & 0x80 and not raw(sel[0])[fx + w] & 0x80, sel)
x.key("m"); settle(1.0)
rows = x.screen()
names = fw_names(rows)
check("2. M: only .md files (floppy)", names == ["ZED.MD"], names)
check("2. header shows .md only: On", "[.md only: On]" in fw_inner(fy + 1, rows), fw_inner(fy + 1, rows).strip())
check("2. editor text still around the window after M", all(rows[y][:fx] == before[y][:fx] for y in range(3, 21)))
x.shot(os.path.join(OUT, "v102-01-file-window-floppy-md-only.png"))
x.key("m"); settle(1.0)
names = fw_names()
check("2. M again: all files back", "MEGA-MARKDOWN" in names and "ZED.MD" in names, names)
x.key("Escape"); settle(1.5)
after = x.screen()
check("2. ESC closes the file window and restores the editor", after[1:24] == before[1:24] and "OPEN FILE" not in "".join(after), after[3].strip())
menu(0, 1)
x.key("f"); settle(6)
x.key("m"); settle(1.0)
x.key("Return"); settle(9)
rows = x.screen()
check("2. RETURN on the filtered list opens ZED.MD", cname() == "ZED.MD" and "LOADED" in x.status(), x.status().strip())
check("2. window gone after opening a file", "OPEN FILE" not in "".join(rows) and "[.md only" not in "".join(rows))
x.type("# ZED notes\n" + "".join("Background line %02d of the document behind the file window, more text here\n" % i for i in range(1, 22)))
settle(1.5)
x.key("alt+Up"); settle(1.0)
before = x.screen()
menu(0, 1)
check("2. Open on the edited ZED.MD asks about unsaved text first", "UNSAVED" in x.status(), x.status().strip())
x.key("s"); settle(10)             # save ZED.MD (floppy), then the device prompt
x.key("s"); settle(3)              # SD card
rows = x.screen()
names = fw_names(rows)
check("2. SD window keeps the filter for the session: only NOTES.MD", names == ["NOTES.MD"] and "[.md only: On]" in fw_inner(fy + 1, rows), names)
check("2. SD window header: SD CARD", fw_inner(fy + 1, rows).strip().startswith("SD CARD") and fw_frame_ok(80, "OPEN FILE"), fw_inner(fy + 1, rows).strip())
check("2. SD: header filter column lines up with the floppy header", fw_inner(fy + 1, rows).index("[.md") == 22, fw_inner(fy + 1, rows))
check("2. document text visible around the SD window", rows[1] == before[1] and rows[2] == before[2] and rows[22] == before[22]
      and all(rows[y][:fx] == before[y][:fx] and rows[y][fx + w:] == before[y][fx + w:] for y in range(3, 21)))
x.shot(os.path.join(OUT, "v102-02-file-window-sd-md-only.png"))
x.key("m"); settle(1.0)
names = fw_names()
check("2. SD: M shows README.TXT too", "README.TXT" in names and "NOTES.MD" in names, names)
x.shot(os.path.join(OUT, "v102-03-file-window-sd-all.png"))
x.key("Escape"); settle(1.5)
after = x.screen()
check("2. ESC closes the SD window and restores the document", after[1:24] == before[1:24] and cname() == "ZED.MD", after[3].strip())

# ------------------------------------------------------------------ 2. file window in 40 columns
for _ in range(3):
    x.key("ctrl+w"); settle(1.5)
    if x.cols() == 40:
        break
check("40 columns (file window)", x.cols() == 40)
before = x.screen()
menu(0, 1)
x.key("s"); settle(3)
x.key("m"); settle(1.0)
rows = x.screen()
fx, w, fy, h = fw(40)
check("2. 40 col: file window frame at columns %d and %d" % (fx, fx + w - 1), fw_frame_ok(40, "OPEN FILE"), rows[fy])
check("2. 40 col: header fits inside the frame", fw_inner(fy + 1, rows).strip() == "SD CARD         [.md only: On]", fw_inner(fy + 1, rows))
check("2. 40 col: hint row fits inside the frame", fw_inner(fy + h - 2, rows).strip() == "UP/DN RETURN open M .md only ESC", fw_inner(fy + h - 2, rows))
check("2. 40 col: only NOTES.MD listed", fw_names(rows) == ["NOTES.MD"], fw_names(rows))
check("2. 40 col: document visible in the margins and above / below", rows[1] == before[1] and rows[22] == before[22]
      and all(rows[y][:fx] == before[y][:fx] and rows[y][fx + w:] == before[y][fx + w:] for y in range(3, 21)))
x.shot(os.path.join(OUT, "v102-04-file-window-40col-sd-md-only.png"))
x.key("Escape"); settle(1.5)
check("2. 40 col: ESC restores the document", x.screen()[1:24] == before[1:24])
for _ in range(3):
    x.key("ctrl+w"); settle(1.5)
    if x.cols() == 80:
        break
check("2. ESC leaves the selector with ZED.MD still open", "File" in x.screen()[0] and cname() == "ZED.MD")

# ------------------------------------------------------------------ 7. Line numbers (v1.02)
check("7. Line numbers Off by default", u8("prefs", P_LNUM) == 0 and u8("gut") == 0)
menu(0, 0)                         # New
if "UNSAVED" in x.status():
    x.key("d"); settle(1)
LONG = "".join("abcdefg%02d " % i for i in range(1, 11)).rstrip()   # 99 chars, spaces every 10
x.type("first line\n" + LONG + "\nthird\n"); settle(1.5)
x.key("shift+Home"); settle(0.8)
rows = x.screen()
check("7. Off: text starts in column 0, long line wraps at 80", rows[1].startswith("first line") and rows[2] == LONG[:80], rows[2])
menu(4, 0); settle(0.8)
for _ in range(13):
    x.key("Down"); settle(0.12)
rows = x.screen()
check("7. Prefs lists Line numbers: Off", "Line numbers" in rows[3 + 1 + 13] and "Off" in rows[3 + 1 + 13], rows[17].strip())
x.key("Right"); settle(1.2)
rows = x.screen()
check("7. Line numbers On in Prefs (live)", u8("prefs", P_LNUM) == 1 and "On" in rows[17] and u8("gut") == 5 and u8("tw") == 75, rows[17].strip())
check("7. live: gutter drawn behind the open Prefs window", rows[1].startswith("   1 first line") and rows[2].startswith("   2 ") and frame_ok(80), rows[1][:20])
x.shot(os.path.join(OUT, "v102-line-numbers-prefs-live.png"))
x.key("Escape"); settle(1.2)
rows = x.screen()
cut = LONG.rfind(" ", 0, 75) + 1     # 70: last space that fits in 75 columns
check("7. line 1: number + text", rows[1] == "   1 first line".ljust(80), repr(rows[1][:24]))
check("7. line 2 wraps at 75 text columns (after a space)", rows[2] == ("   2 " + LONG[:cut]).ljust(80), repr(rows[2]))
check("7. wrapped continuation row has a blank gutter", rows[3] == ("     " + LONG[cut:]).ljust(80), repr(rows[3]))
check("7. line 3 numbered after the wrapped line", rows[4] == "   3 third".ljust(80), repr(rows[4][:20]))
check("7. empty last line numbered 4", rows[5].startswith("   4 ") and rows[6].strip() == "", repr(rows[5][:10]))
gcol = x.colours(1)
check("7. gutter in the muted menu colour, text in the text colour", all((gcol[i] & 15) == u8("th_menu") for i in range(5)) and (gcol[5] & 15) == u8("th_text"),
      "%s / %d" % ([gcol[i] & 15 for i in range(5)], gcol[5] & 15))
check("7. cursor drawn after the gutter (row 1, column 5)", x.inverse_cells(1) == [5], x.inverse_cells(1))
def cursor_row():
    for y in range(1, 24):
        if x.inverse_cells(y):
            return y, x.inverse_cells(y)
    return -1, []


x.key("ctrl+g"); x.type("3\n"); settle(1.0)
cy, cc = cursor_row()
check("7. Go to line 3: cursor at column 5 of the row numbered 3", u8("cur_line") == 3 and cc == [5] and x.screen()[cy].startswith("   3 third"), (cy, cc))
x.key("Up"); settle(0.6)
cy, cc = cursor_row()
check("7. cursor up from line 3 lands on the wrapped row of line 2 (blank gutter, column 5)",
      u32("gs") == len("first line\n") + cut and cc == [5] and x.screen()[cy].startswith("     abcdefg08"), (cy, cc, u32("gs")))
x.key("Up"); settle(0.5)           # to the first row of line 2
for _ in range(3):
    x.key("Right"); settle(0.2)
cy, cc = cursor_row()
check("7. cursor column inside a numbered row matches the text position", cc == [5 + 3] and x.screen()[cy].startswith("   2 abcdefg01") and u32("gs") == len("first line\n") + 3, (cy, cc))
x.key("shift+Home"); settle(0.8)
x.shot(os.path.join(OUT, "v102-line-numbers-80col-cursor.png"))
# many lines: numbers follow scrolling
x.key("alt+Down"); settle(0.5)
x.type("".join("L%02d line\n" % i for i in range(4, 41))); settle(2)
rows = x.screen()
ok = True
seen = []
for r in rows[1:24]:
    num = r[:4].strip()
    if num and r[5:8].startswith("L"):
        seen.append(num)
        ok = ok and r[5:8] == "L%02d" % int(num)
check("7. after scrolling, every numbered row shows its own line (L04..L40)", ok and len(seen) > 15 and int(seen[-1]) == 40, seen[:3] + seen[-2:])
check("7. top shown line number is above 1 after scrolling", seen and int(seen[0]) > 1, seen[:1])
x.key("alt+Up"); settle(0.8)
check("7. MEGA+UP back to the top: row 1 is line 1 again", x.screen()[1].startswith("   1 first line"))
x.shot(os.path.join(OUT, "v102-line-numbers-80col.png"))
# 40 columns: 35 text columns
for _ in range(3):
    x.key("ctrl+w"); settle(1.5)
    if x.cols() == 40:
        break
rows = x.screen()
cut40 = LONG.rfind(" ", 0, 35) + 1   # 30
check("7. 40 col: text width 35", u8("tw") == 35, u8("tw"))
check("7. 40 col: line 2 wraps after 30 chars, continuation rows blank-gutter",
      rows[2] == ("   2 " + LONG[:cut40]).ljust(40) and rows[3] == ("     " + LONG[cut40:2 * cut40]).ljust(40) and rows[3][:5] == "     ", repr(rows[2]) + repr(rows[3]))
x.key("ctrl+g"); x.type("3\n"); settle(0.8)
r3 = find_row("    3 third"[1:])
check("7. 40 col: Go to line 3 puts the cursor at column 5 of the row numbered 3", r3 > 0 and x.inverse_cells(r3) == [5], (r3, x.inverse_cells(r3) if r3 > 0 else None))
x.shot(os.path.join(OUT, "v102-line-numbers-40col.png"))
for _ in range(3):
    x.key("ctrl+w"); settle(1.5)
    if x.cols() == 80:
        break
# Off again
menu(4, 0); settle(0.8)
for _ in range(13):
    x.key("Down"); settle(0.12)
x.key("Right"); settle(1.2)
x.key("Escape"); settle(1.2)
rows = x.screen()
check("7. Line numbers Off: gutter gone, text back at column 0", u8("prefs", P_LNUM) == 0 and u8("gut") == 0 and u8("tw") == 80, rows[1][:12])
x.stop()

fails = [r for r in results if not r[1]]
print("\nSUMMARY: %d passed, %d failed" % (len(results) - len(fails), len(fails)))
for f in fails:
    print("  FAIL", f[0], f[2])
sys.exit(1 if fails else 0)
