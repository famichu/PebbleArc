"""Build the appstore artwork for Arc: a 45-degree split showing the dark and light themes.

The store wants iconSmall 80x80 and iconLarge 144x144 (publish.py prompts for exactly those), plus
screenshots whose filenames must begin with the platform name. The face is round, so everything is
masked to a circle over black rather than left as a square with dead corners.

Run:  python dev/make_store_assets.py
"""
from PIL import Image, ImageDraw
import os

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
LIGHT = os.path.join(PROJECT, "docs", "light.png")
DARK = os.path.join(PROJECT, "docs", "dark.png")
OUT = os.path.join(PROJECT, "store")

FACE = 260
SUPERSAMPLE = 8
# Which theme lands in which triangle of the anti-diagonal (the 45-degree line from
# bottom-left to top-right): x+y < size is the upper-left triangle.
BACKGROUND = (8, 8, 10)


def split_diagonal(light, dark):
    """Light above-left of the 45-degree line, dark below-right, with an anti-aliased seam.

    Only the mask is supersampled. Resampling the artwork itself (260 -> 2080 -> 260) softened
    the glyphs and made LANCZOS ring by ~45 levels next to them, which a tolerance-based check
    then misreports as a seam error.
    """
    big = FACE * SUPERSAMPLE
    mask = Image.new("L", (big, big), 0)
    ImageDraw.Draw(mask).polygon([(0, 0), (big, 0), (0, big)], fill=255)  # upper-left triangle
    mask = mask.resize((FACE, FACE), Image.LANCZOS)
    return Image.composite(light.convert("RGB"), dark.convert("RGB"), mask)


def circular(img):
    size = img.width
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).ellipse((0, 0, size - 1, size - 1), fill=255)
    out = Image.new("RGB", (size, size), BACKGROUND)
    out.paste(img, (0, 0), mask)
    return out


def main():
    os.makedirs(OUT, exist_ok=True)
    light = Image.open(LIGHT)
    dark = Image.open(DARK)
    if light.size != dark.size:
        raise SystemExit("source screenshots must match: %s vs %s" % (light.size, dark.size))

    composed = circular(split_diagonal(light, dark))
    hero = os.path.join(OUT, "thumbnail.png")
    composed.save(hero)
    print("thumbnail (260):", hero)

    for name, size in (("icon_small.png", 80), ("icon_large.png", 144)):
        path = os.path.join(OUT, name)
        composed.resize((size, size), Image.LANCZOS).save(path)
        print("%-16s %dx%d" % (name, size, size))

    # Screenshots for the store gallery: the split hero plus each theme on its own.
    # publish.py infers the platform from the filename prefix, so these are gabbro_.
    composed.save(os.path.join(OUT, "gabbro_split.png"))
    light.convert("RGB").save(os.path.join(OUT, "gabbro_light.png"))
    dark.convert("RGB").save(os.path.join(OUT, "gabbro_dark.png"))
    print("wrote gabbro_split.png, gabbro_light.png, gabbro_dark.png")

    # Sanity: compare the mean luminance of each triangle. Counting bright pixels does not work
    # here - the dark theme is white glyphs on black, so it legitimately has bright cells too.
    grey = composed.convert("L")
    def mean(x0, x1, y0, y1):
        vals = [grey.getpixel((x, y)) for y in range(y0, y1) for x in range(x0, x1)]
        return sum(vals) / len(vals)
    ul_mean = mean(50, 120, 50, 120)     # inside the upper-left triangle
    lr_mean = mean(150, 215, 150, 215)   # inside the lower-right triangle
    print("upper-left mean=%.0f   lower-right mean=%.0f" % (ul_mean, lr_mean))
    if not (ul_mean > 140 and lr_mean < 110 and ul_mean - lr_mean > 80):
        raise SystemExit("the split does not read as light-over-dark - check the sources")


if __name__ == "__main__":
    main()
