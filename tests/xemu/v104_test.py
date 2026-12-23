"""MEGA#Markdown v1.04 (Tier 2) end-to-end test in Xemu:

1. M1 ZX0 store: bank 1 $12000+ after start-up is byte-identical to the
   store image the linker built (build/mega-markdown.prg.store.bin, written
   by tools/packstore.py), the ZX0 stream in the PRG decodes to the same
   image with tools/packstore.py decompress (the same steps as sys.s
   store_unpack), the "MMZ" magic is cleared, and every overlay still runs.
2. M3 dirty-row redraw: the screen is checked against a Python model of
   the editor's soft wrap (next_row) after every step: text rows, gutter
   numbers, the cursor cell and colours. A canary byte poked into a text
   row that is not the cursor's row shows which redraw ran: it survives a
   single-row redraw and is gone after a full one. Covered: typing,
   DEL and INST inside a row (no leftover characters at the row end) in 80
   and 40 columns with line numbers off and on; typing that wraps or
   unwraps a word (full redraw, rows reflow); RETURN; SHIFT selections and
   typing over them; the preview, Preferences, File (Save as) and Help
   windows closing back to a correct editor; scrolling at the bottom.
3. M4 line_start: HOME and the status bar column in paragraphs of 255, 256,
   257, 512 and 4,000 characters (block edges of the 256-byte backward
   scan, with the gap before and inside the paragraph), and typing at the
   end of the 4,000-character paragraph.
4. M2: Preview, Prefs, Format (MEGA+B), menus and Help run with their
   static frames at $1F00 (overlay objects built with -fnonreentrant).
5. Task lists: Preview boxes ($88 / $F8, yellow / green) at 80 and 40
   columns incl. nested items and non-tasks, MEGA+5 add / tick / untick,
   bullets * + and [X], a multi-line selection, undo / redo, Format >
   Task item, the Format menu row, Help page 3, floppy save / load.

usage: v104_test.py <prg> <elf> <outdir> <sd.img> <data.d81>
Needs MM_ROM, an Xvfb display (see README) and NM pointing at llvm-nm.
"""
import sys, os, subprocess, time, struct
from xm import Xemu, ENV

PRG, ELF, OUT, SD, D81 = sys.argv[1:6]
os.makedirs(OUT, exist_ok=True)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
from packstore import decompress

NM = os.environ.get("NM", "llvm-nm")
sym = {}
for l in subprocess.run([NM, ELF], capture_output=True, text=True).stdout.splitlines():
    f = l.split()
    if len(f) == 3:
        sym[f[2]] = int(f[0], 16)
BUF, BUFSZ = 0x40000, 0x14000
END = 0xFFFFFFFF
NO_MARK = 0xFFFFFFFF
VER = "0.7 Beta"
P_LNUM = 14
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
    menu(0, 0)
    if "UNSAVED" in x.status():
        x.key("d"); settle(1.0)
    if text:
        x.type(text); settle(0.6)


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


# ---- model of editor.c next_row / redraw ---------------------------------
def next_row(d, p, tw):
    L = len(d)
    if p >= L:
        return END
    left = L - p
    n = tw + 1 if left > tw else left
    last = None
    for i in range(min(n, tw)):
        c = d[p + i]
        if c == "\n":
            return p + i + 1
        if c == " ":
            last = i
    if n < tw:
        return END
    if n == tw:
        return p + tw
    if d[p + tw] == "\n":
        return p + tw
    if last is None:
        return p + tw
    return p + last + 1


