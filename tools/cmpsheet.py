#!/usr/bin/env python3
"""cmpsheet.py <test>: chip picture, software picture and their differences, side by side"""
import glob, struct, sys
import numpy as np
from PIL import Image
rows = []
for f in sorted(glob.glob(f'run/{sys.argv[1]}/ms/PSP/GAME/PMDRED/cmp*.raw')):
    d = np.fromfile(f, '<u2'); w, h = int(d[0]), int(d[1])
    p = [(np.stack([(x >> s & 31) * 255 // 31 for s in (0, 5, 10)], -1)).astype('u1') for x in (d[2:2 + w * h].reshape(h, w), d[2 + w * h:2 + 2 * w * h].reshape(h, w))]
    diff = (np.abs(p[0].astype(int) - p[1]).max(-1) > 9).astype('u1')[..., None].repeat(3, -1) * 255
    rows.append(np.pad(np.concatenate([p[0], p[1], diff], 1), ((0, 4), (0, 1200 - 3 * w), (0, 0)), constant_values=128)); print(f, w, h)
if rows: Image.fromarray(np.concatenate(rows)).save(f'run/{sys.argv[1]}/cmp.png')
