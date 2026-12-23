#!/usr/bin/env python3
"""Make a D81 disk image holding the program (needs: pip install d64).

usage: mkd81.py program.prg out.d81
The disk holds MEGA-MARKDOWN first, then AUTOBOOT.C65. BOOT finds
AUTOBOOT.C65 by name, and putting MEGA-MARKDOWN first keeps LOAD "*",8
loading the editor. AUTOBOOT.C65 is a tokenized BASIC 65 program,
`10 RUN "MEGA-MARKDOWN"`, so a MEGA65 that boots with this image mounted
starts the editor. Manual DLOAD + RUN still works.
"""
import os, sys
from pathlib import Path
from d64 import DiskImage

# 10 RUN "MEGA-MARKDOWN"
# $01 $20 load address, next-line pointer $2016, line 10, RUN token $8A,
# quoted name, end of line, end of program.
AUTOBOOT = bytes([
    0x01, 0x20,
    0x16, 0x20, 0x0A, 0x00, 0x8A, 0x22,
    0x4D, 0x45, 0x47, 0x41, 0x2D, 0x4D, 0x41, 0x52, 0x4B, 0x44, 0x4F, 0x57, 0x4E,
    0x22, 0x00,
    0x00, 0x00,
])

prg, out = sys.argv[1], Path(sys.argv[2])
if os.path.exists(out):
    os.remove(out)
DiskImage.create('d81', out, b'MEGA#MARKDOWN', b'RC')
with DiskImage(out, mode='w') as img:
    with img.path(b'MEGA-MARKDOWN').open('w', ftype='prg') as f:
        f.write(open(prg, 'rb').read())
    with img.path(b'AUTOBOOT.C65').open('w', ftype='prg') as f:
        f.write(AUTOBOOT)
with DiskImage(out) as img:
    for line in img.directory():
        print(line)
