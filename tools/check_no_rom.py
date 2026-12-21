#!/usr/bin/env python3
"""Looks for the ROM's data in files to share: check_no_rom.py ROM file...

Every 64-byte piece of each file (at 16-byte steps) is looked up in the ROM;
pieces of one or two byte values (zeros, fills) do not count. Prints the
stretches found and exits with 1 if any is longer than --max (default 64).
"""
import sys
import numpy as np

args = sys.argv[1:]
limit = 64
if '--max' in args:
    i = args.index('--max'); limit = int(args[i + 1]); del args[i:i + 2]
rom = open(args[0], 'rb').read()
W, STEP = 64, 16
a = np.frombuffer(rom + bytes(8), dtype=np.uint8)
keys = np.zeros(len(rom), dtype=np.uint64)
for k in range(8):
    keys |= a[k:k + len(rom)].astype(np.uint64) << np.uint64(8 * (7 - k))
order = np.argsort(keys, kind='stable'); keys = keys[order]

def found(piece):
    key = np.uint64(int.from_bytes(piece[:8], 'big'))
    lo, hi = np.searchsorted(keys, key, 'left'), np.searchsorted(keys, key, 'right')
    if hi - lo > 64:
        return rom.find(piece) >= 0
    return any(rom[int(order[i]):int(order[i]) + W] == piece for i in range(lo, hi))

bad = 0
for path in args[1:]:
    d = open(path, 'rb').read()
    runs, start, last = [], None, None
    for off in range(0, len(d) - W + 1, STEP):
        piece = d[off:off + W]
        if len(set(piece)) > 2 and found(piece):
            if start is None or off > last + W:
                if start is not None:
                    runs.append((start, last + W))
                start = off
            last = off
    if start is not None:
        runs.append((start, last + W))
    total = sum(b - a for a, b in runs)
    print('%s: %d bytes in %d stretches found in the ROM' % (path, total, len(runs)))
    for a_, b_ in sorted(runs, key=lambda r: r[0] - r[1])[:10]:
        print('   %#x-%#x (%d)' % (a_, b_, b_ - a_))
    bad += sum(1 for a_, b_ in runs if b_ - a_ > limit)
sys.exit(1 if bad else 0)