def model(d, top, gs, cols, gut, s0=END, s1=END):
    """Expected (text, inverse flags, gutter) for the 23 text rows."""
    tw = cols - gut
    rows, r = [], top
    for y in range(23):
        txt, inv = [" "] * tw, [False] * tw
        g = " " * gut
        if r != END:
            if gut and (r == 0 or d[r - 1] == "\n"):
                g = ("%4d" % (d[:r].count("\n") + 1))[-4:] + " "
            n = next_row(d, r, tw)
            lim = len(d) if n == END else n
            i, p = 0, r
            while p < lim and i < tw:
                c = d[p]
                if c == "\n":
                    break
                txt[i] = c if 32 <= ord(c) <= 126 else " "
                inv[i] = p == gs or s0 <= p < s1
                i += 1
                p += 1
            if i < tw and p == gs and (p < lim or n == END):
                inv[i] = True
            r = n
        rows.append(("".join(txt), inv, g))
    return rows


def screen_vs_model(skip=None):
    """Compare text rows 1-23 (chars, reverse bit, gutter, colours) with the
    model. skip = (row, col) of a canary cell to ignore."""
    c = x.cols()
    gut = u8("gut")
    d = doc()
    gs, top, mk = u32("gs"), u32("top"), u32("mark")
    s0 = s1 = END
    if mk != NO_MARK and mk != gs:
        s0, s1 = min(mk, gs), max(mk, gs)
    exp = model(d, top, gs, c, gut, s0, s1)
    raw = x.peek(0x800 + c, c * 23)
    col = x.peek(0xFF80000 + c, c * 23)
    th_text, th_menu = u8("th_text"), u8("th_menu")
    bad = []
    for y in range(23):
        row = raw[y * c:(y + 1) * c]
        crow = col[y * c:(y + 1) * c]
        t, inv, g = exp[y]
        for i in range(c):
            if skip and skip == (y + 1, i):
                continue
            b = row[i]
            if i < gut:
                if chr(b) != g[i]:
                    bad.append("gutter r%d c%d %r!=%r" % (y + 1, i, chr(b), g[i]))
                if crow[i] & 0x0F != th_menu:
                    bad.append("gutter colour r%d c%d" % (y + 1, i))
                continue
            j = i - gut
            if chr(b & 0x7F) != t[j] or bool(b & 0x80) != inv[j]:
                bad.append("r%d c%d got %r%s want %r%s" % (y + 1, i, chr(b & 0x7F), "*" if b & 0x80 else "", t[j], "*" if inv[j] else ""))
            want_col = 7 if (s0 != END and inv[j] and is_sel(d, top, c, gut, y, j, s0, s1)) else th_text
            if (crow[i] & 0x0F) != want_col:
                bad.append("colour r%d c%d %d!=%d" % (y + 1, i, crow[i] & 0x0F, want_col))
        if len(bad) > 6:
            break
    return not bad, bad[:6]


def is_sel(d, top, cols, gut, y, j, s0, s1):
    tw = cols - gut
    r = top
    for _ in range(y):
        if r == END:
            return False
        r = next_row(d, r, tw)
    if r == END:
        return False
    return s0 <= r + j < s1


def cursor_screen_row():
    d, top, gs, c, gut = doc(), u32("top"), u32("gs"), x.cols(), u8("gut")
    tw = c - gut
    r, y = top, 1
    while True:
        n = next_row(d, r, tw)
        if n == END or n > gs:
            return y
        r, y = n, y + 1


def row_start(d, p, tw):
    r = d.rfind("\n", 0, p) + 1
    while True:
        n = next_row(d, r, tw)
        if n == END or n > p:
            return r
        r = n


def predict_fast(new_text, new_gs):
    """Single-row redraw expected after a one-character edit next to the
    cursor (the rule in editor.c redraw, M3)."""
    d, gs, tw = doc(), u32("gs"), x.cols() - u8("gut")
    rs0, rs1 = row_start(d, gs, tw), row_start(new_text, new_gs, tw)
    n0, n1 = next_row(d, rs0, tw), next_row(new_text, rs1, tw)
    return rs0 == rs1 and n1 == (END if n0 == END else n0 + len(new_text) - len(d))


