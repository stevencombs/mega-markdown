"""MEGA#Markdown v1.0 Stage 1 end-to-end test in Xemu.

usage: stage1_test.py <prg> <elf> <outdir> <sd.img> <data.d81>
Needs MM_ROM (a MEGA65 ROM image, never committed) and an Xvfb display
(MM_DISPLAY, default :91). The SD image must hold a NOTES.MD of 64 KB.
Checks the real document in chip RAM, cur_line and the screen via
Xemu's uartmon, and saves screenshots into <outdir>.
"""
import sys, os, struct, subprocess, time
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
results = []


def check(name, cond, info=""):
    results.append((name, bool(cond), info))
    print(("PASS " if cond else "FAIL ") + name + ("  [" + info + "]" if info else ""), flush=True)


x = Xemu(PRG, SD, D81)


def u32(s):
    return struct.unpack("<I", x.peek(sym[s], 4))[0]


def doc():
    gs, ge = u32("gs"), u32("ge")
    a = x.peek(BUF, gs) if gs else b""
    b = x.peek(BUF + ge, BUFSZ - ge) if ge < BUFSZ else b""
    return (a + b).decode("latin-1"), gs


def line_ok(tag):
    d, gs = doc()
    cl = struct.unpack("<H", x.peek(sym["cur_line"], 2))[0]
    exp = 1 + d[:gs].count("\n")
    st = x.status()
    shown = ("L%d:" % exp in st) or ("Ln %d " % exp in st) or ("*" not in st and "L" not in st)
    check("line counter " + tag, cl == exp, "cur_line=%d expected=%d status=%r" % (cl, exp, st.strip()))


def settle(t=0.6):
    time.sleep(t)


def clear_doc():
    # select everything with CLR + mark + end, then delete
    x.key("shift+Home")
    x.key("ctrl+k")
    for _ in range(3):
        x.key("ctrl+g"); x.type("999\n"); settle(0.3)
    x.key("End") if False else None
    x.key("Down", "Down", "Down")
    x.key("BackSpace")
    settle()


x.start()
# ---------------------------------------------------------------- start-up
check("starts in 40 columns (Xemu reports CAPS LOCK up)", x.cols() == 40)
r = x.peek(0xFFD3040, 0x20)
tx = r[0x0C] | ((r[0x0D] & 0x0F) << 8)
bd = r[0x1C] | ((r[0x1D] & 0x3F) << 8)
check("40-col left edge: TEXTXPOS == side border", tx == bd, "TEXTXPOS=$%X SDBDRWD=$%X" % (tx, bd))

# ---------------------------------------------------------------- typing, wrap, counts
para = "Word wrap keeps whole words together on every row of this long paragraph so nothing splits."
x.type("# Chapter One\n" + para + "\n")
settle(1.5)
d, gs = doc()
check("typing reaches the buffer", d == "# Chapter One\n" + para + "\n", repr(d[:60]))
rows = x.screen()
wrapped = [rr.rstrip() for rr in rows[2:5]]  # row 0 = menu bar, row 1 = heading (Stage 2)
ok = all(not w.startswith(" ") for w in wrapped if w) and " ".join(w for w in wrapped if w) == para
check("40-col word wrap: no split words, no leading spaces", ok, " | ".join(wrapped))
x.shot(OUT + "/s1-01-40col-wrap-left-edge.png")
words = 2 + len(para.split())
st = x.status()
check("word count in status", ("W%d " % words) in st, st.strip())
check("char count in status", ("C%d" % len(d)) in st, st.strip())

# ---------------------------------------------------------------- lists
x.type("* apples\npears\n\n1. first\nsecond\n\nafter\n")
settle()
d, gs = doc()
exp = "# Chapter One\n" + para + "\n* apples\n* pears\n1. first\n2. second\nafter\n"
check("auto lists: * and 1. continue, double RETURN exits", d == exp, repr(d[len(para) + 14:]))
x.type("- dash\n\n+ plus\n\n9. nine\nten\n\n")
d, gs = doc()
check("auto lists: - and + continue, 9. -> 10.", d.endswith("after\n- dash\n+ plus\n9. nine\n10. ten\n") and gs == len(d), repr(d[-40:]))
line_ok("after lists")

