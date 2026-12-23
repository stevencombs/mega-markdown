"""MEGA#Markdown v1.03 end-to-end test in Xemu:

1. SHIFT + cursor keys select text. The MEGA65 sends cursor LEFT / UP as
   right SHIFT + cursor RIGHT / DOWN, so the typing queue ($D610) gives $9D
   / $91 for plain LEFT / UP *and* for SHIFT + RIGHT / DOWN; MODKEY ($D60A)
   and $D60F / the $D613 matrix tell them apart (editor.c shift_sel). The
   test first records the raw $D610 / $D60A / $D60F / $D611 values for each
   key with the CPU stopped, then checks: SHIFT + LEFT / RIGHT / UP / DOWN
   start a selection at the cursor and extend / shrink it; plain cursor keys
   never select and clear a SHIFT selection; the highlight (reversed, yellow
   colour RAM); right SHIFT too; Copy, Cut, DEL, typing over, MEGA+B and the
   Format menu on a SHIFT selection (one undo step each); Mark (MEGA+K)
   selections still grow with plain cursor keys.
2. MEGA+key shortcuts for every Format menu item (MEGA+1/2/3, B, I, T, M,
   *, +, @, J, S, -): each gives the same text as the menu item, is one
   undo step, wraps / prefixes a SHIFT selection; MEGA+. still types '|'.
3. The Format menu shows every shortcut (MEGA glyph + key) right-aligned
   with at least 2 spaces after the longest label, inside the screen, in
   80 and 40 columns; Format > Horizontal rule from the menu.
4. Version 1.03: status bar, loading screen, About, Help page 3, Help as
   a floating window (Tier 1: 3 pages, frame / title / text placement in 80
   and 40 columns, editor text kept around it, clean redraw); the menu
   overlay (v1.03) swaps cleanly with the preview, Prefs and file overlays;
   the store fits bank 1 below the file list at $18000.

usage: v103_test.py <prg> <elf> <outdir> <sd.img> <data.d81>
Needs MM_ROM, an Xvfb display (see README) and NM pointing at llvm-nm.
"""
import sys, os, subprocess, time, struct
from xm import Xemu, ENV

PRG, ELF, OUT, SD, D81 = sys.argv[1:6]
os.makedirs(OUT, exist_ok=True)
NM = os.environ.get("NM", "llvm-nm")
sym = {}
for l in subprocess.run([NM, ELF], capture_output=True, text=True).stdout.splitlines():
    f = l.split()
    if len(f) == 3:
        sym[f[2]] = int(f[0], 16)
BUF, BUFSZ = 0x40000, 0x14000
NO_MARK = 0xFFFFFFFF
VER = "0.7 Beta"  # v0.7 Beta build (the v1.03 checks still apply)
results = []


def check(name, cond, info=""):
    results.append((name, bool(cond), info))
    print(("PASS " if cond else "FAIL ") + name + ("  [" + str(info) + "]" if info != "" else ""), flush=True)


def settle(t=0.5):
    time.sleep(t)


x = Xemu(PRG, SD, D81)


def u8(s, off=0):
    return x.peek(sym[s] + off, 1)[0]


def u32(s):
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


def menu(m, item):
    x.key("ctrl+p"); settle(0.7)
    for _ in range(m):
        x.key("Right"); settle(0.25)
    for _ in range(item):
        x.key("Down"); settle(0.15)
    x.key("Return"); settle(0.8)


def new_doc(text=""):
    """File > New (discarding), then type text; cursor at the end."""
    menu(0, 0)
    if "UNSAVED" in x.status():
        x.key("d"); settle(1.0)
    if text:
        x.type(text); settle(0.4)


def k(*names, t=0.3):
    for n in names:
        x.key(n); settle(t)


