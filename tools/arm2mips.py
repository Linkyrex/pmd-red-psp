#!/usr/bin/env python3
"""Turns a data-only ARM object into a MIPS one: arm2mips.py IN.o OUT.o

The game's data and songs are assembled by the upstream build for ARM. Data is
the same on both (little endian, 32-bit pointers, addends stored in place);
only the ELF header and the meaning of the relocation numbers differ, and the
one that data uses, a 32-bit address, is number 2 on both. Anything else, or
any code, is an error.
"""
import struct, sys

EM_ARM, EM_MIPS = 40, 8
# As psp-gcc marks its objects: allegrex, eabi32, no reorder
MIPS_FLAGS = 0x10A23001


def main(src, dst, flags):
    d = bytearray(open(src, 'rb').read())
    if d[:6] != b'\x7fELF\x01\x01' or struct.unpack_from('<H', d, 18)[0] != EM_ARM:
        sys.exit(f'{src}: not a little-endian ARM object')
    shoff, = struct.unpack_from('<I', d, 0x20)
    size, num = struct.unpack_from('<HH', d, 0x2E)
    for i in range(num):
        o = shoff + i * size
        _, typ, shflags, _, off, length, _, info = struct.unpack_from('<8I', d, o)
        if typ == 4:
            sys.exit(f'{src}: RELA relocations')
        if shflags & 4 and length:
            sys.exit(f'{src}: contains code')
        if typ == 9:
            for k in range(off, off + length, 8):
                if d[k + 4] != 2:
                    sys.exit(f'{src}: relocation type {d[k + 4]}')
        if typ == 0x70000003:  # .ARM.attributes: meaningless now
            struct.pack_into('<I', d, o + 4, 1)
            struct.pack_into('<I', d, o + 8, 0x80000000)  # SHF_EXCLUDE
    struct.pack_into('<H', d, 18, EM_MIPS)
    struct.pack_into('<I', d, 36, flags)
    open(dst, 'wb').write(d)


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], int(sys.argv[3], 0) if len(sys.argv) > 3 else MIPS_FLAGS)
