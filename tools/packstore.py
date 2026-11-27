#!/usr/bin/env python3
"""Append the overlay/font store to the PRG, compressed (v1.01; v1.03).

The linker places the font at $B800 and then the overlays (.ovp, .ovu,
.ovx, .ovm; run address $B800) with load addresses one after another: that
is the store image main() needs in bank 1 at $12000 (STORE_BANK). The image
is compressed (simple LZ, below) and written right after the resident hi
code (__hi_end, v1.03; $B800 before) behind the magic "MMZ"; main() unpacks
it to bank 1 straight after a LOAD and clears the magic. The PRG must still end by $F6FF, the top of BASIC 65 program text
that DLOAD fills in bank-0 RAM (also under I/O and the KERNAL).

Stream: control byte c
  c < $80 : c+1 literal bytes follow
  c >= $80: copy (c & $7F) + 4 bytes from <offset> bytes back (16-bit LE)
usage: packstore.py <elf> <prg> <objcopy> <readelf>"""
import sys, subprocess, tempfile, os, re

MAGIC = b"MMZ"
MINM, MAXM, MAXL = 4, 0x7F + 4, 0x80


def compress(src):
    out, lit, i, n = bytearray(), bytearray(), 0, len(src)
    heads = {}

    def flush():
        while lit:
            chunk = lit[:MAXL]
            out.append(len(chunk) - 1)
            out.extend(chunk)
            del lit[:MAXL]

    while i < n:
        best, boff = 0, 0
        if i + MINM <= n:
            for j in reversed(heads.get(bytes(src[i:i + 3]), [])[-256:]):
                l = 0
                while l < MAXM and i + l < n and src[j + l] == src[i + l]:
                    l += 1
                if l > best:
                    best, boff = l, i - j
                    if l == MAXM:
                        break
        if best >= MINM:
            flush()
            out.append(0x80 | (best - MINM))
            out += bytes((boff & 0xFF, boff >> 8))
            step = best
        else:
            lit.append(src[i])
            step = 1
        for k in range(i, min(i + step, n - 2)):
            heads.setdefault(bytes(src[k:k + 3]), []).append(k)
        i += step
    flush()
    return bytes(out)


def decompress(c, size):
    o, s = bytearray(), 0
    while len(o) < size:
        b = c[s]; s += 1
        if b < 0x80:
            o += c[s:s + b + 1]; s += b + 1
        else:
            off = c[s] | c[s + 1] << 8; s += 2
            for _ in range((b & 0x7F) + MINM):
                o.append(o[-off])
    return bytes(o)


def main():
    elf, prg, objcopy, readelf = sys.argv[1:5]
    nm = subprocess.run([objcopy.replace("objcopy", "nm"), elf], capture_output=True, text=True).stdout
    sym = {l.split()[2]: int(l.split()[0], 16) for l in nm.splitlines() if len(l.split()) == 3}
    lma = {".ovp": sym["__ovp_lma"], ".ovu": sym["__ovu_lma"], ".ovx": sym["__ovx_lma"],
           ".fontd": 0xB800, ".ovm": sym["__ovm_lma"]}
    base, store, end = 0x2001 - 2, 0xB800, sym["__store_end"]
    at = sym["__hi_end"]  # v1.03: the compressed store goes straight after the hi code
    assert sym["__hi_end"] <= 0xB800, "hi code past $B7FF"
    assert end - store <= 0x6000, "store image past bank 1 $17FFF (FLIST at $18000)"
    data = bytearray(open(prg, "rb").read())
    img = bytearray(end - store)
    firsts = []
    for s, a in lma.items():
        with tempfile.NamedTemporaryFile(delete=False) as t:
            pass
        subprocess.run([objcopy, "-O", "binary", "--only-section=" + s, elf, t.name], check=True)
        b = open(t.name, "rb").read(); os.unlink(t.name)
        img[a - store:a - store + len(b)] = b
        if s != ".fontd":
            firsts.append(b[:3])
        print("%-6s image $%04X-$%04X  %5d bytes" % (s, a, a + len(b) - 1, len(b)))
    # an overlay loaded at $B800 must never look like the magic (second RUN)
    assert at < store or MAGIC not in firsts, "an overlay starts with the store magic"
    z = compress(img)
    assert decompress(z, len(img)) == bytes(img), "compressor round trip failed"
    blob = MAGIC + z
    zend = at + len(blob)
    assert zend <= 0xF700, "compressed store past $F6FF ($%04X)" % zend
    del data[at - base:]
    if len(data) < at - base:
        data += bytes(at - base - len(data))
    data += blob
    open(prg, "wb").write(data)
    print("store image %d bytes -> %d compressed (%.0f%%), $%04X-$%04X (%d bytes free to $F6FF)" % (len(img), len(blob), 100.0 * len(blob) / len(img), at, zend - 1, 0xF700 - zend))
    print("low code $2001-$%04X (%d bytes free to $9DFF), hi code $A000-$%04X" % (sym["__data_load_start"] + sym["__data_size"] - 1, 0x9E00 - sym["__data_load_start"] - sym["__data_size"], at - 1))
    print("PRG $2001-$%04X, %d bytes" % (zend - 1, len(data)))


if __name__ == "__main__":
    main()
