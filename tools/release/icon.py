"""assets/icon.png: this port's own picture (nothing of the game's): falling columns of light and a door.

    tools/release/icon.py OUT.png        needs Pillow
"""
import random
import sys

from PIL import Image, ImageDraw, ImageFilter

S = 1024                                # drawn at twice the size
rnd = random.Random(12)
im = Image.new('RGB', (S, S), (3, 10, 5))
d = ImageDraw.Draw(im)
cell, gap = 40, 10
for col in range(S // (cell + gap) + 1):
    x = col * (cell + gap) + 12
    head, tail = rnd.randint(4, 24), rnd.randint(7, 15)
    for row in range(S // (cell + gap) + 1):
        k = 1 - (head - row) / tail if row <= head else 0
        if k <= 0 or rnd.random() < 0.12:
            continue
        y = row * (cell + gap) + 12
        c = (190, 255, 205) if row == head else (int(20 * k), int(40 + 170 * k), int(20 + 60 * k))
        # each mark is a few strokes of its own on a 3 x 4 grid: no letters
        for i in range(3):
            for j in range(4):
                if rnd.random() < 0.55:
                    d.rectangle((x + i * 13, y + j * 10, x + i * 13 + 9, y + j * 10 + 7), fill=c)
# the door, a little open, light behind it
door = (352, 230, 672, 1024)
glow = Image.new('L', (S, S), 0)
ImageDraw.Draw(glow).rectangle((door[0] - 30, door[1] - 30, door[2] + 30, S), fill=230)
glow = glow.filter(ImageFilter.GaussianBlur(60))
im = Image.composite(Image.new('RGB', (S, S), (150, 255, 180)), im, glow)
d = ImageDraw.Draw(im)
d.rectangle(door, fill=(235, 255, 240))
d.polygon([(door[0], door[1]), (door[0] + 215, door[1] + 62), (door[0] + 215, S), (door[0], S)], fill=(8, 26, 13))
d.ellipse((door[0] + 172, 640, door[0] + 196, 672), fill=(120, 230, 150))
mask = Image.new('L', (S, S), 0)
ImageDraw.Draw(mask).rounded_rectangle((0, 0, S - 1, S - 1), 190, fill=255)
im.putalpha(mask)
im.resize((512, 512), Image.LANCZOS).save(sys.argv[1], optimize=True)