def hold(mod, key):
    """Press key while mod is held, keeping key down for a moment."""
    subprocess.run(["xdotool", "keydown", mod], env=ENV); time.sleep(0.15)
    subprocess.run(["xdotool", "keydown", key], env=ENV); time.sleep(0.25)
    subprocess.run(["xdotool", "keyup", key], env=ENV); time.sleep(0.1)
    subprocess.run(["xdotool", "keyup", mod], env=ENV); time.sleep(0.3)


def sel():
    m = u32("mark")
    return (u32("gs"), None if m == NO_MARK else m)


def to80():
    for _ in range(3):
        if x.cols() == 80:
            return
        x.key("ctrl+w"); settle(1.5)


def to40():
    for _ in range(3):
        if x.cols() == 40:
            return
        x.key("ctrl+w"); settle(1.5)


x.start()
check("v%s starts" % VER, "File" in x.screen()[0], x.status().strip())

# ------------------------------------------------------------------ 0. raw key registers
# CPU stopped (uartmon t1): read what the hardware gives for each key.
x.mon("t1")
regs = {}
for name in ["Left", "Right", "Up", "Down", "shift+Left", "shift+Right", "shift+Up", "shift+Down"]:
    for _ in range(8):
        x.poke(0xFFD3610, [0])
    keys = name.split("+")
    for kk in keys:
        subprocess.run(["xdotool", "keydown", kk], env=ENV); time.sleep(0.1)
    time.sleep(0.25)
    b = x.peek(0xFFD3600, 0x20)
    regs[name] = (b[0x10], b[0x0A] & 0x7F, b[0x0F] & 3, b[0x11] & 0x7F)
    for kk in reversed(keys):
        subprocess.run(["xdotool", "keyup", kk], env=ENV); time.sleep(0.1)
    time.sleep(0.2)
for _ in range(8):
    x.poke(0xFFD3610, [0])
x.mon("t0")
settle(0.5)
print("raw key registers (D610 ascii, D60A modkey, D60F left/up, D611 held):")
for n, v in regs.items():
    print("  %-12s D610=$%02X D60A=$%02X D60F=$%02X D611=$%02X" % ((n,) + v))
expect = {"Left": (0x9D, 2, 1), "Right": (0x1D, 0, 0), "Up": (0x91, 2, 2), "Down": (0x11, 0, 0),
          "shift+Left": (0x9D, 3, 1), "shift+Right": (0x9D, 1, 0), "shift+Up": (0x91, 3, 2), "shift+Down": (0x91, 1, 0)}
check("0. $D610/$D60A/$D60F per key as documented in editor.c (LEFT = $9D + right SHIFT bit + $D60F.0; SHIFT+RIGHT = $9D + left SHIFT bit)",
      all(regs[n][:3] == e for n, e in expect.items()), {n: tuple("%02X" % v for v in regs[n]) for n in regs})

to80()
check("80 columns", x.cols() == 80)

# ------------------------------------------------------------------ 4. version
st = x.status()
check("4. status bar shows MEGA#Markdown %s" % VER, ("MEGA#Markdown " + VER) in st, st.strip())

# FLIST moved to bank 1 $18000 (v1.03): the file window still lists the floppy
menu(0, 1)
x.key("f"); settle(6)                # floppy
rows = x.screen()
fl = x.peek(0x18000, 32)
check("4. Open... file window lists the floppy (file list now at $18000)",
      find_row("MEGA-MARKDOWN", rows) > 0 and b"MEGA-MARKDOWN" in fl, fl[:17])
x.key("Escape"); settle(1.0)
check("4. ESC closes the file window", find_row("FLOPPY (UNIT 8)") < 0)
check("4. store image fits bank 1 below the file list ($12000-$%05X < $18000)" % (0x12000 + sym["__store_len"] - 1),
      sym["__store_len"] <= 0x6000, hex(sym["__store_len"]))
check("4. hi code ends below the overlay window", sym["__hi_end"] <= 0xB9D0, hex(sym["__hi_end"]))