def canary():
    """Poke 'Z' into a text row away from the cursor; returns its cell."""
    c = x.cols()
    cy = cursor_screen_row()
    row = 23 if cy < 12 else 2
    cell = (row, c - 1)
    x.poke(0x800 + row * c + c - 1, [0x5A])
    return cell


def canary_alive(cell):
    c = x.cols()
    return x.peek(0x800 + cell[0] * c + cell[1], 1)[0] == 0x5A


def keys(*names, t=0.5):
    for n in names:
        x.key(n)
        settle(0.12)
    settle(t)


def step(label, action, fast, t=0.6):
    """Run action with a canary in place; fast = expected single-row redraw."""
    cell = canary()
    action()
    settle(t)
    alive = canary_alive(cell)
    ok, bad = screen_vs_model(skip=cell if alive else None)
    check(label + (": single-row redraw (canary kept)" if fast else ": full redraw (canary gone)"), alive == fast, cell)
    check(label + ": screen matches the wrap model", ok, bad)
    return ok


def poke_doc(text, cursor=None):
    """Put text straight into the gap buffer (CPU stopped), cursor at the
    end, then force a full redraw with LEFT + RIGHT."""
    b = text.encode("latin-1")
    x.mon("t1")
    for i in range(0, len(b), 64):
        x.poke(BUF + i, list(b[i:i + 64]))
    x.poke(sym["gs"], list(struct.pack("<I", len(b))))
    x.poke(sym["ge"], list(struct.pack("<I", BUFSZ)))
    x.poke(sym["cur_line"], list(struct.pack("<H", text.count("\n") + 1)))
    x.poke(sym["mark"], list(struct.pack("<I", NO_MARK)))
    x.poke(sym["top"], [0, 0, 0, 0])
    x.mon("t0")
    settle(0.3)
    x.key("Left"); settle(0.3); x.key("Right"); settle(1.0)


def status_col():
    st = x.status()
    try:
        return int(st.split(" Col ")[1].split()[0])
    except Exception:
        return -1


x.start()
check("v%s starts" % VER, "File" in x.screen()[0], x.status().strip())
to80()
check("80 columns", x.cols() == 80)

# ------------------------------------------------------------------ 1. ZX0 store
exp_store = open(PRG + ".store.bin", "rb").read() if os.path.exists(PRG + ".store.bin") else None
prg = open(PRG, "rb").read()
hi_end = sym["__hi_end"]
z = prg[2 + hi_end - 0x2001 + 3:]
check("1. PRG carries the 'MMZ' store right after the hi code", prg[2 + hi_end - 0x2001:2 + hi_end - 0x2001 + 3] == b"MMZ")
img = decompress(z)
check("1. ZX0 stream decodes (packstore decompress, end marker last) to the linker's store image",
      exp_store is not None and img == exp_store, "%d -> %d bytes" % (len(z), len(img)))
bank1 = x.peek(0x12000, len(img))
check("1. bank 1 $12000-$%05X after start-up is byte-identical to the store image (sys.s ZX0 decoder)" % (0x12000 + len(img) - 1),
      bank1 == img, "first diff at %s" % next((i for i in range(len(img)) if i >= len(bank1) or bank1[i] != img[i]), None))
check("1. store image ends below the file list at $18000", 0x12000 + len(img) <= 0x18000, hex(0x12000 + len(img)))
check("1. magic cleared after unpacking (a second RUN does not unpack again)", x.peek(hi_end, 1)[0] == 0)
check("1. PRG ends by $F6FF", 0x2001 + len(prg) - 2 <= 0xF700, "$%04X" % (0x2001 + len(prg) - 3))
RE = NM.replace("llvm-nm", "llvm-readelf")
secs = {}
for l in subprocess.run([RE, "-S", ELF], capture_output=True, text=True).stdout.splitlines():
    f = l.replace("[ ", "[").split()
    if len(f) > 6 and f[1].startswith(".ov") and f[1].endswith("f"):
        secs[f[1]] = (int(f[3], 16), int(f[5], 16))
