#!/usr/bin/env python3
"""Draws the hidden messages of the Book Pass as PDF417 codes, the kind on a boarding pass.

Writes src/components/PassCodes.h. Needs zxing-cpp 3 and numpy:
    pip install zxing-cpp numpy
    python scripts/gen_pass_codes.py
"""

from pathlib import Path

import numpy as np
import zxingcpp

# Plain letters and signs. The quotes are from books out of copyright, word for word.
MESSAGES = [
    "Encore!",
    "Well read!",
    "Plot twist!",
    "Novel idea",
    "Read on!",
    "One more page?!",
    "To be continued",
    "Hi, bookworm!",
    "Call me Ishmael",
    "Here be dragons",
    "Read. Repeat.",
    "Book hangover?",
    "Sequel, please!",
    "I was once a tree",
    "Tea and a book?",
    "No spoilers!",
    "Just 5 more min",
    "I'm not afraid of storms, for I'm learning how to sail my ship.",  # Little Women
    "To strive, to seek, to find, and not to yield. - Tennyson",
    "I am the master of my fate: I am the captain of my soul. - Henley",
    "I am no bird; and no net ensnares me. - Jane Eyre",
    "All for one, one for all. - The Three Musketeers",
    "The game is afoot. - Sherlock Holmes",
    "Second to the right, and straight on till morning. - Peter Pan",
    "Wait and hope. - The Count of Monte Cristo",
]
# Columns and the most rows: below an upright pass, and along the edge of one lying on its side, turned.
WIDE = (8, 6)
TALL = (4, 12)
MODULES_PER_ROW = 3  # how the library draws a row

OUT = Path(__file__).resolve().parent.parent / "src" / "components" / "PassCodes.h"


def rows_of(message: str, columns: int, most: int) -> list[bytes]:
    # As much error correction as there is room for.
    for level in range(5, 0, -1):
        code = zxingcpp.create_barcode(message, zxingcpp.PDF417, columns=columns, ec_level=str(level))
        image = np.array(zxingcpp.write_barcode_to_image(code, scale=1, add_quiet_zones=False))
        if image.shape == (image.shape[0], 17 * columns + 69) and image.shape[0] <= most * MODULES_PER_ROW:
            break
    assert image.shape[0] <= most * MODULES_PER_ROW, (message, image.shape)
    assert image.shape[1] == 17 * columns + 69, (message, image.shape)
    assert image.shape[0] % MODULES_PER_ROW == 0
    rows = image[::MODULES_PER_ROW]
    assert (np.repeat(rows, MODULES_PER_ROW, axis=0) == image).all()
    return [np.packbits(row < 128).tobytes() for row in rows]


def main() -> None:
    lines = [
        "#pragma once",
        "",
        "// Made by scripts/gen_pass_codes.py. Do not edit.",
        "",
        "#include <cstdint>",
        "",
        "namespace passcodes {",
        "",
        "// One bit a square, the first in the highest bit, rows from the top.",
        "struct Code {",
        "  uint8_t rows;",
        "  const uint8_t* bits;",
        "};",
        "",
    ]
    for name, (columns, most) in (("WIDE", WIDE), ("TALL", TALL)):
        squares = 17 * columns + 69
        table = []
        for number, message in enumerate(MESSAGES):
            rows = rows_of(message, columns, most)
            table.append(f"    {{{len(rows)}, {name}_{number}}},")
            lines.append(f"// {message}")
            lines.append(f"inline constexpr uint8_t {name}_{number}[] = {{")
            lines += ["    " + ", ".join(f"0x{byte:02X}" for byte in row) + "," for row in rows]
            lines.append("};")
        lines += [
            f"inline constexpr int {name}_ROWS = {most};  // at most",
            f"inline constexpr int {name}_SQUARES = {squares};  // in a row",
            f"inline constexpr Code {name}[] = {{",
            *table,
            "};",
            "",
        ]
    lines += ["}  // namespace passcodes", ""]
    OUT.write_text("\n".join(lines), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
