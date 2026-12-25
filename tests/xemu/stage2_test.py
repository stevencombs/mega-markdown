"""MEGA#Markdown v1.0 Stage 2 end-to-end test in Xemu: menu bar, drop-down
menus with the sprite highlight bar, the MEGA-key glyph, the Format menu
(wrap / prefix / insert, each one undo step), Preview in 40 and 80 columns
with scrolling, mouse polling safety, and a real DLOAD + RUN of the single
PRG from the D81.

usage: stage2_test.py <prg> <elf> <d81 with the prg> <outdir> <sd-preview.img>
Needs MM_ROM and an Xvfb display (see README). sd-preview.img must hold
NOTES.MD = tests/xemu/preview-doc.md padded with spaces to 64 KB.
Run stage1_test.py as well for the Stage 1 regression checks.
"""
import sys, os, struct, subprocess, time, shutil
from xm import Xemu

PRG, ELF, PRGD81, OUT, SDPV = sys.argv[1:6]
os.makedirs(OUT, exist_ok=True)
NM = os.environ.get("NM", "llvm-nm")
sym = {}
for l in subprocess.run([NM, ELF], capture_output=True, text=True).stdout.splitlines():
    f = l.split()
    if len(f) == 3:
        sym[f[2]] = int(f[0], 16)
BUF, BUFSZ = 0x40000, 0x14000
results = []


def check(name, cond, info=""):
    results.append((name, bool(cond), info))
    print(("PASS " if cond else "FAIL ") + name + ("  [" + info + "]" if info else ""), flush=True)


def settle(t=0.6):
    time.sleep(t)


x = Xemu(PRG, SDPV)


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


def vic(reg):
    return x.peek(0xFFD3000 + reg, 1)[0]


def pc_ok():
    r = x.regs()
    pc = int(r[0], 16) if r else 0
    return 0x2000 <= pc < 0xD000, "PC=$%04X" % pc


def clear_doc():
    x.key("ctrl+g"); x.type("$\n"); settle(0.3)
    n = len(doc())
    if n:
        subprocess.run(["xdotool", "key", "--repeat", str(n), "--delay", "40", "BackSpace"], env=dict(os.environ, DISPLAY=os.environ.get("MM_DISPLAY", ":91")))
    settle(0.8)


def fmt(i):
    """Format menu item i via the keyboard."""
    x.key("ctrl+p"); settle(0.4)
    x.key("Right", "Right")
    for _ in range(i):
        x.key("Down")
    x.key("Return"); settle(0.8)


x.start()
# ------------------------------------------------------------------ layout
rows = x.screen()
check("menu bar on row 0", all(t in rows[0] for t in ("File", "Edit", "Format", "View", "Prefs", "Help")), rows[0])
r0 = raw(0)
c0 = x.colours(0)
stripes = [i for i in range(40) if r0[i] == 0x09]
check("MEGA65 colour stripes on the menu bar", [c0[i] & 15 for i in stripes] == [2, 8, 7, 5, 14, 4], "cols %s colours %s" % (stripes, [c0[i] & 15 for i in stripes]))
check("text starts on row 1 (cursor at row 1, col 0)", raw(1)[0] == 0xA0, "row1[0]=$%02X" % raw(1)[0])
check("status bar on row 24", "NOTES.MD" in rows[24] or "HELP" in rows[24], rows[24].strip())
check("mouse pointer hidden while no mouse moves", not (vic(0x15) & 1), "$D015=$%02X" % vic(0x15))