check("1. M2: overlay static frames at $1F00, each within $1F00-$1FFF (.ovpf/.ovuf/.ovmf)",
      len(secs) == 3 and all(a == 0x1F00 and n <= 0x100 for a, n in secs.values()), {k: ("$%04X" % a, n) for k, (a, n) in secs.items()})

# ------------------------------------------------------------------ 2. M3, 80 columns, line numbers off
st = x.status()
check("2. status bar shows MEGA#Markdown %s" % VER, ("MEGA#Markdown " + VER) in st, st.strip())
new_doc("# Title\nalpha beta gamma delta\nshort line\n\nlast")
ok, bad = screen_vs_model()
check("2. 80 col: typed document matches the wrap model", ok, bad)
keys("Up", "Up", "Up", "Home")
keys(*["Right"] * 10)
check("2. cursor inside 'alpha beta gamma delta'", u32("gs") == 8 + 10, u32("gs"))
step("2. 80 col typing 'X' mid-row", lambda: x.type("X"), True)
step("2. 80 col typing 5 more characters", lambda: x.type("YZ123"), True)
check("2. typed text in the document", "alpha betaXYZ123 gamma delta" in doc(), repr(doc()[:40]))
step("2. 80 col DEL x3 mid-row (no leftover characters at the row end)", lambda: keys("BackSpace", "BackSpace", "BackSpace", t=0.1), True)
row = x.screen()[cursor_screen_row()]
check("2. row ends in blanks after DEL", row.rstrip() == "alpha betaXYZ gamma delta" and row.endswith(" " * 50), repr(row.rstrip()))
step("2. 80 col INST (delete forward) mid-row", lambda: keys("shift+BackSpace", t=0.1), True)
check("2. INST deleted the character after the cursor", "alpha betaXYZgamma delta\n" in doc(), repr(doc()[:40]))
step("2. 80 col RETURN (line count changes)", lambda: keys("Return", t=0.1), False)
step("2. 80 col DEL joins the lines back", lambda: keys("BackSpace", t=0.1), False)
x.shot(os.path.join(OUT, "v104-01-typing-80col.png"))

# wrap / unwrap: a long line close to 80 characters
new_doc("one\n" + " ".join(["word%02d" % i for i in range(10)]) + " tail")   # 74 characters
d = doc()
ok, bad = screen_vs_model()
check("2. long line laid out per the model", ok, bad)
x.key("shift+Home"); settle(0.4); x.key("Down"); settle(0.4)
keys("Home")
L2 = d.split("\n")[1]
# type at the start of the line until the last word wraps to the next row
check("2. line is 74 characters", len(L2) == 74, len(L2))
step("2. typing at the line start while the row still fits", lambda: x.type("a"), True)
fits = len(doc().split("\n")[1])
n_more = 81 - fits
step("2. typing until the last word wraps (reflow)", lambda: x.type("b" * max(1, n_more)), False, t=0.8)
rows = x.screen()
check("2. wrapped word 'tail' moved to the next row", rows[3].startswith("tail"), [rows[2][-12:], rows[3][:10]])
step("2. DEL until the word comes back (reflow)", lambda: keys(*["BackSpace"] * max(1, n_more), t=0.2), False, t=0.8)
rows = x.screen()
check("2. 'tail' back on the first row of the line", rows[2].rstrip().endswith("tail"), rows[2][-12:])
step("2. typing on the joined row again (single row)", lambda: x.type("c"), True)

# selection
new_doc("select some words here\nsecond line")
keys("shift+Home", "Home")
step("2. SHIFT+RIGHT x6 selects (full redraw, highlight)", lambda: keys(*["shift+Right"] * 6, t=0.1), False)
check("2. selection set", u32("mark") != NO_MARK, u32("mark"))
step("2. typing over a SHIFT selection (full redraw)", lambda: x.type("Q"), False)
check("2. selection replaced", doc().startswith("Q some words"), repr(doc()[:20]))
step("2. typing after the selection is gone (single row again)", lambda: x.type("q"), True)
step("2. next character (single row)", lambda: x.type("r"), True)