# ------------------------------------------------------------------ 1. SHIFT + cursor selection
T = "alpha beta gamma\ndelta epsilon\nzeta"
new_doc(T)
check("1. text typed", doc() == T, repr(doc()))
k("shift+Home")
check("1. CLR to the top, no selection", sel() == (0, None), sel())
k("Right", "Right")
check("1. plain RIGHT x2 moves, no selection", sel() == (2, None), sel())
k("shift+Right", "shift+Right", "shift+Right")
check("1. SHIFT+RIGHT x3: anchor at 2, cursor 5", sel() == (5, 2), sel())
inv = x.inverse_cells(1)
colr = x.colours(1)
check("1. selection highlighted: reversed cells 2-4 (+ cursor 5)", inv == [2, 3, 4, 5], inv)
check("1. selection colour yellow (COL_SEL 7) on cells 2-4 only", [c & 15 for c in colr[2:5]] == [7, 7, 7] and colr[1] & 15 != 7 and colr[5] & 15 != 7, list(colr[:7]))
check("1. status bar shows SEL", "SEL" in x.status(), x.status().strip())
x.shot(os.path.join(OUT, "v103-01-shift-select-80col.png"))
k("shift+Left")
check("1. SHIFT+LEFT shrinks it: cursor 4, anchor 2", sel() == (4, 2), sel())
k("Left")
check("1. plain LEFT clears the selection and moves left", sel() == (3, None), sel())
check("1. no highlight left", [c & 15 for c in x.colours(1)[:20]].count(7) == 0)
k("shift+Down")
check("1. SHIFT+DOWN from 3: cursor 20 (line 2 col 3), anchor 3", sel() == (20, 3), sel())
k("shift+Down")
check("1. SHIFT+DOWN again: line 3 (cursor 34), anchor 3", sel() == (34, 3), sel())
inv2 = x.inverse_cells(2)
check("1. multi-line selection highlights all of line 2", len(inv2) >= 13, inv2)
x.shot(os.path.join(OUT, "v103-02-shift-select-multiline.png"))
k("shift+Up")
check("1. SHIFT+UP shrinks it to line 2", sel() == (20, 3), sel())
k("shift+Up", "shift+Up")
check("1. SHIFT+UP back to the anchor (empty selection); on the top row it stays", sel() == (3, 3), sel())
k("Down")
check("1. plain DOWN clears the selection and moves down", sel()[1] is None and u8("cur_line") == 2, sel())
k("shift+Left", "shift+Left")
check("1. SHIFT+LEFT with no selection anchors at the cursor (20)", sel() == (18, 20), sel())
k("Up")
check("1. plain UP clears the selection and moves up", sel() == (1, None), sel())
k("shift+Right")
k("Right")
check("1. plain RIGHT clears the selection", sel() == (3, None), sel())
k("shift+Up")
k("Down")
check("1. plain DOWN after SHIFT+UP clears it", sel()[1] is None, sel())
# plain cursor keys never start a selection
k("shift+Home")
k("Right", "Right", "Right", "Down", "Left", "Up", "Left", "Down", "Right", "Up", t=0.2)
check("1. plain LEFT/RIGHT/UP/DOWN never select (cursor 2)", sel() == (2, None), sel())
check("1. plain cursor keys do not edit", doc() == T, repr(doc()))
# right SHIFT
hold("Shift_R", "Right"); hold("Shift_R", "Right")
check("1. right SHIFT + RIGHT selects forward", sel() == (4, 2), sel())
hold("Shift_R", "Left")
check("1. right SHIFT + LEFT shrinks it", sel() == (3, 2), sel())
hold("Shift_R", "Down")
check("1. right SHIFT + DOWN extends a line down", sel() == (20, 2), sel())
hold("Shift_R", "Up")
check("1. right SHIFT + UP back up", sel() == (3, 2), sel())
k("Left")
check("1. LEFT clears it", sel()[1] is None)

