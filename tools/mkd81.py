#!/usr/bin/env python3
"""Make a D81 disk image holding the program (needs: pip install d64).

usage: mkd81.py program.prg out.d81
The file is stored as a PRG named "MEGA-MARKDOWN" (PETSCII upper case,
which lists as lower case in the MEGA65's lower-case character set).
"""
import os, sys
from pathlib import Path
from d64 import DiskImage

prg, out = sys.argv[1], Path(sys.argv[2])
if os.path.exists(out):
    os.remove(out)
DiskImage.create('d81', out, b'MEGA#MARKDOWN', b'RC')
with DiskImage(out, mode='w') as img:
    with img.path(b'MEGA-MARKDOWN').open('w', ftype='prg') as f:
        f.write(open(prg, 'rb').read())
with DiskImage(out) as img:
    for line in img.directory():
        print(line)