# ---------------------------------------------------------------- aggressive line counter
x.key(*["BackSpace"] * 25, gap=0.02); settle(1.5)
line_ok("after 25 fast backspaces")
x.key(*["Up"] * 30, gap=0.02); settle(1.5)
line_ok("after 30 ups (past the top)")
x.key(*["Down"] * 40, gap=0.02); settle(1.5)
line_ok("after 40 downs (past the end)")
x.key(*["Left"] * 15, gap=0.02); x.key(*["Right"] * 30, gap=0.02); settle(1.5)
line_ok("after left/right runs")
x.key("shift+Home"); settle()
line_ok("after CLR (top)")
check("CLR puts the cursor at 0", doc()[1] == 0)

# ---------------------------------------------------------------- go to line
x.key("ctrl+g"); x.type("4\n"); settle()
d, gs = doc()
check("go to line 4", d[:gs].count("\n") == 3 and (gs == 0 or d[gs - 1] == "\n"), "gs=%d" % gs)
line_ok("after go to line")
x.key("ctrl+g"); x.type("999\n"); settle()
d, gs = doc()
check("go to line past the end goes to the last line", d[:gs].count("\n") == d.count("\n"), "gs=%d len=%d" % (gs, len(d)))

# ---------------------------------------------------------------- outline
x.key("shift+Home")
x.type("## Section A\nText A.\n### Sub A1\nmore\n## Section B\nend\n")
settle()
x.key("ctrl+o"); settle(1)
scr = x.screen()
x.shot(OUT + "/s1-02-heading-outline.png")
heads = [l.strip() for l in scr[2:9] if l.strip()]  # row 0 = menu bar, row 1 = title (Stage 2)
check("outline lists headings in order", heads[:4] == ["## Section A", "### Sub A1", "## Section B", "# Chapter One"], str(heads[:5]))
x.key("Up", "Up", "Up", "Up", "Up"); x.key("Down", "Down"); x.key("Return"); settle()
d, gs = doc()
check("outline jump to '## Section B'", d[gs:gs + 12] == "## Section B", repr(d[gs:gs + 12]))
line_ok("after outline jump")

# ---------------------------------------------------------------- find
x.key("shift+Home")
x.key("ctrl+f"); x.type("section\n"); settle()
d, gs = doc()
check("find (case-insensitive) selects first match", d[gs - 7:gs] == "Section" and d[gs - 10:gs] == "## Section", repr(d[gs - 10:gs]))
x.shot(OUT + "/s1-03-find-selected.png")
x.key("ctrl+n"); settle()
d, gs2 = doc()
check("find next jumps to the next match", gs2 > gs and d[gs2 - 7:gs2 + 2] == "Section B", repr(d[gs2 - 7:gs2 + 2]))
x.key("ctrl+n"); settle()
st = x.status()
check("find next wraps to the top", "WRAPPED" in st, st.strip())
x.key("Escape")  # clear selection

# ---------------------------------------------------------------- replace (all) + undo
before, _ = doc()
x.key("ctrl+e"); x.type("\n"); settle(0.3)  # keep find text 'section'
x.type("Part\n"); settle(0.5)
x.type("a"); settle(1.5)
d, gs = doc()
check("replace all", d == before.replace("Section", "Part").replace("section", "Part"), "REPLACED" in x.status() and x.status().strip())
x.shot(OUT + "/s1-04-replace-all.png")
x.key("ctrl+z"); settle(1)
d, gs = doc()
check("undo replace-all restores the text in one step", d == before)
x.key("ctrl+y"); settle(1)
d, gs = doc()
check("redo replace-all", d == before.replace("Section", "Part"))
x.key("ctrl+z"); settle(1)