# Copy / Cut / DEL / typing / format on a SHIFT selection
k("shift+Home"); k("Right", t=0.1); k("Right", "Right", "Right", "Right", "Right", t=0.1)
k("shift+Right", "shift+Right", "shift+Right", "shift+Right", t=0.2)
check("1. SHIFT selects 'beta'", sel() == (10, 6), sel())
k("ctrl+c")
check("1. Copy a SHIFT selection: 4 chars, selection cleared", "COPIED 4" in x.status() and sel()[1] is None, x.status().strip())
k("alt+Down"); k("ctrl+v", t=0.6)
check("1. Paste puts 'beta' at the end", doc() == T + "beta", repr(doc()[-10:]))
k("ctrl+z", t=0.6)
check("1. undo the paste", doc() == T)
k("shift+Home"); k("Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", t=0.1)
k("shift+Right", "shift+Right", "shift+Right", "shift+Right", "shift+Right", t=0.2)
check("1. SHIFT selects 'gamma'", sel() == (16, 11), sel())
k("ctrl+x", t=0.6)
check("1. Cut a SHIFT selection", doc() == T.replace("gamma", "", 1) and "CUT 5" in x.status(), repr(doc()[:20]))
k("ctrl+z", t=0.6)
check("1. one undo restores the cut", doc() == T)
k("shift+Home"); k("shift+Right", "shift+Right", "shift+Right", "shift+Right", "shift+Right", t=0.2)
k("BackSpace", t=0.6)
check("1. DEL deletes a SHIFT selection", doc() == T[5:], repr(doc()[:12]))
k("ctrl+z", t=0.6)
check("1. one undo restores it", doc() == T)
k("shift+Home"); k("shift+Right", "shift+Right", "shift+Right", "shift+Right", "shift+Right", t=0.2)
x.type("omega"); settle(0.4)
check("1. typing replaces a SHIFT selection", doc() == "omega" + T[5:], repr(doc()[:12]))
k("ctrl+z", t=0.6)
check("1. one undo restores it", doc() == T, repr(doc()[:12]))
k("shift+Home"); k("shift+Right", "shift+Right", "shift+Right", "shift+Right", "shift+Right", t=0.2)
k("alt+b", t=0.8)
check("1. MEGA+B wraps a SHIFT selection", doc() == "**alpha**" + T[5:], repr(doc()[:14]))
k("ctrl+z", t=0.6)
check("1. one undo restores it", doc() == T, repr(doc()[:12]))
k("shift+Home"); k("shift+Right", "shift+Right", "shift+Right", "shift+Right", "shift+Right", t=0.2)
menu(2, 4); settle(0.5)
check("1. Format > Italic wraps a SHIFT selection", doc() == "*alpha*" + T[5:], repr(doc()[:14]))
k("ctrl+z", t=0.6)
check("1. one undo restores it", doc() == T)
# Mark (MEGA+K) still grows with plain cursor keys
k("shift+Home"); k("ctrl+k"); k("Right", "Right", "Right")
check("1. Mark (CTRL/MEGA+K): plain RIGHT still extends it", sel() == (3, 0), sel())
k("Down")
check("1. Mark: plain DOWN extends it", sel() == (20, 0), sel())
k("ctrl+k")
check("1. Mark again clears it", sel()[1] is None)

# 40 columns
to40()
check("40 columns", x.cols() == 40)
k("shift+Home"); k("Right", "Right")
k("shift+Right", "shift+Right", "shift+Right", "shift+Down")
check("1. 40 col: SHIFT+RIGHT x3, SHIFT+DOWN", sel() == (22, 2), sel())
inv = x.inverse_cells(1)
check("1. 40 col: highlight from column 2 to the end of line 1", inv[:3] == [2, 3, 4] and 15 in inv, inv)
x.shot(os.path.join(OUT, "v103-03-shift-select-40col.png"))
k("Left")
check("1. 40 col: plain LEFT clears", sel() == (21, None), sel())
to80()