# ------------------------------------------------------------------ 2b. windows and preview
new_doc("Windows test line\nsecond line of text\nthird")
for label, act, close in (
        ("Help window", lambda: x.key("ctrl+a"), lambda: keys("space", "space", "space", t=0.3)),   # any key: next page; 3 pages
        ("Preferences window", lambda: menu(4, 0), lambda: x.key("Escape")),
        ("File window (Save as)", lambda: menu(0, 3), lambda: x.key("Escape")),
        ("Preview", lambda: x.key("ctrl+u"), lambda: x.key("Escape"))):
    act(); settle(1.5)
    if label == "Help window":
        x.shot(os.path.join(OUT, "v104-05-help-over-text.png"))
        check("2b. Help window open over the text", find_row("HELP 1/3") > 0)
    close(); settle(1.2)
    ok, bad = screen_vs_model()
    check("2b. after closing the %s the editor matches the model" % label, ok, bad)
    step("2b. first key after the %s (the redraw after closing was full)" % label, lambda: x.type("w"), True)
    step("2b. second key after the %s (single row)" % label, lambda: x.type("v"), True)
x.shot(os.path.join(OUT, "v104-06-after-windows.png"))

# ------------------------------------------------------------------ 2c. line numbers on
x.poke(sym["prefs"] + P_LNUM, [1])
new_doc("first\nsecond line here\nthird")
check("2c. line numbers on (gutter 5)", u8("gut") == 5, u8("gut"))
ok, bad = screen_vs_model()
check("2c. gutter and text match the model", ok, bad)
keys("Up", "Home", *["Right"] * 6)
step("2c. typing with line numbers (single row)", lambda: x.type("NEW"), True)
step("2c. DEL with line numbers (single row, no leftovers)", lambda: keys("BackSpace", "BackSpace", t=0.1), True)
step("2c. RETURN renumbers the lines (full)", lambda: keys("Return", t=0.1), False)
check("2c. line 4 numbered", x.screen()[4].startswith("   4 "), x.screen()[4][:10])
x.shot(os.path.join(OUT, "v104-02-typing-80col-line-numbers.png"))
# wrap with the gutter: 75-column rows
new_doc(" ".join(["w%03d" % i for i in range(13)]))      # 64 characters
step("2c. typing the 65th character on a gutter row (fits)", lambda: x.type("e"), True)
step("2c. typing past 75 wraps the last word (full)", lambda: x.type("fghijklmnop"), False, t=0.8)
check("2c. wrapped word on the next row, gutter blank there", x.screen()[2].startswith("     w012efghijklmnop"), x.screen()[2][:24])

# ------------------------------------------------------------------ 2d. 40 columns, both gutter settings
to40()
check("2d. 40 columns", x.cols() == 40)
for lnum in (1, 0):
    x.poke(sym["prefs"] + P_LNUM, [lnum])
    new_doc("forty column row\nnext line")
    ok, bad = screen_vs_model()
    check("2d. 40 col, line numbers %s: matches the model" % ("on" if lnum else "off"), ok, bad)
    keys("Up", "Home", *["Right"] * 5)
    step("2d. 40 col (lnum %d) typing mid-row" % lnum, lambda: x.type("ABC"), True)
    step("2d. 40 col (lnum %d) DEL mid-row" % lnum, lambda: keys("BackSpace", "BackSpace", t=0.1), True)
    step("2d. 40 col (lnum %d) INST mid-row" % lnum, lambda: keys("shift+BackSpace", t=0.1), True)
    if lnum:
        x.shot(os.path.join(OUT, "v104-03-typing-40col-line-numbers.png"))
