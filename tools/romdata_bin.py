#!/usr/bin/env python3
"""The list of the ROM's data for the PSP: romdata_bin.py pmd.elf runs.txt romdata.bin

runs.txt (tools/rom_scrub.py --from-list) has each zeroed run as
"<section symbol> <offset> <ROM offset> <length>". With the linked program's
addresses this becomes romdata.bin, read once at start (port/core/romdata.c)
and then freed, so the program carries no table:

    "PMDROM1\\0", u32 count, u32 sum, then per run, sorted by ROM offset:
    SLEB128 ROM offset from the last run's end, ULEB128 length,
    SLEB128 address from the last address's end (address 0: a section the
    link left out; its bytes only count for the sum)
"""
import struct
import sys

from rom_scrub import Elf


def uleb(v):
    out = bytearray()
    while True:
        b = v & 0x7F
        v >>= 7
        out.append(b | (0x80 if v else 0))
        if not v:
            return out


def sleb(v):
    out = bytearray()
    while True:
        b = v & 0x7F
        v >>= 7
        done = (v == 0 and not b & 0x40) or (v == -1 and b & 0x40)
        out.append(b | (0 if done else 0x80))
        if done:
            return out


elf_path, runs_path, out_path = sys.argv[1:4]
addr = {nm: v for nm, shndx, v, size, local, f, typ in Elf(elf_path).symbols()
        if nm.startswith('port_romdata_') and shndx != 0}
runs, check = [], 0
for line in open(runs_path):
    if line.startswith('# sum '):
        check = int(line.split()[2], 16)
        continue
    sym, off, rom, length = line.split()
    base = addr.get(sym)
    runs.append((int(rom), int(length), base + int(off) if base is not None else 0))
runs.sort()
data = bytearray(b'PMDROM1\0' + struct.pack('<II', len(runs), check))
rom_end = dest_end = 0
used = 0
for rom, length, dest in runs:
    data += sleb(rom - rom_end) + uleb(length)
    if dest:
        data += sleb(dest - dest_end)
        dest_end = dest + length
        used += length
    else:
        data += sleb(-dest_end)
    rom_end = rom + length
open(out_path, 'wb').write(data)
print('%s: %d runs, %d bytes from the ROM (%d for sections left out)' %
      (out_path, len(runs), used, sum(r[1] for r in runs) - used))