# ------------------------------------------------------------------ 2. Format shortcuts
def short(name, text, key, expect, setup=None, typed=None, msel=None):
    new_doc(text)
    if setup:
        setup()
    x.key(key); settle(0.8)
    if typed:
        x.type(typed); settle(0.4)
    d = doc()
    check("2. %s (%s)" % (name, key.replace("alt+", "MEGA+")), d == expect, repr(d))
    if msel is not None:
        check("2. %s: placeholder selected" % name, sel()[1] is not None and doc()[min(sel()):max(sel())] == msel, sel())
    x.key("ctrl+z"); settle(0.6)
    if typed:
        x.key("ctrl+z"); settle(0.6)
    check("2. %s: one undo step restores" % name, doc() == text, repr(doc()))


def home():
    x.key("Home"); settle(0.2)


def selw():  # SHIFT-select "word" in "say word"
    x.key("Home"); settle(0.1)
    for _ in range(4):
        x.key("Right"); settle(0.08)
    for _ in range(4):
        x.key("shift+Right"); settle(0.12)


def sel2():  # SHIFT-select into both lines of "one\ntwo"
    x.key("shift+Home"); settle(0.2)
    x.key("shift+Down"); settle(0.2)
    x.key("shift+Right"); settle(0.2)


short("Heading 1", "Title", "alt+1", "# Title", home)
short("Heading 2", "Title", "alt+2", "## Title")
short("Heading 3", "Title", "alt+3", "### Title")
short("Bold", "say ", "alt+b", "say **bold**", msel="bold")
short("Italic", "say ", "alt+i", "say *italic*", msel="italic")
short("Inline code", "say ", "alt+t", "say `code`", msel="code")
short("Inline code on a SHIFT selection", "say word", "alt+t", "say `word`", selw)
short("Code block", "", "alt+m", "```\ncode\n```", msel="code")
short("Code block on a SHIFT selection", "say word", "alt+m", "say \n```\nword\n```", selw)
short("Bullet list", "item", "alt+bracketright", "* item")
short("Bullet list on 2 SHIFT-selected lines", "one\ntwo", "alt+bracketright", "* one\n* two", sel2)
short("Numbered list on 2 SHIFT-selected lines", "one\ntwo", "alt+KP_Add", "1. one\n2. two", sel2)
short("Blockquote", "quote", "alt+bracketleft", "> quote")
short("Link", "see ", "alt+j", "see [text](url)", msel="text")
short("Link on a SHIFT selection", "say word", "alt+j", "say [word](url)", selw)
short("Image", "", "alt+s", "![alt](image)", msel="alt")
short("Horizontal rule (mid-line)", "para", "alt+minus", "para\n\n---\n")
short("Horizontal rule (after a text line)", "para\n", "alt+minus", "para\n\n---\n")
short("Horizontal rule (empty document)", "", "alt+minus", "---\n")
short("Bold typed over the placeholder", "", "alt+b", "**X**", typed="X")
new_doc("")
x.key("alt+period"); settle(0.4)
x.key("bracketright"); x.key("minus"); x.key("KP_Add"); x.key("bracketleft"); settle(0.5)
check("2. MEGA+. still types '|'; plain * - + @ still type", doc() == "|*-+@", repr(doc()))
new_doc("x")
x.key("alt+1"); settle(0.6)
check("2. MEGA+1 on a line: heading, cursor kept after the text", doc() == "# x" and u32("gs") == 3, (repr(doc()), u32("gs")))

# ------------------------------------------------------------------ 3. Format menu display
LABELS = ["Heading 1", "Heading 2", "Heading 3", "Bold", "Italic", "Inline code", "Code block",
          "Bullet list", "Numbered list", "Blockquote", "Link", "Image", "Horizontal rule", "Task item"]  # v1.04: + Task item
KEYS = ["1", "2", "3", "B", "I", "T", "M", "*", "+", "@", "J", "S", "-", "5"]