# ------------------------------------------------------------------ menus
x.key("ctrl+p"); settle(0.8)
rows = x.screen()
check("CTRL+P opens the File menu", find_row("New", rows) == 2 and find_row("Quit", rows) == 6 and raw(1)[0] == 0x04, rows[2].strip())
y_first = vic(0x03)
check("sprite highlight bar on (sprites 1-3 enabled)", (vic(0x15) & 0x0E) == 0x0E, "$D015=$%02X" % vic(0x15))
check("highlight bar on the first item (sprite 1 Y = 50 + 2*8)", y_first == 66, "Y=%d" % y_first)
check("bar is 64-pixel-wide sprites behind the text", (vic(0x57) & 0x0E) == 0x0E and (vic(0x1B) & 0x0E) == 0x0E, "$D057=$%02X $D01B=$%02X" % (vic(0x57), vic(0x1B)))
mega_rows = [i for i in range(2, 7) if 0x01 in raw(i)]  # File menu has 5 items; Quit shows MEGA+Q
check("MEGA-key glyph shown beside menu shortcuts", len(mega_rows) >= 3, "rows %s" % mega_rows)
x.shot(os.path.join(OUT, "s2-01-menu-file.png"))
x.key("Down", "Down"); settle(0.5)
check("DOWN moves the highlight bar (sprite Y = 50 + 4*8)", vic(0x03) == 82, "Y=%d" % vic(0x03))
x.shot(os.path.join(OUT, "s2-02-menu-bar-moved.png"))
x.key("Up"); settle(0.4)
check("UP moves the bar back", vic(0x03) == 74, "Y=%d" % vic(0x03))
x.key("Right"); settle(0.6)
check("RIGHT opens the Edit menu", find_row("Undo") == 2 and find_row("Go to line") == 11)
x.key("Right"); settle(0.6)
rows = x.screen()
check("Format menu lists all 12 items", all(find_row(t, rows) > 0 for t in ("Heading 1", "Heading 2", "Heading 3", "Bold", "Italic", "Inline code", "Code block", "Bullet list", "Numbered list", "Blockquote", "Link", "Image")))
rb = find_row("Bold", rows)
check("Bold shows MEGA+B", rb > 0 and 0x01 in raw(rb) and "B" in rows[rb][rows[rb].index("Bold") + 4:])
x.shot(os.path.join(OUT, "s2-03-menu-format.png"))
x.key("Right", "Right", "Right"); settle(0.6)
check("RIGHT wraps through View, Prefs to Help", find_row("About") > 0)
x.key("Left", "Left", "Left"); settle(0.6)
check("LEFT goes back to Format", find_row("Numbered list") > 0)
x.key("Escape"); settle(0.8)
check("ESC closes the menu and hides the bar", (vic(0x15) & 0x0E) == 0 and raw(1)[0] != 0x04, "$D015=$%02X" % vic(0x15))
ok, info = pc_ok()
check("still running after the menus", ok, info)

# menu action: Help > Keys, View > 80/40
x.key("ctrl+p"); settle(0.4); x.key("Left"); x.key("Return"); settle(1)
check("Help > Keys shows the help page", find_row("HELP 1/3") >= 1 and find_row("CTRL+P / MEGA+P") > 0, x.screen()[1].strip())
x.shot(os.path.join(OUT, "s2-04-help-page1.png"))
x.key("space"); settle(0.6); x.key("space"); settle(0.6); x.key("space"); settle(0.8)  # v1.03: 3 pages
x.key("ctrl+p"); settle(0.4); x.key("Left", "Left", "Left"); x.key("Down"); x.key("Return"); settle(1.5)
check("View > 80/40 columns switches to 80", x.cols() == 80)
check("menu bar in 80 columns has the title", "MEGA#Markdown" in x.screen()[0])
x.shot(os.path.join(OUT, "s2-05-menubar-80col.png"))
x.key("ctrl+w"); settle(1.5)
check("back to 40 columns", x.cols() == 40)

# ------------------------------------------------------------------ format
def fcase(name, text, setup, item, expect, typed=None):
    clear_doc()
    x.type(text); settle(0.5)
    setup()
    fmt(item)
    if typed:
        x.type(typed); settle(0.5)
    d = doc()
    check("Format " + name, d == expect, repr(d))
    x.key("ctrl+z"); settle(0.6)
    if typed:
        x.key("ctrl+z"); settle(0.6)
    d2 = doc()
    check("Format " + name + ": one undo step restores", d2 == text.replace("\n", "\n"), repr(d2))


def sel_word():   # select "word" on the single line: HOME, mark, 4 x right
    x.key("Home"); x.key("ctrl+k"); x.key("Right", "Right", "Right", "Right"); settle(0.3)


def sel_two_lines():  # text "a\nb": CLR, mark, to end
    x.key("shift+Home"); x.key("ctrl+k"); x.key("Down", "Right"); settle(0.3)


def nothing():
    pass


