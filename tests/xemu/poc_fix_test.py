"""PoC v0.1 fix checks: 40-column left edge and the line counter."""
import sys, struct, subprocess, os
from xm import Xemu
PRG, ELF = sys.argv[1], sys.argv[2]
OUT = sys.argv[3]
os.makedirs(OUT, exist_ok=True)
nm = subprocess.run([os.environ.get("NM", "llvm-nm"), ELF], capture_output=True, text=True).stdout
sym = {l.split()[2]: int(l.split()[0], 16) for l in nm.splitlines() if len(l.split()) == 3}
BUF = 0x40000
x = Xemu(PRG, sys.argv[4], sys.argv[5])
x.start()
fails = []
def check(name, cond, info=""):
    print(("PASS " if cond else "FAIL ") + name, info)
    if not cond: fails.append(name)
def line_ok(tag):
    gs = struct.unpack("<I", x.peek(sym["gs"], 4))[0]
    cl = struct.unpack("<H", x.peek(sym["cur_line"], 2))[0]
    pre = x.peek(BUF, gs) if gs else b""
    exp = 1 + pre.count(b"\n")
    st = x.status()
    check("line counter " + tag, cl == exp and ("L%d " % exp in st or "Ln %d " % exp in st), "cur_line=%d expected=%d status=%r" % (cl, exp, st.strip()))
# 40-column left edge
check("starts in 40 columns", x.cols() == 40)
regs = x.peek(0xFFD3040, 0x20)
tx = regs[0x0C] | ((regs[0x0D] & 0x0F) << 8); bd = regs[0x1C] | ((regs[0x1D] & 0x3F) << 8)
check("40-col TEXTXPOS == side border", tx == bd, "TEXTXPOS=$%X SDBDRWD=$%X" % (tx, bd))
x.type("Left edge test: LLLL IIII [[[[ HHHH\nWord wrap should keep whole words together on each row of text.\n")
x.shot(OUT + "/poc-fix-40col-left-edge.png")
line_ok("after typing")
# aggressive edits
x.type("* one\n")
x.type("two\n\n")          # list exit
line_ok("after list exit")
x.type("1. first\nsecond\n\n")
line_ok("after numbered list exit")
x.key(*["BackSpace"] * 30)
line_ok("after 30 backspaces")
x.key("Up", "Up", "Up", "Up", "Up", "Up")
line_ok("after 6 ups at top")
x.key(*["Left"] * 10)
line_ok("after lefts")
x.key(*["Down"] * 10)
line_ok("after downs past end")
x.key(*["BackSpace"] * 200, gap=0.0)
import time; time.sleep(3)
line_ok("after deleting everything")
x.key("Home")
line_ok("after CLR/HOME")
x.type("a\nb\nc\n"); x.key("Up","Up","Up","Up", "BackSpace", "BackSpace", "Down", "Down", "Down", "Right", "Right")
line_ok("after mixed")
x.key("ctrl+w"); 
check("CTRL+W to 80 col", x.cols() == 80)
regs = x.peek(0xFFD3040, 0x20)
check("80-col TEXTXPOS $50", regs[0x0C] == 0x50)
x.shot(OUT + "/poc-fix-80col.png")
x.key("ctrl+w")
x.shot(OUT + "/poc-fix-40col-after-toggle.png")
regs = x.peek(0xFFD3040, 0x20)
tx = regs[0x0C] | ((regs[0x0D] & 0x0F) << 8); bd = regs[0x1C] | ((regs[0x1D] & 0x3F) << 8)
check("40-col TEXTXPOS == border after toggle", tx == bd, "TEXTXPOS=$%X SDBDRWD=$%X" % (tx, bd))
x.stop()
print("FAILS:", fails)
sys.exit(1 if fails else 0)
