"""Graceful quit: ESC / CTRL+Q return to BASIC READY. with VIC-IV restored.

usage: exit_test.py <prg> <elf> <outdir> <sd.img> <data.d81>
Needs MM_ROM and an Xvfb display (see README).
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


x = Xemu(PRG, SD, D81)
settle(1)
if "MEGA#" in x.status() or "HELP" in "".join(x.screen()) or "CTRL+P" in x.status():
    pass
else:
    x.key("space")
    settle(1.5)

st = x.status()
check("editor is running before quit", "MEGA#" in st or "CTRL+P" in st or "NOTES" in st, st.strip())
chr_before = x.peek(0xFFD3068, 4)
check("editor CHARPTR is the custom font bank", chr_before[2] != 0 or chr_before[0] != 0, chr_before.hex())

x.key("Escape")
settle(3)
ok, text = screen_has_ready(x)
x.shot(os.path.join(OUT, "exit-esc-ready.png"))
check("ESC on a saved document returns to BASIC READY.", ok, text.splitlines()[0] if text else "")

spr = x.peek(0xFFD3015, 1)[0]
check("sprites disabled after quit", spr == 0, hex(spr))
chr_after = x.peek(0xFFD3068, 4)
font = 0x5F000
got = chr_after[0] | (chr_after[1] << 8) | (chr_after[2] << 16)
check("CHARPTR no longer points at the editor font", got != font, hex(got))
hot = x.peek(0xFFD305D, 1)[0]
check("VIC-IV hot registers on after quit", (hot & 0x80) != 0, hex(hot))
check("recovery copy marked clean after quitting", x.peek(0x8000008, 1)[0] == 0)

x.stop()

fails = [r for r in results if not r[1]]
print("\nSUMMARY: %d passed, %d failed" % (len(results) - len(fails), len(fails)))
for f in fails:
    print("  FAIL", f[0], f[2])
sys.exit(1 if fails else 0)
