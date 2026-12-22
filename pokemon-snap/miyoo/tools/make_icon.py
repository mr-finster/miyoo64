#!/usr/bin/env python3
# miyoo/tools/make_icon.py <out.png>: the port's icon, drawn from shapes (a camera; no game art)
import sys
from PIL import Image, ImageDraw
im = Image.new('RGBA', (128, 128), (0, 0, 0, 0))
d = ImageDraw.Draw(im)
d.rounded_rectangle((4, 4, 123, 123), 22, fill=(32, 120, 200, 255))
d.rounded_rectangle((18, 40, 109, 98), 10, fill=(240, 240, 240, 255))
d.rectangle((44, 30, 70, 42), fill=(240, 240, 240, 255))
d.ellipse((42, 48, 86, 92), fill=(40, 40, 48, 255))
d.ellipse((52, 58, 76, 82), fill=(90, 160, 230, 255))
d.ellipse((90, 48, 100, 58), fill=(230, 60, 50, 255))
im.save(sys.argv[1], optimize=True)