fcase("bold wraps the selection", "word", sel_word, 3, "**word**")
fcase("italic wraps the selection", "word", sel_word, 4, "*word*")
fcase("inline code wraps the selection", "word", sel_word, 5, "`word`")
fcase("link wraps the selection", "word", sel_word, 10, "[word](url)")
fcase("image wraps the selection", "word", sel_word, 11, "![word](image)")
fcase("heading 1 prefixes the line", "word", nothing, 0, "# word")
fcase("heading 2 prefixes the line", "word", nothing, 1, "## word")
fcase("heading 3 prefixes the line", "word", nothing, 2, "### word")
fcase("bullet list prefixes selected lines", "a\nb", sel_two_lines, 7, "* a\n* b")
fcase("numbered list numbers selected lines", "a\nb", sel_two_lines, 8, "1. a\n2. b")
fcase("blockquote prefixes selected lines", "a\nb", sel_two_lines, 9, "> a\n> b")
fcase("code block wraps selected lines", "a\nb", sel_two_lines, 6, "```\na\nb\n```")
fcase("bold inserts a template; typing replaces it", "x ", nothing, 3, "x **MEGA**", typed="MEGA")
fcase("link inserts [text](url) with text selected", "x ", nothing, 10, "x [MEGA](url)", typed="MEGA")
fcase("code block inserts a template", "", nothing, 6, "```\ncode\n```")
# MEGA+B / MEGA+I shortcuts (left Alt is MEGA in Xemu)
clear_doc(); x.type("word"); sel_word(); x.key("alt+b"); settle(0.6)
check("MEGA+B makes the selection bold", doc() == "**word**", repr(doc()))
x.key("ctrl+z"); settle(0.5)
sel_word(); x.key("alt+i"); settle(0.6)
check("MEGA+I makes the selection italic", doc() == "*word*", repr(doc()))
x.shot(os.path.join(OUT, "s2-06-format-italic.png"))
x.key("ctrl+z"); settle(0.5)
check("undo after MEGA+I", doc() == "word", repr(doc()))

# ------------------------------------------------------------------ preview
clear_doc()
x.key("ctrl+r"); settle(4)
d = doc()
src = open(os.path.join(os.path.dirname(__file__), "preview-doc.md")).read()
check("preview test document loaded from SD", d == src, "len %d vs %d" % (len(d), len(src)))
x.key("ctrl+g"); x.type("12\n"); settle(0.6)
gs_before = u32("gs")
x.key("shift+Home"); settle(0.6)   # editor view at the top
x.key("ctrl+g"); x.type("12\n"); settle(0.6)
x.key("ctrl+u"); settle(2)
rows = x.screen()
check("CTRL+U opens Preview", "PREVIEW" in rows[24], rows[24].strip())


def colour_of(row, text):
    rs = x.screen()
    i = rs[row].find(text)
    if i < 0:
        return None
    return x.colours(row)[i]


x.key("Home"); settle(1.5)
rows = x.screen()
check("H1 rendered without # in yellow", rows[1].startswith("MEGA#Markdown Preview") and (colour_of(1, "MEGA#") & 15) == 7, rows[1].strip())
check("H1 underlined with a rule row", raw(2)[0] == 0x02 and (x.colours(2)[0] & 15) == 7)
r = find_row("Plain text with")
check("bold text styled (light red), ** removed", r > 0 and "**" not in rows[r] and colour_of(r, "bold") == 10, rows[r].strip() if r >= 0 else "")
rr = r if "italic" in rows[r] else r + 1
check("italic text styled (light green)", colour_of(rr, "italic") == 13)
both = rows[r] + rows[r + 1]
cr = r if "nline" in rows[r] else r + 1
check("inline code reversed, backticks removed", "`" not in both and any(b == (ord("i") | 0x80) for b in raw(cr)))
lr = r if "link" in rows[r] else r + 1
lc = colour_of(lr, "link")
check("link text cyan + underline attribute, URL hidden", lc is not None and (lc & 15) == 3 and (lc & 0x80) and "mega65.org" not in both, "colour=$%02X" % (lc or 0))
r = find_row("Lists")
check("H2 orange with a dashed underline", r > 0 and colour_of(r, "Lists") == 8 and raw(r + 1)[0] == 0x0B)
r = find_row("First bullet")
check("bullet list: bullet glyph", r > 0 and raw(r)[1] == 0x08 and (x.colours(r)[1] & 15) == 7)
r2 = find_row("Nested bullet"); r3 = find_row("Third level")
check("nested bullets indented by 2 per level", raw(r2)[3] == 0x08 and raw(r3)[5] == 0x08)
r = find_row("1. One"); r2 = find_row("1. Nested number")
check("numbered list and nested number indented", r > 0 and rows[r].startswith(" 1. One") and rows[r2].startswith("   1. Nested"), "%r %r" % (rows[r], rows[r2]))
x.shot(os.path.join(OUT, "s2-07-preview-40col-top.png"))
x.key("Down"); settle(1)
check("DOWN scrolls one row", raw(1)[0] == 0x02, x.screen()[1].strip())
x.key("Up"); settle(1)
check("UP scrolls back", x.screen()[1].startswith("MEGA#Markdown Preview"))
x.key("Right"); settle(1.5)
rows = x.screen()
check("RIGHT pages down (22 rows)", not rows[1].startswith("MEGA#") and find_row("First bullet") < 0, rows[1].strip())
x.key("Home"); settle(1.5)
for _ in range(8):
    x.key("Down")