x.shot(os.path.join(OUT, "v104-04-typing-40col.png"))
# 40 col reflow
new_doc("aaaa bbbb cccc dddd eeee ffff gggg hhh")   # 38 characters
step("2d. 40 col typing to 39 (fits)", lambda: x.type("h"), True)
step("2d. 40 col typing past 40 wraps 'hhhh' (full)", lambda: x.type("hh"), False, t=0.8)
check("2d. 40 col wrapped word on row 2", x.screen()[2].startswith("hhhhhh"), x.screen()[2][:10])
to80()

# ------------------------------------------------------------------ 3. M4 line_start, long paragraphs
x.poke(sym["prefs"] + P_LNUM, [0])
new_doc("x")
for plen in (255, 256, 257, 512):
    para = ("lorem ipsum dolor sit amet " * 40)[:plen]
    poke_doc("intro line\n" + para)
    check("3. %d-char paragraph poked, cursor at its end" % plen, u32("gs") == 11 + plen and doc().endswith(para[-20:]), u32("gs"))
    check("3. status Col = %d at the end of the %d-char paragraph" % (plen + 1, plen), status_col() == plen + 1, x.status().strip())
    keys("Home", t=0.6)
    check("3. HOME goes to the paragraph start (pos 11) from %d characters in" % plen, u32("gs") == 11, u32("gs"))
    keys("shift+Home", t=0.5)     # CLR: cursor to 0, gap at the start
    check("3. status Col 1 on line 1", status_col() == 1, x.status().strip())

PARA = ("The quick brown fox jumps over the lazy dog while the MEGA65 hums along. " * 60)[:4000]
poke_doc("Long paragraph test\n" + PARA)
check("3. 4,000-char paragraph in the buffer", len(doc()) == 20 + 4000, len(doc()))
ok, bad = screen_vs_model()
check("3. 4,000-char paragraph: screen matches the model at its end", ok, bad)
check("3. status Col 4001 at the end", status_col() == 4001, x.status().strip())
t0 = time.time()
x.type("and then some more words")
settle(1.0)
check("3. typing at the end of the 4,000-char paragraph reaches the buffer", doc().endswith(PARA + "and then some more words"), repr(doc()[-30:]))
ok, bad = screen_vs_model()
check("3. after typing at the end: screen matches the model", ok, bad)
check("3. status Col 4025 after typing 24 characters", status_col() == 4025, x.status().strip())
x.shot(os.path.join(OUT, "v104-07-long-paragraph-80col.png"))
fast = predict_fast(doc() + "!", u32("gs") + 1)
step("3. one more character at the end of the long paragraph (%s expected)" % ("single row" if fast else "full"), lambda: x.type("!"), fast)
keys("Home", t=0.8)
check("3. HOME from 4,026 characters in goes to position 20", u32("gs") == 20, u32("gs"))
keys(*["Right"] * 300, t=0.8)
dd, gg = doc(), u32("gs")
fast = predict_fast(dd[:gg] + "Q" + dd[gg:], gg + 1)
step("3. typing inside the long paragraph, gap at 320 (%s expected)" % ("single row" if fast else "full"), lambda: x.type("Q"), fast, t=1.0)
check("3. status Col 302 inside the paragraph", status_col() == 302, x.status().strip())
keys("Home", t=0.8)
check("3. HOME with the gap inside the paragraph", u32("gs") == 20, u32("gs"))
x.key("alt+Down"); settle(1.0)
check("3. MEGA+DOWN to the end", u32("gs") == len(doc()), (u32("gs"), len(doc())))
ok, bad = screen_vs_model()
check("3. screen matches the model at the end again (scrolled)", ok, bad)

