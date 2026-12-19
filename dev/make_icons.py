"""Turn the white artwork in icon/ into two gabbro-sized variants for the Arc face.

The source PNGs are white line art on transparency, which reads well on the dark palette and
disappears on the light one. Rather than recolour by hand, the light variant remaps near-white
pixels to black and leaves saturated colours (the yellow sun) alone.

Run:  ~/pebble/tools/.venv/bin/python dev/make_icons.py
"""
from PIL import Image
import glob
import os
import sys

DEFAULT_SRC = "/mnt/d/Users/famichu/OneDrive/hobby/Pebble/simple/icon"
SRC = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else DEFAULT_SRC)
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "resources", "images")

BOX_W = 40
BOX_H = 26
WHITE_LUMA = 200      # anything at or above this is treated as "the artwork's white"


def fit(im):
    """Scale the whole canvas into BOX_W x BOX_H, centred on a transparent frame."""
    ratio = min(BOX_W / im.width, BOX_H / im.height)
    w = max(1, round(im.width * ratio))
    h = max(1, round(im.height * ratio))
    # LANCZOS on a 2400px source is slow and rings; the art is flat colour, so BILINEAR is fine.
    small = im.resize((w, h), Image.BILINEAR)
    canvas = Image.new("RGBA", (BOX_W, BOX_H), (0, 0, 0, 0))
    canvas.paste(small, ((BOX_W - w) // 2, (BOX_H - h) // 2), small)
    return canvas


def to_light(im):
    px = im.load()
    out = im.copy()
    op = out.load()
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = px[x, y]
            if a and (0.299 * r + 0.587 * g + 0.114 * b) >= WHITE_LUMA:
                op[x, y] = (0, 0, 0, a)
    return out


def main():
    for sub in ("light", "dark"):
        os.makedirs(os.path.join(OUT, sub), exist_ok=True)
    for path in sorted(glob.glob(os.path.join(SRC, "*.png"))):
        name = os.path.basename(path)
        im = fit(Image.open(path).convert("RGBA"))
        im.save(os.path.join(OUT, "dark", name))
        to_light(im).save(os.path.join(OUT, "light", name))
        print("%-18s -> %dx%d" % (name, im.width, im.height))
    print("\nwrote", OUT)


if __name__ == "__main__":
    main()
