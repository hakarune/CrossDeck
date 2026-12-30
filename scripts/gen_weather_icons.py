#!/usr/bin/env python3
"""Draw the Weather widget's pictures into src/images/WeatherIcons.h.

They are drawn here from circles and lines, for this project. Needs Pillow:
    python scripts/gen_weather_icons.py [preview.png]
"""

import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw

NAMES = ["Sun", "CloudSun", "Cloud", "Fog", "Drizzle", "Rain", "Snow", "Thunder"]
OVER = 8  # drawn this many times larger, then made smaller


class Pen:
    """Draws on a square of 96 x 96 units."""

    def __init__(self, side, width):
        self.scale = side * OVER / 96
        self.width = width
        self.image = Image.new("L", (side * OVER, side * OVER), 255)
        self.draw = ImageDraw.Draw(self.image)

    def disc(self, x, y, r, ink=0):
        s = self.scale
        self.draw.ellipse([(x - r) * s, (y - r) * s, (x + r) * s, (y + r) * s], fill=ink)

    def line(self, *points):
        s = self.scale
        self.draw.line([(x * s, y * s) for x, y in points], fill=0, width=round(self.width * s), joint="curve")
        for x, y in points:
            self.disc(x, y, self.width / 2)

    def sun(self, x, y, r, rays=range(8)):
        for i in rays:
            a = math.pi * i / 4
            near, far = r + self.width * 1.6, r + self.width * 1.6 + r * 0.55
            self.line((x + near * math.cos(a), y + near * math.sin(a)), (x + far * math.cos(a), y + far * math.sin(a)))
        self.disc(x, y, r + self.width / 2)
        self.disc(x, y, r - self.width / 2, 255)

    def cloud(self, dx=0, dy=0):
        """72 wide, its flat foot at 66 + dy."""
        s, w = self.scale, self.width / 2
        parts = [(28, 50, 16), (48, 38, 21), (69, 51, 15)]
        for grow, ink in ((w, 0), (-w, 255)):
            for x, y, r in parts:
                self.disc(x + dx, y + dy, r + grow, ink)
            self.draw.rectangle([(28 + dx) * s, (46 + dy) * s, (69 + dx) * s, (66 + grow + dy) * s], fill=ink)


def picture(name, side, width):
    pen = Pen(side, width)
    if name == "Sun":
        pen.sun(48, 48, 19)
    elif name == "CloudSun":
        pen.sun(62, 34, 14, rays=(5, 6, 7, 0, 1))
        pen.cloud(-6, 14)
    elif name == "Cloud":
        pen.cloud(0, 6)
    elif name == "Fog":
        pen.cloud(0, -10)
        pen.line((16, 72), (80, 72))
        pen.line((26, 87), (70, 87))
    else:
        pen.cloud(0, -10)
        if name == "Drizzle":
            for x, y in ((30, 71), (48, 71), (66, 71), (39, 85), (57, 85)):
                pen.line((x + 1, y - 2), (x - 1, y + 2))
        elif name == "Rain":
            for x in (32, 50, 68):
                pen.line((x + 3, 69), (x - 5, 88))
        elif name == "Snow":
            for x, y in ((28, 73), (49, 80), (70, 73)):
                for a in (90, 210, 330):
                    c, d = 7 * math.cos(math.radians(a)), 7 * math.sin(math.radians(a))
                    pen.line((x - c, y - d), (x + c, y + d))
        elif name == "Thunder":
            pen.line((54, 62), (42, 76), (56, 76), (44, 91))
    return pen.image.resize((side, side), Image.BOX).point(lambda v: 0 if v < 128 else 255).convert("1", dither=Image.NONE)


def array(name, images):
    lines = [f"constexpr uint8_t {name}[{len(images)}][{len(images[0].tobytes())}] = {{"]
    for image in images:
        ink = [b ^ 0xFF for b in image.tobytes()]
        lines.append("    {")
        lines += ["        " + ", ".join(f"0x{b:02X}" for b in ink[i:i + 20]) + "," for i in range(0, len(ink), 20)]
        lines.append("    },")
    return "\n".join(lines + ["};"])


def main():
    large = [picture(name, 96, 5.5) for name in NAMES]
    small = [picture(name, 32, 7.5) for name in NAMES]
    out = Path(__file__).resolve().parent.parent / "src" / "images" / "WeatherIcons.h"
    out.write_text(
        "#pragma once\n\n#include <cstdint>\n\n"
        "// Drawn by scripts/gen_weather_icons.py. A set bit is ink.\n"
        f"// In this order: {', '.join(NAMES)}.\n"
        "constexpr int WEATHER_ICON_LARGE = 96;\nconstexpr int WEATHER_ICON_SMALL = 32;\n"
        + array("WEATHER_ICONS_LARGE", large) + "\n" + array("WEATHER_ICONS_SMALL", small) + "\n",
        encoding="utf-8", newline="\n")
    if len(sys.argv) > 1:
        sheet = Image.new("1", (len(NAMES) * 110, 150), 1)
        for i, pair in enumerate(zip(large, small)):
            sheet.paste(pair[0], (i * 110 + 7, 5))
            sheet.paste(pair[1], (i * 110 + 39, 110))
        sheet.save(sys.argv[1])


if __name__ == "__main__":
    main()