# ------------------------------------------------------------------ 4. M2 overlays with static frames
new_doc("format me please")
keys("Home", *["shift+Right"] * 6, t=0.4)
x.key("alt+b"); settle(1.0)
check("4. MEGA+B (format overlay, -fnonreentrant) wraps the selection", doc().startswith("**format**"), repr(doc()[:20]))
x.key("ctrl+u"); settle(1.5)
check("4. Preview overlay renders bold text", "format" in "".join(x.screen()))
x.key("Escape"); settle(1.0)
menu(4, 0); settle(0.8)
check("4. Preferences overlay opens (frame + items)", find_row("Line numbers") > 0)
x.key("Escape"); settle(1.0)
ok, bad = screen_vs_model()
check("4. editor correct after Prefs", ok, bad)
# ------------------------------------------------------------------ 5. task lists (v1.04)
G_BOX, G_BOXX, G_BULLET = 0x88, 0xF8, 0x08   # reversed bullet / reversed "x"; plain bullet
C_YELLOW, C_GREEN = 7, 5


def raw(row):
    c = x.cols()
    return x.peek(0x800 + row * c, c)


TASKS = ("Tasks\n- [ ] open item\n- [x] done item\n* [X] big done\n+ [ ] plus item\n"
         "  - [ ] nested item\n    * [x] deeper item\n- plain item\n- [y] not a task\n-[ ] no space\n")


def check_task_preview(c):
    rows = x.screen()
    exp = (("open item", G_BOX, C_YELLOW, 1), ("done item", G_BOXX, C_GREEN, 1), ("big done", G_BOXX, C_GREEN, 1),
           ("plus item", G_BOX, C_YELLOW, 1), ("nested item", G_BOX, C_YELLOW, 3), ("deeper item", G_BOXX, C_GREEN, 5),
           ("plain item", G_BULLET, C_YELLOW, 1), ("[y] not a task", G_BULLET, C_YELLOW, 1))
    for txt, g, col, gx in exp:
        y = find_row(txt, rows)
        if y < 0:
            check("5. %d col preview: %r shown" % (c, txt), False, rows[:12])
            continue
        r, cc = raw(y), x.colours(y)
        tx = rows[y].index(txt)
        check("5. %d col preview: %r gets glyph $%02X at column %d in colour %d, text 2 columns later" % (c, txt, g, gx, col),
              r[gx] == g and (cc[gx] & 15) == col and tx == gx + 2 and "[" not in rows[y][:tx],
              (hex(r[gx]), cc[gx] & 15, gx, tx, rows[y][:30]))
    y = find_row("-[ ] no space", rows)
    check("5. %d col preview: \"-[ ]\" without a space stays plain text" % c, y > 0, rows[:14])


poke_doc(TASKS)
x.key("ctrl+u"); settle(2.0)
check_task_preview(80)
x.shot(os.path.join(OUT, "v104-08-tasks-preview-80col.png"))
x.key("Escape"); settle(1.2)
to40()
x.key("ctrl+u"); settle(2.0)
check_task_preview(40)
x.shot(os.path.join(OUT, "v104-09-tasks-preview-40col.png"))
x.key("Escape"); settle(1.2)
to80()

# MEGA+5 ($98) adds the prefix, then ticks / unticks; each press is one undo step
new_doc("buy milk")
x.key("alt+5"); settle(0.8)
check("5. MEGA+5 on a plain line adds \"- [ ] \", cursor stays after the text", doc() == "- [ ] buy milk" and u32("gs") == 14, (repr(doc()), u32("gs")))
ok, bad = screen_vs_model()
check("5. editor matches the model after MEGA+5", ok, bad)
x.key("alt+5"); settle(0.8)
check("5. MEGA+5 again ticks the box", doc() == "- [x] buy milk", repr(doc()))
x.shot(os.path.join(OUT, "v104-10-tasks-editor-ticked.png"))
x.key("alt+5"); settle(0.8)
check("5. MEGA+5 again unticks it", doc() == "- [ ] buy milk", repr(doc()))
x.key("ctrl+z"); settle(0.8)
check("5. undo the untick: ticked again", doc() == "- [x] buy milk", repr(doc()))
x.key("ctrl+z"); settle(0.8)
check("5. undo the tick", doc() == "- [ ] buy milk", repr(doc()))
x.key("ctrl+z"); settle(0.8)
check("5. undo the prefix: original line", doc() == "buy milk", repr(doc()))
x.key("ctrl+y"); settle(0.8)
check("5. redo puts the prefix back", doc() == "- [ ] buy milk", repr(doc()))
ok, bad = screen_vs_model()
check("5. editor matches the model after undo / redo", ok, bad)

