#!/usr/bin/env python3
"""Append the overlay/font store to the PRG.

The linker places the overlays (.ovp, .ovu, .ovx) at run address $B800
with load addresses one after another from $B800, then the font. This
writes each section's bytes at its load address, so the PRG runs from
$2001 to the end of the store (at most $F6FF, the top of BASIC 65 program
text, which DLOAD fills in bank-0 RAM).
usage: packstore.py <elf> <prg> <objcopy> <readelf>"""
import sys, subprocess, tempfile, os, re
elf, prg, objcopy, readelf = sys.argv[1:5]
out = subprocess.run([readelf, "-S", "-W", elf], capture_output=True, text=True).stdout
sects = {}
for line in out.splitlines():
    m = re.search(r"\]\s+(\.\w+)\s+\S+\s+([0-9a-f]+)\s+([0-9a-f]+)\s+([0-9a-f]+)", line)
    if m: sects[m.group(1)] = (int(m.group(2), 16), int(m.group(4), 16))
nm = subprocess.run([objcopy.replace("objcopy", "nm"), elf], capture_output=True, text=True).stdout
sym = {l.split()[2]: int(l.split()[0], 16) for l in nm.splitlines() if len(l.split()) == 3}
lma = {".ovp": sym["__ovp_lma"], ".ovu": sym["__ovu_lma"], ".ovx": sym["__ovx_lma"],
       ".fontd": sym["__store_end"] - 0x400}
data = bytearray(open(prg, "rb").read())
base = 0x2001 - 2
end = sym["__store_end"]
assert end <= 0xF700, "store past $F6FF"
hi_end = sym["__hi_end"]
assert hi_end <= 0xB800, "hi code past $B7FF"
need = end - base + 1
if len(data) < need: data += bytes(need - len(data))
for s, a in lma.items():
    with tempfile.NamedTemporaryFile(delete=False) as t: pass
    subprocess.run([objcopy, "-O", "binary", "--only-section=" + s, elf, t.name], check=True)
    b = open(t.name, "rb").read(); os.unlink(t.name)
    data[a - base:a - base + len(b)] = b
    print("%-6s load $%04X-$%04X  %5d bytes" % (s, a, a + len(b) - 1, len(b)))
# stamp byte after the store: main() copies the store only when it is $5A
data[end - base:end - base + 1] = b"\x5a"
del data[end - base + 1:]
open(prg, "wb").write(data)
print("PRG $2001-$%04X, %d bytes" % (end - 1, len(data)))
