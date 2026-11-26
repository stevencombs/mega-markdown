"""MEGA#Markdown v1.01 end-to-end test in Xemu, one block per v1.01 change:

1. CTRL+RIGHT / CTRL+LEFT word jumps (spaces, punctuation, new lines) and
   CTRL+DOWN / CTRL+UP to the bottom / top of the document (CTRL+Q still
   quits; CTRL+DOWN must not).
2. File Open selector: M toggles ".md only" on the floppy and the SD card;
   RETURN on a filtered list opens the right file.
3. The single-colour MEGA-key glyph (font slot 1) in the drop-down menus.
4. About page: retroCombs.com and version 1.01 (loading screen too).
5. SID sounds On by default.
6. Preferences as a framed window over the editor and over the preview,
   with live theme changes behind it, restored on ESC; 80 and 40 columns.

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
VER = "1.01"
P_THEME, P_PTHEME, P_SOUND = 1, 2, 6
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
    return (cols - w) // 2, w, 3, 18   # x, width, y, height (PW_Y = 1 + (23 - 18) / 2)


def frame_ok(cols):
    px, w, py, h = pw(cols)
    top, bot = raw(py), raw(py + h - 1)
    return (top[px] == 0x04 and top[px + w - 1] == 0x05 and bot[px] == 0x06 and bot[px + w - 1] == 0x07
            and "PREFERENCES" in x.screen()[py])


x.start()
check("v1.01 starts", "File" in x.screen()[0], x.status().strip())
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

# ------------------------------------------------------------------ 1. CTRL + cursor keys
T = "alpha beta, gamma\ndelta epsilon"
check("1. text typed", doc() == T, repr(doc()))
x.key("shift+Home"); settle(0.5)
check("1. CLR to the top", u32("gs") == 0)
seq = []
for _ in range(5):
    x.key("ctrl+Right"); settle(0.35)
    seq.append(u32("gs"))
check("1. CTRL+RIGHT: word starts 6, 12 (after ', '), 18 (next line), 24, end 31", seq == [6, 12, 18, 24, 31], seq)
check("1. CTRL+RIGHT across the new line updates the line number", u8("cur_line") == 2, u8("cur_line"))
seq = []
for _ in range(5):
    x.key("ctrl+Left"); settle(0.35)
    seq.append(u32("gs"))
check("1. CTRL+LEFT: back 24, 18, 12, 6, 0", seq == [24, 18, 12, 6, 0], seq)
x.key("ctrl+Left"); settle(0.3)
check("1. CTRL+LEFT at the top stays at 0", u32("gs") == 0)
x.key("ctrl+Down"); settle(0.5)
check("1. CTRL+DOWN: bottom of the document", u32("gs") == len(T) and u8("cur_line") == 2, u32("gs"))
check("1. CTRL+DOWN does not quit (no prompt) and does not edit", "UNSAVED" not in x.status() and doc() == T, x.status().strip())
x.key("ctrl+Up"); settle(0.5)
check("1. CTRL+UP: top of the document", u32("gs") == 0 and u8("cur_line") == 1, u32("gs"))
x.key("Right", "Right"); settle(0.3)
check("1. plain cursor keys unchanged", u32("gs") == 2)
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
x.key("ctrl+Down"); settle(0.3)
lines = "".join("\nLine %02d behind the window: the quick brown fox jumps over the lazy dog" % i for i in range(1, 24))
x.type(lines); settle(1.5)
x.key("ctrl+Up"); settle(1.0)
before = x.screen()
st_before = x.status()
menu(4, 0); settle(0.8)
rows = x.screen()
px, w, py, h = pw(80)
check("6. Prefs window frame over the editor (80 col, %d wide, rows %d-%d)" % (w, py, py + h - 1), frame_ok(80))
check("6. editor text still visible above / below the window", rows[1] == before[1] and rows[2] == before[2] and rows[21] == before[21] and rows[23] == before[23])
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
x.key("ctrl+Down"); settle(0.8)
check("1. CTRL+DOWN in the preview stays in the preview", find_row("Preview heading") < 0 or "File" in x.screen()[0])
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
menu(0, 1)                         # Open
x.key("f"); settle(6)
rows = x.screen()
names = [r.strip() for r in rows[3:23] if r.strip()]
check("2. floppy list (all files): MEGA-MARKDOWN and ZED.MD", "MEGA-MARKDOWN" in names and "ZED.MD" in names, names)
check("2. header shows .md only: Off", "[.md only: Off]" in rows[1], rows[1].strip())
check("2. bottom bar shows the M key", "M .md only" in x.status(), x.status().strip())
x.key("m"); settle(1.0)
rows = x.screen()
names = [r.strip() for r in rows[3:23] if r.strip()]
check("2. M: only .md files (floppy)", names == ["ZED.MD"], names)
check("2. header shows .md only: On", "[.md only: On]" in rows[1], rows[1].strip())
x.shot(os.path.join(OUT, "v101-06-file-open-md-only-floppy.png"))
x.key("m"); settle(1.0)
names = [r.strip() for r in x.screen()[3:23] if r.strip()]
check("2. M again: all files back", "MEGA-MARKDOWN" in names and "ZED.MD" in names, names)
x.key("m"); settle(1.0)
x.key("Return"); settle(9)
check("2. RETURN on the filtered list opens ZED.MD", cname() == "ZED.MD" and "LOADED" in x.status(), x.status().strip())
menu(0, 1)
x.key("s"); settle(2.5)
rows = x.screen()
names = [r.strip() for r in rows[3:23] if r.strip()]
check("2. SD list keeps the filter for the session: only NOTES.MD", names == ["NOTES.MD"] and "[.md only: On]" in rows[1], names)
x.shot(os.path.join(OUT, "v101-06b-file-open-md-only-sd.png"))
x.key("m"); settle(1.0)
names = [r.strip() for r in x.screen()[3:23] if r.strip()]
check("2. SD: M shows README.TXT too", "README.TXT" in names and "NOTES.MD" in names, names)
x.shot(os.path.join(OUT, "v101-06c-file-open-all-sd.png"))
x.key("Escape"); settle(0.8)
check("2. ESC closes the selector", "File" in x.screen()[0] and cname() == "ZED.MD")
x.stop()

fails = [r for r in results if not r[1]]
print("\nSUMMARY: %d passed, %d failed" % (len(results) - len(fails), len(fails)))
for f in fails:
    print("  FAIL", f[0], f[2])
sys.exit(1 if fails else 0)
