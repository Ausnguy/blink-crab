"""Turn the screens shots.c drew into the README's pictures: shots.py FROM TO"""
import glob
import os
import sys

from PIL import Image, ImageDraw

src, out = sys.argv[1:3]
os.makedirs(out, exist_ok=True)


def big(path):
    im = Image.open(path).convert("RGB")
    return im.resize((im.width * 2, im.height * 2), Image.NEAREST)


frames = sorted(glob.glob(src + "/demo-*.ppm"))
for p in sorted(set(glob.glob(src + "/*.ppm")) - set(frames)):
    im = big(p)
    mask = Image.new("L", im.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, im.width - 1, im.height - 1), 24, fill=255)
    im.putalpha(mask)
    im.save(os.path.join(out, os.path.basename(p)[:-4] + ".png"), optimize=True)

# One palette for the whole loop, from a spread of its frames.
some = [Image.open(p).convert("RGB") for p in frames[::12]]
strip = Image.new("RGB", (some[0].width, some[0].height * len(some)))
for n, im in enumerate(some):
    strip.paste(im, (0, n * im.height))
pal = strip.quantize(128, dither=Image.Dither.NONE)
anim = [big(p).quantize(palette=pal, dither=Image.Dither.NONE) for p in frames]
anim[0].save(os.path.join(out, "demo.gif"), save_all=True, append_images=anim[1:], duration=100, loop=0, optimize=False)
