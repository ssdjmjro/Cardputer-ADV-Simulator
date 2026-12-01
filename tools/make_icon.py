#!/usr/bin/env python3
"""Draw the simulator's app icon: a tiny white Cardputer ADV with a wave on its screen."""
import math, sys
from PIL import Image, ImageDraw

S = 4  # draw big, shrink for smooth edges
W = 256 * S
im = Image.new("RGBA", (W, W), (0, 0, 0, 0))
d = ImageDraw.Draw(im)
def R(x0, y0, x1, y1, r, fill): d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], r * S, fill=fill)
R(10, 52, 246, 210, 18, (40, 42, 46, 255))        # dark back shell
R(8, 44, 248, 202, 18, (236, 237, 239, 255))      # white front
R(14, 50, 64, 98, 6, (250, 250, 250, 255))        # label
d.rectangle([20 * S, 64 * S, 58 * S, 78 * S], fill=(25, 25, 25, 255))  # "ADV"
d.ellipse([33 * S, 84 * S, 39 * S, 94 * S], fill=(242, 107, 42, 255))  # mic
R(70, 50, 150, 98, 7, (15, 15, 17, 255))          # screen
pts = [(74 + i, 74 + 13 * math.sin(i / 72 * 2 * math.pi)) for i in range(73)]
for i in range(len(pts) - 1):
    t = i / 72
    c = (int(56 + (176 - 56) * t), int(214 + (92 - 214) * t), 255, 255)
    d.line([(pts[i][0] * S, pts[i][1] * S), (pts[i + 1][0] * S, pts[i + 1][1] * S)], fill=c, width=5 * S)
R(178, 50, 242, 98, 7, (250, 250, 250, 255))      # stamp
d.rectangle([184 * S, 58 * S, 206 * S, 70 * S], fill=(226, 49, 43, 255))
R(212, 70, 232, 90, 4, (31, 107, 67, 255))
for r in range(4):                                # keyboard: strip + pills
    y = 106 + r * 24
    d.rectangle([14 * S, y * S, 242 * S, (y + 7) * S], fill=(250, 250, 250, 255))
    for c in range(10):
        x = 18 + c * 22.6
        col = (242, 107, 42, 255) if (r == 2 and c == 0) else (28, 28, 30, 255)
        R(x, y + 10, x + 17, y + 19, 4.5, col)
im = im.resize((256, 256), Image.LANCZOS)
out = sys.argv[1] if len(sys.argv) > 1 else "assets/icon.png"
im.save(out)
print("icon:", out)