for start, want, label in (("* eggs", "* [ ] eggs", "a * bullet gets [ ] after it"),
                           ("+ [X] up", "+ [ ] up", "[X] unticks"),
                           ("  - [ ] sub", "  - [x] sub", "an indented task ticks"),
                           ("- [x]", "- [ ]", "a task with no text unticks")):
    new_doc(start)
    x.key("alt+5"); settle(0.8)
    check("5. MEGA+5: %s" % label, doc() == want, repr(doc()))

new_doc("one\ntwo\nthree")
keys("shift+Up", "shift+Up", t=0.4)
x.key("alt+5"); settle(1.0)
check("5. MEGA+5 on a 3-line SHIFT selection prefixes every line", doc() == "- [ ] one\n- [ ] two\n- [ ] three", repr(doc()))
x.key("ctrl+z"); settle(0.8)
check("5. one undo step restores the 3 lines", doc() == "one\ntwo\nthree", repr(doc()))

new_doc("pick me")
menu(2, 13); settle(0.6)
check("5. Format > Task item (menu) adds the prefix", doc() == "- [ ] pick me", repr(doc()))
menu(2, 13); settle(0.6)
check("5. Format > Task item again ticks the box", doc() == "- [x] pick me", repr(doc()))
x.key("ctrl+p"); settle(0.7)
x.key("Right"); settle(0.3); x.key("Right"); settle(0.9)
rows = x.screen()
y = find_row("Task item", rows)
r = raw(y) if y > 0 else b""
check("5. Format menu: Task item is the last item with MEGA+5 on the right", y == 15 and 0x01 in r and r[list(r).index(0x01) + 1] & 0x7F == ord("5"), (y, rows[y] if y > 0 else ""))
x.shot(os.path.join(OUT, "v104-11-format-menu-task-item.png"))
x.key("Escape"); settle(1.0)

x.key("ctrl+a"); settle(1.2)
keys("space", "space", t=0.6)
check("5. Help page 3 lists MEGA+5 task item and the tick / untick key",
      find_row("MEGA+S image      MEGA+5 task item") > 0 and find_row("MEGA+5 on a task ticks/unticks [x]") > 0)
x.key("space"); settle(1.2)

# save / load round trip on the floppy
new_doc("")
poke_doc("Shopping\n- [ ] apples\n- [x] bread\n  * [X] rye\n")
saved = doc()
x.key("ctrl+d"); settle(8)
st = x.status()
check("5. task list saved to floppy", "SAVED TO FLOPPY" in st, st.strip())
x.type("zz"); settle(0.5)
x.key("ctrl+l"); settle(2)
if "UNSAVED" in x.status():
    x.key("d")
settle(10)
check("5. floppy load gives the task list back byte for byte", doc() == saved, (repr(doc()[:60]), repr(saved)))
x.key("ctrl+u"); settle(2.0)
rows = x.screen()
y1, y2 = find_row("apples", rows), find_row("bread", rows)
check("5. reloaded list previews with both boxes", y1 > 0 and y2 > 0 and raw(y1)[1] == G_BOX and raw(y2)[1] == G_BOXX, (y1, y2))
x.key("Escape"); settle(1.0)
x.stop()

fails = [r for r in results if not r[1]]
print("\nSUMMARY: %d passed, %d failed" % (len(results) - len(fails), len(fails)))
for f in fails:
    print("  FAIL", f[0], f[2])
sys.exit(1 if fails else 0)