def check_menu(c):
    x.key("ctrl+p"); settle(0.7)
    x.key("Right"); settle(0.3); x.key("Right"); settle(0.9)
    rows = x.screen()
    ok, info = True, []
    gx = None
    for i, (lab, key) in enumerate(zip(LABELS, KEYS)):
        y = 2 + i
        r = raw(y)
        if lab not in rows[y]:
            ok = False; info.append("no %s on row %d" % (lab, y)); continue
        g = list(r).index(0x01) if 0x01 in r else -1
        if g < 0 or chr(r[g + 1] & 0x7F) != key:
            ok = False; info.append("row %d shortcut %r" % (y, rows[y])); continue
        gx = g if gx is None else gx
        if g != gx:
            ok = False; info.append("row %d glyph col %d != %d" % (y, g, gx))
        end = rows[y].index(lab) + len(lab)
        if g - end < 2:
            ok = False; info.append("%s crowds its shortcut" % lab)
        cc = x.colours(y)
        if i != 0 and ((cc[g] & 15) != 14 or (cc[g + 1] & 15) != 14):  # row 0 has the highlight bar
            ok = False; info.append("row %d colour %d/%d" % (y, cc[g], cc[g + 1]))
    check("3. %d col: Format menu shows all %d shortcuts right-aligned (MEGA glyph + key), 2+ spaces after the labels" % (c, len(LABELS)), ok, info or gx)
    fr = raw(1)
    left = list(fr).index(0x04) if 0x04 in fr else -1
    right = list(fr).index(0x05) if 0x05 in fr else -1
    check("3. %d col: Format box inside the screen, frame after the shortcuts" % c, 0 <= left < right < c and gx is not None and right == gx + 3, (left, right, gx))
    bot = raw(2 + len(LABELS))
    check("3. %d col: box bottom row under the last item" % c, 0x06 in bot and 0x07 in bot)


new_doc("")
check_menu(80)
x.shot(os.path.join(OUT, "v103-04-format-menu-shortcuts-80col.png"))
x.key("Escape"); settle(0.8)
to40()
check_menu(40)
x.shot(os.path.join(OUT, "v103-05-format-menu-shortcuts-40col.png"))
x.key("Escape"); settle(0.8)
to80()
new_doc("para")
menu(2, 12); settle(0.5)
check("3. Format > Horizontal rule from the menu", doc() == "para\n\n---\n", repr(doc()))
# Edit menu unchanged (10 MEGA shortcuts)
x.key("ctrl+p"); settle(0.7); x.key("Right"); settle(0.9)
rows_m = [r for r in range(2, 12) if 0x01 in raw(r)]
check("3. Edit menu still shows its 10 MEGA shortcuts", len(rows_m) == 10, rows_m)
x.key("Escape"); settle(0.8)

# ------------------------------------------------------------------ 4. overlays, help, about, loading screen
new_doc("# Title\n\nSome *text*.")
x.key("ctrl+u"); settle(1.5)
pv = "".join(x.screen())
check("4. preview overlay after the menu overlay", "Title" in pv and "text" in pv)
x.key("Escape"); settle(1.0)
k("alt+Up"); k("alt+Right")
check("4. MEGA+RIGHT (now in the menu/Format overlay) after the preview", u32("gs") == 2, u32("gs"))
x.key("ctrl+p"); settle(0.7); x.key("Right"); x.key("Right"); settle(0.8)
check("4. Format menu opens again after the preview", find_row("Horizontal rule") > 0)
x.key("Escape"); settle(0.8)
x.key("ctrl+a"); settle(1.0)
FR = (0x02, 0x03, 0x04, 0x05, 0x06, 0x07)   # frame glyphs (mm.h G_HLINE..G_BR)


def colour(row, col):
    return x.peek(0xFF80000 + row * x.cols() + col, 1)[0] & 0x0F


