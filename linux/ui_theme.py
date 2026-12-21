#!/usr/bin/env python3
"""Install the extra assets of the MiniTela window layout (Linux extension).

Writes, into <data>/minitela-images/:
  theme.css             GTK stylesheet (sizes as {{n}} design pixels, scaled at runtime)
  ui-theme/icons/*.png  icons the vendor package does not have, in its style
                        (40x40 black glyph on transparent, like resources/icons/*.png)

The device screen (240x240) is not affected. Run with --remove to go back to the
vendor look.
"""
import argparse
import os
from pathlib import Path
import shutil

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent
DATA = Path(os.environ.get("XDG_DATA_HOME", Path.home() / ".local/share")) / "minitela-images"
SIZE, SUPER = 40, 8                       # drawn 8x larger, then reduced: smooth edges


def video_icon(path):
    s = SIZE * SUPER
    image = Image.new("LA", (s, s), (0, 0))
    draw = ImageDraw.Draw(image)
    w = s * 0.07
    # clapperboard-like frame with a play triangle, same weight as the vendor glyphs
    draw.rounded_rectangle((s * .08, s * .22, s * .92, s * .82), radius=s * .12, outline=(0, 255), width=round(w))
    for i in range(4):
        x = s * (.16 + i * .2)
        draw.polygon([(x, s * .22), (x + s * .1, s * .22), (x + s * .04, s * .1), (x - s * .06, s * .1)], fill=(0, 255))
    draw.polygon([(s * .42, s * .38), (s * .42, s * .66), (s * .66, s * .52)], fill=(0, 255))
    image.resize((SIZE, SIZE), Image.LANCZOS).save(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--output", type=Path, default=DATA, help="pasta minitela-images")
    parser.add_argument("--remove", action="store_true", help="remove o visual novo")
    args = parser.parse_args()
    theme, icons = args.output / "theme.css", args.output / "ui-theme"
    if args.remove:
        theme.unlink(missing_ok=True)
        shutil.rmtree(icons, ignore_errors=True)
        return
    (icons / "icons").mkdir(parents=True, exist_ok=True)
    video_icon(icons / "icons/video.png")
    if (ROOT / "theme.css").resolve() != theme.resolve():
        shutil.copyfile(ROOT / "theme.css", theme)


if __name__ == "__main__":
    main()
