#!/usr/bin/env python3
"""pics.py OUT.png test...: every picture (pic*.raw) of the tests, one row per test"""
import glob, sys, numpy as np
from PIL import Image
rows = []
for t in sys.argv[2:]:
    r = []
    for f in sorted(glob.glob(f'run/{t}/ms/PSP/GAME/PMDRED/pic*.raw')):
        d = np.fromfile(f, '<u2'); w, h = int(d[0]), int(d[1]); d = d[2:].reshape(h, w)
        i = Image.fromarray(np.stack([(d >> s & 31) * 255 // 31 for s in (0, 5, 10)], -1).astype('u1')); i.save(f[:-3] + 'png'); r.append(i)
    rows.append(r)
o = Image.new('RGB', (410 * max(map(len, rows)), 250 * len(rows)), (60, 60, 60))
for y, r in enumerate(rows):
    for x, i in enumerate(r): o.paste(i, (x * 410, y * 250))
o.save(sys.argv[1])