def help_frame(c, page):
    """Help as a floating window (v1.03 Tier 1): frame rows 1-23, 44 wide
    centred at 80 columns (cols 18-61), the full 40 at 40 columns."""
    x0, x1 = (18, 61) if c == 80 else (0, 39)
    top, bot = raw(1), raw(23)
    check("H. %d col page %d: frame corners at cols %d/%d, rows 1/23" % (c, page, x0, x1),
          top[x0] == 0x04 and top[x1] == 0x05 and bot[x0] == 0x06 and bot[x1] == 0x07,
          (top[x0], top[x1], bot[x0], bot[x1]))
    sides = all(raw(r)[x0] == 0x03 and raw(r)[x1] == 0x03 for r in (2, 12, 22))
    check("H. %d col page %d: frame sides" % (c, page), sides)
    check("H. %d col page %d: frame in the menu colour, title in the accent colour" % (c, page),
          colour(1, x0) == u8("th_menu") and colour(1, x0 + 3) == u8("th_head"),
          (colour(1, x0), colour(1, x0 + 3), u8("th_menu"), u8("th_head")))
    title = {1: "MEGA#Markdown " + VER + "   HELP 1/3", 2: "HELP 2/3", 3: "SELECTING TEXT (v1.03)   HELP 3/3"}[page]
    r1 = x.screen()[1]
    check("H. %d col page %d: title on the top frame row" % (c, page), r1.find(" " + title + " ") == x0 + 2, r1)
    return x0, x1


# 80 columns: the editor text stays visible left and right of the window
x0, x1 = help_frame(80, 1)
rows = x.screen()
check("4. Help page 1/3 with the version", find_row("MEGA#Markdown " + VER + "   HELP 1/3") >= 1)
check("4. Help page 1 points to the Format shortcuts", find_row("Format: MEGA+key shortcuts (page 3)") > 0)
check("H. 80 col: editor text visible left of the Help window", rows[1][:7] == "# Title" and rows[3][:12] == "Some *text*.", (rows[1][:18], rows[3][:18]))
r = find_row("CTRL+P / MEGA+P  menus", rows)
check("H. 80 col page 1: text 3 columns inside the frame", r > 1 and rows[r].find("CTRL+P / MEGA+P  menus") == x0 + 3 and rows[2].find("(c) 2027 retroCombs Media") == x0 + 3, rows[r])
check("H. 80 col page 1: last line inside the frame", find_row("Any key: next page") == 22)
x.shot(os.path.join(OUT, "v103-09-help-window-page1-80col.png"))
x.key("space"); settle(0.8)
help_frame(80, 2)
check("4. Help page 2", find_row("CTRL+Z / MEGA+Z") > 0 and find_row("Any key: next page") > 0)
rows = x.screen()
check("H. 80 col page 2: all 21 lines inside the window", rows[2].find("CTRL+Z / MEGA+Z  undo (20 steps)") == x0 + 3 and rows[22].find("Any key: next page") == x0 + 3, (rows[2], rows[22]))
x.shot(os.path.join(OUT, "v103-10-help-window-page2-80col.png"))
x.key("space"); settle(0.8)
help_frame(80, 3)
rows = x.screen()
check("4. Help page 3/3: SHIFT selection and the Format shortcuts",
      find_row("HELP 3/3", rows) > 0 and find_row("SHIFT+cursor keys  select text", rows) > 0
      and all(find_row(s, rows) > 0 for s in ("MEGA+1/2/3  heading 1, 2, 3", "MEGA+T inline code", "MEGA+M code block",
                                               "MEGA+* bullet     MEGA++ numbered", "MEGA+@ blockquote MEGA+J link",
                                               "MEGA+S image", "MEGA+- horizontal rule")))