settle(2)
rows = x.screen()
r = find_row("Quote and code")
check("H3 light blue", r > 0 and colour_of(r, "Quote") == 14)
r = find_row("A block quote")
check("block quote: purple bar, wrapped row keeps the bar and indent", r > 0 and raw(r)[0] == 0x0A and (x.colours(r)[0] & 15) == 4 and raw(r + 1)[0] == 0x0A and rows[r + 1][1] == " " and rows[r + 1][2] != " ", repr(rows[r + 1][:6]) if r > 0 else "")
r = find_row("Nested quote")
check("nested quote shows two bars", r > 0 and raw(r)[0] == 0x0A and raw(r)[2] == 0x0A)
r = find_row("10 PRINT")
check("fenced code block: bar + grey text, fences as dashed rows", r > 0 and raw(r)[0] == 0x0A and raw(r - 1)[1] == 0x0B and "```" not in "".join(rows))
r = find_row("[IMG: MEGA65 logo]")
check("image shown as [IMG: alt]", r > 0 and colour_of(r, "[IMG") == 4)
r = [i for i in range(1, 24) if raw(i)[0] == 0x02 and raw(i)[39] == 0x02]
check("--- rendered as a full-width rule", len(r) >= 1, str(r))
x.shot(os.path.join(OUT, "s2-08-preview-40col-quote-code.png"))
x.key("shift+Home"); settle(3)
rows = x.screen()
check("CLR jumps to the last page (last row at the bottom)", find_row("The end.") == 23, str(find_row("The end.")))
x.shot(os.path.join(OUT, "s2-09-preview-end.png"))
x.key("Left"); settle(1.5)
check("LEFT pages up", find_row("The end.") < 0)
x.key("ctrl+w"); settle(1.5)
x.key("Home"); settle(1.5)
rows = x.screen()
check("Preview switches to 80 columns", x.cols() == 80 and "PREVIEW" in rows[24] and rows[1].startswith("MEGA#Markdown Preview"))
r = find_row("A block quote")
check("80 columns: quote fits on one row", r > 0 and "columns." in rows[r])
x.shot(os.path.join(OUT, "s2-10-preview-80col.png"))
x.key("ctrl+w"); settle(1.5)
x.key("Escape"); settle(1.5)
rows = x.screen()
check("ESC returns to the editor", "PREVIEW" not in rows[24] and x.cols() == 40, rows[24].strip())
check("cursor position unchanged after Preview", u32("gs") == gs_before, "%d vs %d" % (u32("gs"), gs_before))
check("document unchanged after Preview", doc() == src)
ok, info = pc_ok()
check("still running after Preview", ok, info)

# ------------------------------------------------------------------ mouse safety
x.key("ctrl+g"); x.type("1\n"); settle(0.5)
for _ in range(3):
    ok, info = pc_ok()
    settle(0.3)
check("mouse polling idle: no lock-up, pointer hidden", ok and not (vic(0x15) & 1), info)
x.stop()

# ------------------------------------------------------------------ DLOAD + RUN of the single PRG
d81 = "/tmp/mm-dload.d81"
shutil.copy(PRGD81, d81)
xd = Xemu(None, SDPV, d81)
xd.start(wait_ready=False)
time.sleep(4)
xd.type('dload"mega-markdown"\n'); time.sleep(12)
xd.shot(os.path.join(OUT, "s2-11-dload.png"))
xd.type("run\n"); time.sleep(8)
st = xd.status()
check("DLOAD + RUN starts the editor", "CTRL+P" in st or "NOTES.MD" in st, st.strip())
prg = open(PRG, "rb").read()
hi_end = sym["__hi_end"]
mem = xd.peek(0xA000, hi_end - 0xA000)
check("$A000-$%04X code loaded intact by DLOAD" % hi_end, mem == prg[2 + 0xA000 - 0x2001: 2 + hi_end - 0x2001], "%d bytes" % len(mem))
lo = xd.peek(0x2001, 0x1000)
check("$2001 code loaded intact by DLOAD", lo == prg[2:2 + 0x1000])
xd.key("ctrl+p"); time.sleep(1)
check("menus work after DLOAD (code at $A000+)", "Save as..." in "".join(xd.screen()) and "Save to floppy" not in "".join(xd.screen()))
xd.shot(os.path.join(OUT, "s2-12-dload-run-menu.png"))
xd.stop()

fails = [r for r in results if not r[1]]
print("\nSUMMARY: %d passed, %d failed" % (len(results) - len(fails), len(fails)))
sys.exit(1 if fails else 0)
