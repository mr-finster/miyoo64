#!/usr/bin/env python3
# miyoo/tools/make_icon.py <out.png>: the port's icon, drawn from shapes (a road to the sea, a palm, a road sign; no game art)
import math, sys
from PIL import Image, ImageDraw
S = 8                                       # drawn eight times as big, then averaged down to 128x128
def P(pts): return [(x * S, y * S) for x, y in pts]
im = Image.new('RGBA', (128 * S, 128 * S), (0, 0, 0, 0))
d = ImageDraw.Draw(im)
poly = lambda pts, c: d.polygon(P(pts), fill=c)
ball = lambda x, y, r, c: d.ellipse((x * S - r * S, y * S - r * S, x * S + r * S, y * S + r * S), fill=c)
def curve(a, b, c, w0, w1, col, n=60):      # a stroke along a bent line, w0 wide at a, w1 at c
    for i in range(n + 1):
        t = i / n
        x = (1 - t) ** 2 * a[0] + 2 * t * (1 - t) * b[0] + t * t * c[0]
        y = (1 - t) ** 2 * a[1] + 2 * t * (1 - t) * b[1] + t * t * c[1]
        ball(x, y, (w0 + (w1 - w0) * t) / 2, col)

d.rectangle((0, 0, 128 * S, 128 * S), fill=(255, 176, 92))                      # an evening sky in three bands
poly([(0, 0), (128, 0), (128, 28), (0, 28)], (244, 112, 104))
poly([(0, 28), (128, 28), (128, 46), (0, 46)], (250, 144, 96))
ball(74, 62, 17, (255, 238, 150))                                              # the sun, half behind the sea
poly([(0, 62), (128, 62), (128, 82), (0, 82)], (38, 150, 178))
for x, y, w in ((66, 67, 26), (72, 72, 16)): d.rounded_rectangle((x * S, y * S, (x + w) * S, (y + 2) * S), S, fill=(255, 226, 150))
poly([(0, 78), (40, 74), (128, 82), (128, 128), (0, 128)], (66, 160, 88))        # the land
edge = []; right = []; mid = []                                                # the road: two bends to the shore
for i in range(81):
    t = i / 80; y = 128 - 49 * t; w = 58 * (1 - t) ** 1.25 + 1.5
    x = 60 + 20 * math.sin(t * 4.6) * (1 - 0.35 * t)
    edge.append((x - w / 2, y)); right.append((x + w / 2, y)); mid.append((x, y, w))
poly(edge + right[::-1], (250, 244, 232))
poly([(x - w * .44, y) for x, y, w in mid] + [(x + w * .44, y) for x, y, w in mid[::-1]], (62, 64, 78))
for a, b in ((4, 14), (22, 32), (40, 48), (55, 61)):
    s = mid[a:b + 1]; poly([(x - w * .035, y) for x, y, w in s] + [(x + w * .035, y) for x, y, w in s[::-1]], (255, 206, 62))
curve((107, 100), (111, 66), (100, 38), 7, 4, (112, 72, 50))                     # the palm
for bx, by, cx, cy in ((90, 24, 76, 36), (92, 34, 82, 50), (103, 18, 119, 26), (110, 30, 120, 46), (96, 20, 88, 14)):
    curve((100, 38), (bx, by), (cx, cy), 8, 1.5, (30, 112, 74))
poly([(33, 62), (38, 62), (38, 112), (33, 112)], (206, 210, 216))                 # the sign: a bend ahead
def diamond(r, c):
    q = Image.new('RGBA', im.size, (0, 0, 0, 0)); e = ImageDraw.Draw(q); k = r * S / math.sqrt(2) * 1.06
    e.rounded_rectangle((36 * S - k, 42 * S - k, 36 * S + k, 42 * S + k), 4 * S, fill=c)
    im.alpha_composite(q.rotate(45, Image.BICUBIC, center=(36 * S, 42 * S)))
diamond(29, (44, 44, 52, 255)); diamond(26, (255, 204, 48, 255))
curve((33, 57), (32, 47), (37, 43), 5, 5, (44, 44, 52)); curve((37, 43), (42, 39), (40, 32), 5, 5, (44, 44, 52))
poly([(32.5, 33), (47.5, 33), (40, 23)], (44, 44, 52))
m = Image.new('L', im.size, 0); ImageDraw.Draw(m).rounded_rectangle((4 * S, 4 * S, 124 * S - 1, 124 * S - 1), 22 * S, fill=255)
im.putalpha(m)
im.resize((128, 128), Image.LANCZOS).save(sys.argv[1], optimize=True)