# interactive replace: y, n, then ESC
x.key("ctrl+g"); x.type("$\n"); x.type("\nbanana bandana cabana\n"); settle()
before, _ = doc()
x.key("ctrl+e"); x.key(*["BackSpace"] * 10); x.type("ana\n"); settle(0.3)
x.key(*["BackSpace"] * 10); x.type("ANA\n"); settle(0.6)
x.type("y"); settle(0.5); x.type("n"); settle(0.5); x.key("Escape"); settle()
d, gs = doc()
check("interactive replace: Y replaced the 1st match, N skipped the 2nd, ESC stopped",
      d == before.replace("banana bandana cabana", "bANAna bandana cabana"), repr(d[-25:]))
check("replace reports the count", "REPLACED 1 MATCH" in x.status(), x.status().strip())
x.key("ctrl+z"); settle()
check("undo interactive replace", doc()[0] == before)

# ---------------------------------------------------------------- undo / redo (20 steps)
x.key("ctrl+g"); x.type("$\n"); x.key("Return"); settle()
d, gs = doc()
check("go to line $ = end of document", gs == len(d), "gs=%d len=%d" % (gs, len(d)))
base, _ = doc()
x.type(" ".join("w%d" % i for i in range(1, 26)) + " ")
settle(1)
d, _ = doc()
check("typed 25 words", d == base + " ".join("w%d" % i for i in range(1, 26)) + " ", repr(d[len(base) - 5:][:60]))
for i in range(3):
    x.key("ctrl+z"); settle(0.3)
d, _ = doc()
check("undo x3 removes the last 3 words", d == base + " ".join("w%d" % i for i in range(1, 23)) + " ", repr(d[-20:]))
x.key("ctrl+y"); x.key("alt+y"); settle(0.5)
d, _ = doc()
check("redo x2 (CTRL+Y and MEGA+Y)", d == base + " ".join("w%d" % i for i in range(1, 25)) + " ", repr(d[-20:]))
x.key("ctrl+y"); settle(0.3)
for i in range(25):
    x.key("alt+z" if i % 2 else "ctrl+z"); settle(0.25)
settle(1)
d, _ = doc()
check("20-step limit: 25 undos stop after 20 steps", d == base + " ".join("w%d" % i for i in range(1, 6)) + " ", repr(d[-30:]))
check("'NOTHING TO UNDO' after the 20th", "NOTHING TO UNDO" in x.status(), x.status().strip())
for i in range(20):
    x.key("ctrl+y"); settle(0.2)
settle(1)
d, _ = doc()
check("redo all 20 steps", d == base + " ".join("w%d" % i for i in range(1, 26)) + " ", repr(d[-20:]))
line_ok("after undo/redo")

# ---------------------------------------------------------------- mark / copy / cut / paste
def goto_end():
    x.key("ctrl+g"); x.type("$\n"); settle(0.4)
