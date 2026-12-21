#!/usr/bin/env python3
"""partial.py <test>: sheet of the screenshots a running test has written so far"""
import glob, sys, numpy as np
from PIL import Image
f = sorted(glob.glob(f"run/{sys.argv[1]}/ms/PSP/GAME/PMDRED/shot*.raw"))
o = Image.new("RGB", (1440, 163 * ((len(f) + 4) // 5)))
for i, n in enumerate(f):
    d = np.fromfile(n, "<u2")
    if d.size == 130560:
        d = d.reshape(272, 480)
        o.paste(Image.fromarray(np.stack([(d >> s & 31) * 255 // 31 for s in (0, 5, 10)], -1).astype("u1")).resize((288, 163)), (i % 5 * 288, i // 5 * 163))
o.save(f"run/{sys.argv[1]}/partial.png")
