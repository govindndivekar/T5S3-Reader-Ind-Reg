#!/usr/bin/env python3
"""Draws the chess pieces and the menu icons of the games.

Writes src/components/icons/chesspieces.h and src/components/icons/games.h. Run it again only to change the pictures:
    python3 scripts/build_game_icons.py [DejaVuSans.ttf]

The chess pieces come from the DejaVu Sans font, whose licence allows this (https://dejavu-fonts.github.io/License.html).
Needs Pillow.
"""

import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ICONS = Path(__file__).resolve().parent.parent / "src" / "components" / "icons"
FONT = sys.argv[1] if len(sys.argv) > 1 else "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
PIECE = 56
SCALE = 8
BLACK_GLYPHS = {"Pawn": "\u265f", "Knight": "\u265e", "Bishop": "\u265d", "Rook": "\u265c", "Queen": "\u265b", "King": "\u265a"}


def pack(image):
    """One bit for each pixel, row by row, 1 where the image is white."""
    image = image.convert("1")
    return image.tobytes()


def c_array(name, data):
    rows = [", ".join(f"0x{byte:02X}" for byte in data[i : i + 19]) for i in range(0, len(data), 19)]
    return f"static const uint8_t {name}[] = {{\n    " + ",\n    ".join(rows) + "};\n"


def draw_glyph(glyph):
    """The glyph in white on black, on its base line, so that all pieces stand at the same height."""
    font = ImageFont.truetype(FONT, 58)
    image = Image.new("L", (PIECE, PIECE), 0)
    box = font.getbbox(glyph, anchor="ls")
    ImageDraw.Draw(image).text((PIECE / 2 - (box[0] + box[2]) / 2, 50), glyph, fill=255, font=font, anchor="ls")
    return image.point(lambda value: 255 if value >= 120 else 0)


def silhouette(ink):
    """The glyph with everything inside its outline."""
    outside = ink.copy()
    ImageDraw.floodfill(outside, (0, 0), 128)
    return outside.point(lambda value: 0 if value == 128 else 255)


def grow(image, size):
    return image.filter(ImageFilter.MaxFilter(size))


def build_pieces():
    parts = [
        "#pragma once\n#include <cstdint>\n\n"
        "// Made by scripts/build_game_icons.py from the DejaVu Sans font. Not rotated: rows from the top, 1 is set.\n"
        "// Every piece has the pixels to draw black, and those to clear before that, so that it stands out on any\n"
        "// square.\n"
        f"constexpr int CHESS_PIECE_SIZE = {PIECE};\n"
    ]
    names = list(BLACK_GLYPHS)
    for color in ("White", "Black"):
        for name in names:
            solid = draw_glyph(BLACK_GLYPHS[name])
            shape = silhouette(solid)
            if color == "White":
                # An outline around the shape; the light lines of the solid piece become dark ones.
                inner = shape.filter(ImageFilter.MinFilter(5))
                ink = ImageChops.subtract(shape, inner)
                details = ImageChops.subtract(shape, solid)
                ink = ImageChops.lighter(ink, details)
            else:
                ink = solid
            parts.append(c_array(f"{color}{name}Ink", pack(ink)))
            parts.append(c_array(f"{color}{name}Clear", pack(grow(shape, 5))))
    for color in ("White", "Black"):
        rows = ",\n    ".join(f"{{{color}{name}Clear, {color}{name}Ink}}" for name in names)
        parts.append(
            "// In the order of ChessPiece, without None.\n"
            f"static const uint8_t* const {color}ChessPieces[6][2] = {{\n    {rows}}};\n"
        )
    (ICONS / "chesspieces.h").write_text("\n".join(parts))


def draw_die(draw, unit):
    draw.rounded_rectangle((3 * unit, 3 * unit, 29 * unit, 29 * unit), 5 * unit, outline=0, width=int(2 * unit))
    for x, y in ((10, 10), (22, 10), (16, 16), (10, 22), (22, 22)):
        draw.ellipse([(x - 2.4) * unit, (y - 2.4) * unit, (x + 2.4) * unit, (y + 2.4) * unit], fill=0)


def draw_knight(draw, unit):
    font = ImageFont.truetype(FONT, int(34 * unit))
    box = font.getbbox(BLACK_GLYPHS["Knight"], anchor="ls")
    x = 16 * unit - (box[0] + box[2]) / 2
    y = 16 * unit - (box[1] + box[3]) / 2
    draw.text((x, y), BLACK_GLYPHS["Knight"], fill=0, font=font, anchor="ls")


def draw_ladder(draw, unit):
    """A ladder, and a snake next to it."""
    width = int(2 * unit)
    for x in (4, 13):
        draw.line((x * unit, 3 * unit, x * unit, 29 * unit), fill=0, width=width)
    for y in (7, 13, 19, 25):
        draw.line((4 * unit, y * unit, 13 * unit, y * unit), fill=0, width=width)
    import math

    points = [(23 + 4 * math.sin((y - 5) / 22 * 2 * math.pi), y) for y in [5 + i * 0.1 for i in range(231)]]
    for x, y in points:
        radius = 1.6 if y < 24 else 1.6 - (y - 24) * 0.25
        draw.ellipse([(x - radius) * unit, (y - radius) * unit, (x + radius) * unit, (y + radius) * unit], fill=0)
    draw.ellipse([19.6 * unit, 2 * unit, 26.4 * unit, 8 * unit], fill=0)
    draw.ellipse([22 * unit, 4 * unit, 24 * unit, 6 * unit], fill=255)


def build_icons():
    parts = ["#pragma once\n#include <cstdint>\n\n// Made by scripts/build_game_icons.py.\n"]
    for size in (32, 64):
        parts.append(f"// size: {size}x{size}\n")
        for name, draw_icon in (("Games", draw_die), ("Chess", draw_knight), ("Snakes", draw_ladder)):
            image = Image.new("L", (size * SCALE, size * SCALE), 255)
            draw_icon(ImageDraw.Draw(image), size * SCALE / 32)
            image = image.resize((size, size), Image.LANCZOS).point(lambda value: 255 if value >= 128 else 0)
            # drawIcon() expects the picture turned to the left.
            parts.append(c_array(f"{name}{size if size > 32 else ''}Icon", pack(image.rotate(90))))
    (ICONS / "games.h").write_text("\n".join(parts))


build_pieces()
build_icons()
