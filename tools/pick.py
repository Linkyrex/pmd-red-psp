#!/usr/bin/env python3
"""pick.py OUT.png test:frame ...: chosen screenshots, full size, two per row"""
import sys, numpy as np
from PIL import Image
im = []
for a in sys.argv[2:]:
    t, f = a.split(':')
    d = np.fromfile(f'run/{t}/ms/PSP/GAME/PMDRED/shot{int(f):05d}.raw', '<u2').reshape(272, 480)
    im.append(Image.fromarray(np.stack([(d >> s & 31) * 255 // 31 for s in (0, 5, 10)], -1).astype('u1')))
o = Image.new('RGB', (968, 280 * ((len(im) + 1) // 2)), (90, 90, 90))
for i, p in enumerate(im): o.paste(p, (i % 2 * 488, i // 2 * 280))
o.save(sys.argv[1])
