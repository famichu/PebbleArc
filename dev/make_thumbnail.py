"""Build the 25x25 menu icon (the thumbnail the Pebble app shows for a sideloaded face).

The SDK validates this hard: process_sdk_resources.py sets max_menu_icon_dimensions=(25, 25) and
calls bld.fatal() for anything larger, and generate_appinfo.py picks the single media entry marked
"menuIcon" or falls back to DEFAULT_MENU_ICON. So the face's own 260x260 screenshot cannot be used
as-is; it has to be reduced, and cropped to a circle so a round platform still reads as round.

Run:  python dev/make_thumbnail.py [source.png]
"""
from PIL import Image, ImageDraw
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
DEFAULT_SRC = os.path.join(PROJECT, "docs", "light.png")
OUT = os.path.join(PROJECT, "resources", "images", "menu_icon.png")

SIZE = 25          # the SDK's maximum, inclusive
SUPERSAMPLE = 8    # draw the mask big and shrink it, or the circle edges stair badly


def main():
    src = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else DEFAULT_SRC)
    face = Image.open(src).convert("RGBA")

    target = SIZE * SUPERSAMPLE
    face = face.resize((target, target), Image.LANCZOS)

    mask = Image.new("L", (target, target), 0)
    ImageDraw.Draw(mask).ellipse((0, 0, target - 1, target - 1), fill=255)

    icon = Image.new("RGBA", (target, target), (0, 0, 0, 0))
    icon.paste(face, (0, 0), mask)
    icon = icon.resize((SIZE, SIZE), Image.LANCZOS)

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    icon.save(OUT)
    print("wrote %s  %dx%d  (%d bytes)" % (OUT, icon.width, icon.height, os.path.getsize(OUT)))
    if icon.width > SIZE or icon.height > SIZE:
        raise SystemExit("refusing to write an icon the SDK would reject")


if __name__ == "__main__":
    main()
