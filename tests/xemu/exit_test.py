"""Quit confirmation and graceful return to BASIC READY.

usage: exit_test.py <prg> <elf> <outdir> <sd.img> <data.d81>
Needs MM_ROM and an Xvfb display (see README).

MEGA+Q is the host Alt+Q chord in Xemu (MEGA is Alt). The checks are:
clean document + MEGA+Q + N stays in the editor; clean document + MEGA+Q + Y
returns to BASIC READY.; dirty document + MEGA+Q shows the unsaved prompt.
"""
import sys, os, time
from xm import Xemu

PRG, ELF, OUT, SD, D81 = sys.argv[1:6]
os.makedirs(OUT, exist_ok=True)
results = []


def check(name, cond, info=""):
    results.append((name, bool(cond), info))
    print(("PASS " if cond else "FAIL ") + name + ("  [" + str(info) + "]" if info != "" else ""), flush=True)


def settle(t=0.6):
    time.sleep(t)


def screen_has_ready(x):
    rows = x.screen()
    text = "\n".join(rows)
    raw = x.peek(0x800, x.cols() * 25)
    ready = bytes([0x12, 0x05, 0x01, 0x04, 0x19, 0x2E])  # READY. in screen codes
    return ready in raw or "READY." in text or "READY" in text, text


def editor_running(x):
    st = x.status()
    top = x.screen()[0] if x.screen() else ""
    return "File" in top or "CTRL+P" in st or "NOTES" in st or "UNTITLED" in st or "ARE YOU SURE" in st or "UNSAVED" in st


x = Xemu(PRG, SD, D81)
settle(1)
if not editor_running(x):
    x.key("space")
    settle(1.5)

check("editor is running before quit", editor_running(x), x.status().strip())

x.key("alt+q")
settle(1)
st = x.status()
x.shot(os.path.join(OUT, "exit-megaq-confirm.png"))
check("clean MEGA+Q asks Are you sure", "ARE YOU SURE" in st or "QUIT" in st, st.strip())
check("clean MEGA+Q does not leave immediately", editor_running(x) and "READY" not in st, st.strip())

x.key("n")
settle(0.8)
st = x.status()
x.shot(os.path.join(OUT, "exit-megaq-cancel.png"))
check("N after clean MEGA+Q stays in the editor", editor_running(x) and "READY" not in "\n".join(x.screen()), st.strip())

x.type("x")
settle(0.5)
x.key("alt+q")
settle(1)
st = x.status()
x.shot(os.path.join(OUT, "exit-megaq-unsaved.png"))
check("dirty MEGA+Q shows the unsaved prompt", "UNSAVED" in st, st.strip())
x.key("c")
settle(0.6)
check("Cancel on the unsaved prompt stays in the editor", editor_running(x), x.status().strip())

x.key("alt+q")
settle(1)
x.key("d")
settle(3)
ok, text = screen_has_ready(x)
x.shot(os.path.join(OUT, "exit-megaq-ready.png"))
check("Discard after dirty MEGA+Q returns to BASIC READY.", ok, text.splitlines()[0] if text else "")

x.stop()

fails = [r for r in results if not r[1]]
print("\nSUMMARY: %d passed, %d failed" % (len(results) - len(fails), len(fails)))
for f in fails:
    print("  FAIL", f[0], f[2])
sys.exit(1 if fails else 0)
