#!/usr/bin/env python3
"""Append the overlay/font store to the PRG, compressed (v1.01; v1.03; v1.04 ZX0).

The linker places the font at $B800 and then the overlays (.ovp, .ovu,
.ovx, .ovm; run address $B800) with load addresses one after another: that
is the store image main() needs in bank 1 at $12000 (STORE_BANK). The image
is compressed with ZX0 (v1.04; Einar Saukas' optimal compressor, format v2,
BSD-3-Clause, https://github.com/einar-saukas/ZX0, built by build.sh) and
written right after the resident hi code (__hi_end) behind the magic "MMZ";
main() unpacks it to bank 1 straight after a LOAD (sys.s store_unpack) and
clears the magic. The PRG must still end by $F6FF, the top of BASIC 65
program text that DLOAD fills in bank-0 RAM (also under I/O and the KERNAL).

decompress() below follows sys.s store_unpack step by step; the build
fails unless it gives back the exact image.
usage: packstore.py <elf> <prg> <objcopy> <readelf> <zx0>"""
import sys, subprocess, tempfile, os

MAGIC = b"MMZ"


def compress(src, zx0):
    with tempfile.TemporaryDirectory() as d:
        i, o = os.path.join(d, "store.bin"), os.path.join(d, "store.zx0")
        open(i, "wb").write(src)
        subprocess.run([zx0, "-f", i, o], check=True, stdout=subprocess.DEVNULL)
        return open(o, "rb").read()


def decompress(c):
    """ZX0 v2 decoder, the same steps as sys.s store_unpack."""
    st = {"s": 0, "buf": 0x80, "inv": 0}
    o = bytearray()

    def get():
        b = c[st["s"]]; st["s"] += 1
        return b

    def bit():
        st["buf"] = (st["buf"] << 1) & 0x1FF
        cy = st["buf"] >> 8
        st["buf"] &= 0xFF
        if st["buf"] == 0:
            b = get()
            cy = b >> 7
            st["buf"] = ((b << 1) | 1) & 0xFF
        return cy

    def gamma(first=None, inv=0):
        v = 1
        cy = bit() if first is None else first
        while not cy:
            v = (v << 1 | (bit() ^ inv)) & 0xFFFF
            cy = bit()
        return v

    def copy(off, n):
        assert 0 < off <= len(o), "bad offset"
        for _ in range(n):
            o.append(o[-off])

    last = 1
    state = "lit"
    while True:
        if state == "lit":
            for _ in range(gamma()):
                o.append(get())
            if bit():
                state = "new"
                continue
            copy(last, gamma())
            state = "new" if bit() else "lit"
            continue
        msb = gamma(inv=1)
        if msb == 256:
            assert st["s"] == len(c), "trailing data after the end marker"
            return bytes(o)
        lsb = get()
        last = msb * 128 - (lsb >> 1)
        copy(last, gamma(first=lsb & 1) + 1)
        state = "new" if bit() else "lit"


def main():
    elf, prg, objcopy, readelf, zx0 = sys.argv[1:6]
    nm = subprocess.run([objcopy.replace("objcopy", "nm"), elf], capture_output=True, text=True).stdout
    sym = {l.split()[2]: int(l.split()[0], 16) for l in nm.splitlines() if len(l.split()) == 3}
    lma = {".ovp": sym["__ovp_lma"], ".ovu": sym["__ovu_lma"], ".ovx": sym["__ovx_lma"],
           ".fontd": 0xB800, ".ovm": sym["__ovm_lma"], ".ovd": sym["__ovd_lma"]}
    base, store, end = 0x2001 - 2, 0xB800, sym["__store_end"]
    at = sym["__hi_end"]  # v1.03: the compressed store goes straight after the hi code
    assert sym["__hi_end"] <= 0xB9D0, "hi code past $B9CF"
    assert end - store <= 0x7000, "store image past bank 1 $18FFF (FLIST at $19000)"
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
    z = compress(bytes(img), zx0)
    assert decompress(z) == bytes(img), "ZX0 round trip failed"
    open(prg + ".store.bin", "wb").write(img)   # expected bank-1 image (tests)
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
