#!/usr/bin/env python3
"""compare_scrub.py DIR_A DIR_B: the scrubbed objects of two builds (one with the
real ROM, one with the stand-in of zeros) must hold the same data. Prints each
section whose loaded bytes differ: ROM data the list does not cover."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rom_scrub import Elf

a_dir, b_dir = sys.argv[1:3]
bad = total = 0
for root, _, files in os.walk(a_dir):
    for f in files:
        if not f.endswith('.o'):
            continue
        pa = os.path.join(root, f); pb = os.path.join(b_dir, os.path.relpath(pa, a_dir))
        ea, eb = Elf(pa), Elf(pb)
        sb = {s['name']: s for s in eb.sections}
        for s in ea.sections:
            if s['type'] != 1 or not (s['flags'] & 2) or s['flags'] & 4 or s['size'] == 0:
                continue
            t = sb.get(s['name'])
            da = ea.data[s['off']:s['off'] + s['size']]
            db = eb.data[t['off']:t['off'] + t['size']] if t else b''
            diff = [i for i in range(min(len(da), len(db))) if da[i] != db[i]] + list(range(len(db), len(da)))
            total += 1
            if diff:
                bad += 1
                print('%s %s: %d bytes differ, first at %d' % (os.path.relpath(pa, a_dir), s['name'], len(diff), diff[0]))
print('%d of %d data sections differ' % (bad, total))
sys.exit(1 if bad else 0)
