#!/usr/bin/env python3
"""Takes the game data out of the linked program: split_data.py IN.elf OUT.elf game.dat

The last segment (.gamedata) goes to a file of its own; in the program its
place is only reserved, as part of the first segment's zeroed memory.
"""
import os, struct, sys

src, dst, dat = sys.argv[1:4]
d = bytearray(open(src, 'rb').read())
phoff, shoff = struct.unpack_from('<II', d, 28)
phsize, phnum, shsize, shnum, shstr = struct.unpack_from('<5H', d, 42)
ph = [list(struct.unpack_from('<8I', d, phoff + i * phsize)) for i in range(phnum)]
ph = [p for p in ph if p[0] == 1]  # loaded ones only
assert len(ph) == 2, 'expected two load segments'
off, vaddr, size = ph[1][1], ph[1][2], ph[1][4]
assert vaddr >= ph[0][2] + ph[0][5], 'data must come last'
if os.path.exists(dat):
    os.remove(dat)  # a running test may have the old one linked
open(dat, 'wb').write(d[off:off + size])
ph[0][5] = vaddr + size - ph[0][2]  # the program's memory size
struct.pack_into('<8I', d, phoff, *ph[0])
d[phoff + phsize:phoff + phnum * phsize] = bytes((phnum - 1) * phsize)
struct.pack_into('<H', d, 44, 1)
for i in range(shnum):
    o = shoff + i * shsize
    if struct.unpack_from('<I', d, o + 12)[0] == vaddr and struct.unpack_from('<I', d, o + 20)[0] == size:
        struct.pack_into('<I', d, o + 4, 8)  # SHT_NOBITS
    elif struct.unpack_from('<I', d, o + 16)[0] >= off + size:
        struct.pack_into('<I', d, o + 16, struct.unpack_from('<I', d, o + 16)[0] - size)
assert shoff >= off + size
struct.pack_into('<I', d, 32, shoff - size)
del d[off:off + size]
open(dst, 'wb').write(d)
print(f'{dat}: {size} bytes at {vaddr:#x}; program file {len(d)} bytes, memory up to {vaddr + size:#x}')
