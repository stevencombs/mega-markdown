"""Typing benchmark in Xemu (v1.04): video frames per keystroke.

Needs a build with the test-only hook: MM_CFLAGS=-DMM_BENCH bash build.sh
(editor.c bench(): types bench_n copies of bench_k through do_key + redraw,
sounds off, and counts $D7FA CPU:FRAMECOUNT frames in bench_frames). Xemu
emulates the 45GS02 at its 40.5 MHz cycle costs, so the numbers are Xemu
measurements; real hardware may differ slightly (VERIFY).

usage: bench_typing.py <prg> <elf> <sd.img> <data.d81> [label]
"""
import sys, os, subprocess, time, struct
from xm import Xemu

PRG, ELF, SD, D81 = sys.argv[1:5]
LABEL = sys.argv[5] if len(sys.argv) > 5 else PRG
NM = os.environ.get("NM", "llvm-nm")
sym = {}
for l in subprocess.run([NM, ELF], capture_output=True, text=True).stdout.splitlines():
    f = l.split()
    if len(f) == 3:
        sym[f[2]] = int(f[0], 16)
BUF, BUFSZ, NO_MARK = 0x40000, 0x14000, 0xFFFFFFFF
x = Xemu(PRG, SD, D81)


def u32(s):
    return struct.unpack("<I", x.peek(sym[s], 4))[0]


def poke_doc(text):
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
    time.sleep(0.3)
    x.key("Left"); time.sleep(0.4); x.key("Right"); time.sleep(1.2)


def bench(key, n):
    x.poke(sym["bench_k"], [key])
    x.poke(sym["bench_n"], [n])
    for _ in range(200):
        time.sleep(0.25)
        if x.peek(sym["bench_n"], 1)[0] == 0:
            break
    return struct.unpack("<H", x.peek(sym["bench_frames"], 2))[0]


def cols(c):
    for _ in range(3):
        if x.cols() == c:
            return
        x.key("ctrl+w"); time.sleep(1.5)


x.start()
PAL = not (x.peek(0xFFD306F, 1)[0] & 0x80)
fps = 50.0 if PAL else 60.0
N = 40
ROUNDS = 4
PARA = ("The quick brown fox jumps over the lazy dog while the MEGA65 hums along. " * 60)[:4000]
cases = []
for c in (80, 40):
    cols(c)
    for lnum in (0, 1):
        x.poke(sym["prefs"] + 14, [lnum])
        poke_doc("# Notes\nshort line\n")
        x.key("Left"); time.sleep(0.5)          # end of "short line"
        ty = de = 0
        for _ in range(ROUNDS):              # 4 x 40 keys each: better than 1-frame resolution
            ty += bench(0x61, N)
            de += bench(0x14, N)
        cases.append(("%d col, line numbers %s, typing in a short line" % (c, "on" if lnum else "off"), ty, N * ROUNDS))
        cases.append(("%d col, line numbers %s, DEL in a short line" % (c, "on" if lnum else "off"), de, N * ROUNDS))
    x.poke(sym["prefs"] + 14, [0])
    poke_doc("Long paragraph test\n" + PARA)
    cases.append(("%d col, typing at the end of a 4,000-char paragraph" % c, bench(0x61, N), N))
    cases.append(("%d col, DEL at the end of a 4,000-char paragraph" % c, bench(0x14, N), N))
x.stop()
print("BENCH %s (%s; frame = %.1f ms)" % (LABEL, "PAL 50 Hz" if PAL else "NTSC 60 Hz", 1000 / fps))
for name, fr, n in cases:
    print("  %-56s %3d keys %4d frames = %5.3f frames/key = %6.2f ms/key" % (name, n, fr, fr / n, fr / n * 1000 / fps))
