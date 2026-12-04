"""Generates the app icon (icon.png, 1024x1024): the 8x8 clip grid with the default track colours (one per column, see
ShepherdColours::trackColour in Source/ui/ShepherdModel.h) on the UI background. Around the grid, a black border; the
grid's outer corners are rounded, following the rounded corners of the icon on iPad (the corner pads get the curve).

Usage: python3 make_icon.py  (no dependencies)
"""

import os
import struct
import zlib

SIZE = 1024
BACKGROUND = (0x10, 0x10, 0x10)
TRACK_COLOURS = [
    (0xff, 0x8c, 0x00),  # orange
    (0xff, 0xf1, 0x00),  # yellow
    (0x00, 0xb2, 0x94),  # turquoise
    (0xba, 0xd8, 0x0a),  # lime
    (0xe8, 0x11, 0x23),  # red
    (0xec, 0x00, 0x8c),  # pink
    (0x68, 0x21, 0x7a),  # purple
    (0x00, 0x18, 0x8f),  # blue
]
MARGIN = 0.075  # Of the size, around the grid (the black border)
GAP = 0.018     # Of the size, between pads
RADIUS = 0.18   # Of the pad size
ICON_RADIUS = 0.2237  # Of the size: the rounded corners of iPad icons (the grid's corners follow them, inside the border)


def rounded_rect_coverage(px, py, half, radius):
    """Coverage (0..1) of the pixel centred at (px, py), relative to the pad's centre, by a rounded square."""
    qx = abs(px) - (half - radius)
    qy = abs(py) - (half - radius)
    outside = (max(qx, 0.0) ** 2 + max(qy, 0.0) ** 2) ** 0.5
    distance = outside + min(max(qx, qy), 0.0) - radius  # Signed distance (negative inside)
    return min(1.0, max(0.0, 0.5 - distance))


def main():
    margin, gap = MARGIN * SIZE, GAP * SIZE
    pad = (SIZE - 2 * margin - 7 * gap) / 8
    half, radius = pad / 2, pad * RADIUS
    grid_half = SIZE / 2 - margin
    grid_radius = ICON_RADIUS * SIZE - margin  # Concentric with the icon's corners
    rows = []
    for y in range(SIZE):
        row = bytearray([0])  # Filter type: none
        cy = y + 0.5
        pad_row = int((cy - margin) // (pad + gap))
        for x in range(SIZE):
            cx = x + 0.5
            colour = BACKGROUND
            column = int((cx - margin) // (pad + gap))
            if 0 <= column < 8 and 0 <= pad_row < 8:
                centre_x = margin + column * (pad + gap) + half
                centre_y = margin + pad_row * (pad + gap) + half
                coverage = rounded_rect_coverage(cx - centre_x, cy - centre_y, half, radius)
                coverage *= rounded_rect_coverage(cx - SIZE / 2, cy - SIZE / 2, grid_half, grid_radius)
                if coverage > 0.0:
                    fill = TRACK_COLOURS[column]
                    colour = tuple(round(b + (f - b) * coverage) for b, f in zip(BACKGROUND, fill))
            row.extend(colour)
        rows.append(bytes(row))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 2, 0, 0, 0))  # 8-bit RGB (no alpha, as iOS wants)
    png += chunk(b"IDAT", zlib.compress(b"".join(rows), 9))
    png += chunk(b"IEND", b"")
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "icon.png"), "wb") as f:
        f.write(png)


if __name__ == "__main__":
    main()
