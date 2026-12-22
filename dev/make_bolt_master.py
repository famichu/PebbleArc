"""Export the charging bolt as a dot-by-dot PNG: 1 image pixel = 1 watchface pixel.

The bolt lives in a 6x12 box on the face (the battery cell itself is 14x8), so the master is
exactly 6x12 - no upscaling. Draw into it pixel by pixel and hand it back; dev/make_icons.py
style handling will turn it into light/dark variants.

A zoomed copy is written alongside purely for viewing, because white pixels on a transparent
6x12 canvas are invisible in normal image viewers.

Run:  python dev/make_bolt_master.py [output_dir]
"""
from PIL import Image, ImageDraw
import os
import sys

DEFAULT_DIR = "/mnt/d/Users/famichu/OneDrive/hobby/Pebble/simple/icon"

# The box the marker occupies on screen, and the three strokes the shipped C code draws into it.
# src/c/arc-face.c: bx = shell_x + (shell_w - 6)/2, by = shell_y + (shell_h - 12)/2, then
#   (bx+5,by) -> (bx,by+5) ; (bx,by+5) -> (bx+5,by+5) ; (bx+5,by+5) -> (bx,by+11)
BOX = (6, 12)
STROKES = [((5, 0), (0, 5)), ((0, 5), (5, 5)), ((5, 5), (0, 11))]

ZOOM = 24


def build():
    im = Image.new("RGBA", BOX, (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for a, b in STROKES:
        # width=1 with no joint style is Bresenham, matching the 1px device lines.
        d.line([a, b], fill=(255, 255, 255, 255))
    return im


def main():
    out_dir = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else DEFAULT_DIR)
    os.makedirs(out_dir, exist_ok=True)

    bolt = build()
    path = os.path.join(out_dir, "charging.png")
    bolt.save(path)

    zoomed = bolt.resize((BOX[0] * ZOOM, BOX[1] * ZOOM), Image.NEAREST)
    sheet = Image.new("RGB", (zoomed.width, zoomed.height), (24, 24, 26))
    sheet.paste(zoomed, (0, 0), zoomed)
    zoom_path = os.path.join(out_dir, "charging_zoom.png")
    sheet.save(zoom_path)

    print("wrote %s  %dx%d RGBA  (1 px = 1 watchface px)" % (path, *bolt.size))
    print("wrote %s  %dx%d  view-only, %dx nearest" % (zoom_path, *sheet.size, ZOOM))

    back = Image.open(path).convert("RGBA")
    filled = sum(1 for y in range(back.height) for x in range(back.width)
                 if back.getpixel((x, y))[3] > 0)
    print("\n%d of %d pixels set:" % (filled, back.width * back.height))
    for y in range(back.height):
        print("   " + "".join("#" if back.getpixel((x, y))[3] > 0 else "." for x in range(back.width)))


if __name__ == "__main__":
    main()
