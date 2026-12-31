#!/usr/bin/env python3
"""Draws the hidden messages of the Book Pass as PDF417 codes, the kind on a boarding pass.

Writes src/components/PassCodes.h. Needs zxing-cpp 3 and numpy:
    pip install zxing-cpp numpy
    python scripts/gen_pass_codes.py
"""

from pathlib import Path

import numpy as np
import zxingcpp

# Plain letters and signs. The words are those of the books, but for the 42; some are shortened.
MESSAGES = [
    "Not all those who wander are lost. - Tolkien",
    "Call me Ishmael. - Moby-Dick",
    "It was the best of times, it was the worst of times. - Dickens",
    "There is no place like home. - The Wizard of Oz",
    "We're all mad here. - The Cheshire Cat",
    "Tomorrow is a new day with no mistakes in it yet. - Anne Shirley",
    "Once more unto the breach, dear friends, once more. - Henry V",
    "We are such stuff as dreams are made on. - The Tempest",
    "Be not afraid of greatness. - Twelfth Night",
    "Though she be but little, she is fierce. - Shakespeare",
    "To thine own self be true. - Hamlet",
    "Simply messing about in boats. - The Wind in the Willows",
    'Quoth the raven "Nevermore." - Poe',
    "The children of the night. What music they make! - Dracula",
    "I can resist everything except temptation. - Oscar Wilde",
    "So we beat on, boats against the current. - The Great Gatsby",
    "The only way out of the labyrinth of suffering is to forgive. - John Green",
    "I'm not afraid of storms, for I'm learning how to sail my ship.",  # Little Women
    "To strive, to seek, to find, and not to yield. - Tennyson",
    "I am the master of my fate: I am the captain of my soul. - Henley",
    "I am no bird; and no net ensnares me. - Jane Eyre",
    "All for one, one for all. - The Three Musketeers",
    "The game is afoot. - Sherlock Holmes",
    "Second to the right, and straight on till morning. - Peter Pan",
    "All human wisdom is summed up in these two words: 'Wait and hope.' - Dumas",
    "Memories warm you up from the inside. But they also tear you apart. - Murakami",
    "Why, sometimes I've believed as many as six impossible things before breakfast.",
    "It was a pleasure to burn. - Fahrenheit 451",
    "Cry 'Havoc,' and let slip the dogs of war. - Julius Caesar",
    "The answer to the ultimate question of life, the universe and everything is 42.",
    "There is always something left to love. - Lorraine Hansberry",
    "It is our choices, Harry, that show what we truly are. - Dumbledore",
    "The longer I live, the more uninformed I feel. - Isabel Allende",
    "There is no greater agony than bearing an untold story inside you. - Maya Angelou",
    "The world may be mean, but people don't have to be, not if they refuse.",
    "Though sympathy can't alter facts, it can help to make them more bearable.",
    "I have been bent and broken, but - I hope - into a better shape. - Dickens",
    "I have a theory that selflessness and bravery aren't all that different. - Roth",
    "Anything worth dying for is certainly worth living for. - Catch-22",
    "If you have the guts to be yourself, other people'll pay your price. - Updike",
    "We are all in the gutter, but some of us are looking at the stars. - Oscar Wilde",
    "Beware, for I am fearless and therefore powerful. - Frankenstein",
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
