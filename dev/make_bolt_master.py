"""Export the charging bolt as an editable PNG master.

Written into the same folder as the weather/step artwork so it can be redrawn the same way.
The shape is the one that survived the offline raster test: at 6x12 px on the watch, filled
polygons of most bolt outlines collapse into a blob, so this silhouette was picked by ASCII
inspection rather than by eye.

White on transparency, matching the existing icon convention - dev/make_icons.py turns that
into a black-ink variant for the light theme and leaves saturated colours alone.

Run:  python dev/make_bolt_master.py [output_dir]
"""
from PIL import Image, ImageDraw
import os
import sys

DEFAULT_DIR = "/mnt/d/Users/famichu/OneDrive/hobby/Pebble/simple/icon"
OUT_NAME = "charging.png"

# Bolt outline on a 10 x 20 grid (1:2, the ratio it occupies on the watch).
GRID = (10, 20)
POLY = [(7, 0), (1, 11), (5, 11), (3, 20), (10, 8), (6, 8)]

SCALE = 16          # 10x20 -> 160x320, roomy enough to redraw inside
SS = 4              # supersample so the exported edges are smooth


def render(size, colour=(255, 255, 255, 255)):
    w, h = size
    big = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    ImageDraw.Draw(big).polygon(
        [(x * w * SS // GRID[0], y * h * SS // GRID[1]) for x, y in POLY], fill=colour)
    return big.resize((w, h), Image.LANCZOS)


def main():
    out_dir = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else DEFAULT_DIR)
    os.makedirs(out_dir, exist_ok=True)

    master = render((GRID[0] * SCALE, GRID[1] * SCALE))
    path = os.path.join(out_dir, OUT_NAME)
    master.save(path)
    print("wrote %s  %dx%d RGBA  %d bytes"
          % (path, master.width, master.height, os.path.getsize(path)))

    # White-on-transparent is invisible in most viewers, so drop a contact sheet next to it.
    sheet = Image.new("RGBA", (master.width * 2 + 48, master.height + 48), (24, 24, 26, 255))
    sheet.alpha_composite(master, (16, 24))
    small = master.resize((6, 12), Image.LANCZOS)
    sheet.alpha_composite(small.resize((60, 120), Image.NEAREST), (master.width + 32, 24))
    preview = os.path.join(out_dir, "charging_preview.png")
    sheet.convert("RGB").save(preview)
    print("wrote %s  (left: master on dark, right: what it becomes at 6x12)" % preview)

    # Verify the saved file really is opaque where the bolt is.
    back = Image.open(path).convert("RGBA")
    cx, cy = back.width // 2, int(back.height * 0.45)
    print("sanity: centre pixel %s, corner alpha %d"
          % (back.getpixel((cx, cy)), back.getpixel((0, 0))[3]))


if __name__ == "__main__":
    main()