check("H. 80 col page 3: editor text still visible around the window", rows[3][:12] == "Some *text*.", rows[3][:18])
x.shot(os.path.join(OUT, "v103-06-help-page3.png"))
x.shot(os.path.join(OUT, "v103-11-help-window-page3-80col.png"))
x.key("space"); settle(0.8)
check("4. Help closes back to the text", find_row("Some *text*.") > 0)
clean = all(not any(b in FR for b in raw(r)) for r in range(1, 24))
check("H. 80 col: Help closes cleanly (no frame left on rows 1-23)", clean)
rows = x.screen()
check("H. 80 col: editor redrawn after Help", rows[1].rstrip() == "# Title" and rows[3].rstrip().startswith("Some *text*."), (rows[1].rstrip(), rows[3].rstrip()))
check("H. status bar back after Help", "UNTITLED.MD" in x.status(), x.status().strip())
to40()
x.key("ctrl+a"); settle(1.0)
help_frame(40, 1)
rows = x.screen()
r = find_row("CTRL+P / MEGA+P  menus", rows)
check("H. 40 col page 1: lines fit inside the window", r > 1 and rows[r].find("CTRL+P / MEGA+P  menus") == 1 and find_row("CTRL+B / F5  save SD (NOTES.MD 64KB)", rows) > 0, rows[r])
x.shot(os.path.join(OUT, "v103-12-help-window-page1-40col.png"))
x.key("space"); settle(0.6)
help_frame(40, 2)
check("H. 40 col page 2: longest line (38 chars) not cut", find_row("CTRL+K / MEGA+K  mark: start selection") > 0)
x.key("space"); settle(0.8)
help_frame(40, 3)
rows = x.screen()
check("4. 40 col: Help page 3 lines fit (no line cut)", find_row("MEGA+- horizontal rule", rows) > 0 and find_row("Cursor keys alone clear the selection", rows) > 0 and find_row("MEGA+* bullet     MEGA++ numbered", rows) > 0)
x.key("space"); settle(0.8)
clean = all(not any(b in FR for b in raw(r)) for r in range(1, 24))
check("H. 40 col: Help closes cleanly", clean and find_row("Some *text*.") > 0)
to80()
menu(5, 1); settle(1.5)
rows = x.screen()
check("4. About shows the v%s loading screen first" % VER, find_row("MEGA#Markdown v" + VER, rows) > 0, [r.strip() for r in rows if r.strip()][:3])
x.shot(os.path.join(OUT, "v103-07-loading-screen-80col.png"))
x.key("space"); settle(1.0)
rows = x.screen()
check("4. About page: MEGA#Markdown %s and retroCombs.com" % VER, find_row("MEGA#Markdown " + VER, rows) > 0 and find_row("retroCombs.com", rows) > 0)
x.key("space"); settle(0.8)
menu(4, 0); settle(1.0)
check("4. Preferences window (UI overlay) after the menu overlay", find_row("PREFERENCES") > 0)
x.key("Escape"); settle(1.0)
x.key("ctrl+p"); settle(0.7); x.key("Right"); x.key("Right"); settle(0.8)
check("4. Format menu again after Prefs", find_row("Horizontal rule") > 0)
x.key("Escape"); settle(0.8)
check("4. still running (menu bar + status)", "File" in x.screen()[0] and "UNTITLED.MD" in x.status(), x.status().strip())
# screenshot of a SHIFT selection for the release notes
new_doc("# MEGA#Markdown 1.03\n\nHold SHIFT and use the cursor keys to select text.\nThen press MEGA+B for bold.")
k("shift+Home"); k("Down", "Down", "Right", "Right", "Right", "Right", "Right", t=0.12)
for _ in range(10):
    x.key("shift+Right"); settle(0.08)
x.key("shift+Down"); settle(0.6)
x.shot(os.path.join(OUT, "v103-08-shift-select-demo-80col.png"))
check("4. demo selection active", sel()[1] is not None, sel())
x.stop()

fails = [r for r in results if not r[1]]
print("\nSUMMARY: %d passed, %d failed" % (len(results) - len(fails), len(fails)))
for f in fails:
    print("  FAIL", f[0], f[2])
sys.exit(1 if fails else 0)