goto_end(); x.key("Return"); x.type("copy THIS text here"); settle()
x.key("Home"); x.key(*["Right"] * 5); x.key("ctrl+k"); x.key(*["Right"] * 4); settle(0.6)
x.shot(OUT + "/s1-05-selection.png")
check("selection shows SEL", "SEL" in x.status(), x.status().strip())
x.key("ctrl+c"); settle()
check("copy message", "COPIED 4" in x.status(), x.status().strip())
goto_end(); x.key("Return"); x.key("ctrl+v"); settle()
d, gs = doc()
check("paste copied text", d.endswith("copy THIS text here\nTHIS"), repr(d[-30:]))
x.key("alt+z"); settle()
check("undo paste (MEGA+Z)", doc()[0].endswith("copy THIS text here\n"), repr(doc()[0][-25:]))
x.key("Up"); x.key("Home"); x.key("ctrl+k"); x.key(*["Right"] * 5); x.key("ctrl+x"); settle()
d, gs = doc()
check("cut selection", d.endswith("\nTHIS text here\n"), repr(d[-25:]))
goto_end(); x.key("alt+v"); settle()
d, gs = doc()
check("paste cut text with MEGA+V", d.endswith("\nTHIS text here\ncopy "), repr(d[-25:]))
x.key("Up"); x.key("ctrl+x"); settle()
d, gs = doc()
check("cut with no mark takes the whole line", "THIS text here" not in d, repr(d[-25:]))
x.key("ctrl+v"); settle()
check("paste the line back", "\nTHIS text here\ncopy " in doc()[0], repr(doc()[0][-30:]))
x.key("ctrl+k"); x.key("Left", "Left"); x.type("Z"); settle()
d, gs = doc()
check("typing over a selection replaces it", d[gs - 1] == "Z", repr(d[gs - 5:gs + 3]))
line_ok("after clipboard")

# ---------------------------------------------------------------- 80 columns
x.key("ctrl+w"); settle(1)
check("CTRL+W -> 80 columns", x.cols() == 80)
r = x.peek(0xFFD3040, 0x20)
check("80-col TEXTXPOS $50", r[0x0C] == 0x50)
x.key("shift+Home"); settle()
st = x.status()
check("80-col status shows words and chars", "words" in st and "chars" in st, st.strip())
x.shot(OUT + "/s1-06-80col.png")
x.key("ctrl+a"); settle(0.8); x.shot(OUT + "/s1-07-help-1.png"); x.key("space"); settle(0.8)
x.shot(OUT + "/s1-08-help-2.png"); x.key("space"); settle(0.8); x.key("space"); settle(0.8)  # v1.03: 3 pages
x.key("alt+4"); settle(1)
check("MEGA+4 -> 40 columns", x.cols() == 40)
r = x.peek(0xFFD3040, 0x20)
tx = r[0x0C] | ((r[0x0D] & 0x0F) << 8); bd = r[0x1C] | ((r[0x1D] & 0x3F) << 8)
check("40-col left edge after switching back", tx == bd)

# ---------------------------------------------------------------- SD save / load
goto_end(); x.type("Saved line.\n")
saved, _ = doc()
x.key("ctrl+b"); settle(3)
st = x.status()
check("SD save", "SAVED TO SD" in st, st.strip())
x.type("JUNK"); settle()
x.key("ctrl+r"); settle(4)
d, gs = doc()
check("SD load returns the saved text", d == saved, "len %d vs %d" % (len(d), len(saved)))
x.shot(OUT + "/s1-09-sd-reload.png")
line_ok("after SD load")

# ---------------------------------------------------------------- floppy save / load
x.type("Floppy line.\n")
saved, _ = doc()
x.key("ctrl+d"); settle(8)
st = x.status()
check("floppy save", "SAVED TO FLOPPY" in st, st.strip())
x.type("MORE JUNK"); settle()
x.key("ctrl+l"); settle(10)
d, gs = doc()
check("floppy load returns the saved text", d == saved, "len %d vs %d" % (len(d), len(saved)))
x.shot(OUT + "/s1-10-floppy-reload.png")

# ---------------------------------------------------------------- quit
x.type("x"); x.key("Escape"); settle()
check("ESC with unsaved text asks first", "UNSAVED" in x.status(), x.status().strip())
x.key("d"); settle(4)  # v1.0: [S]ave [D]iscard [C]ancel prompt
x.shot(OUT + "/s1-11-quit-basic.png")
scr = "\n".join(x.screen())
x.stop()
fails = [r for r in results if not r[1]]
print("\nSUMMARY: %d passed, %d failed" % (len(results) - len(fails), len(fails)))
for f in fails:
    print("  FAIL", f[0], f[2])
sys.exit(1 if fails else 0)
