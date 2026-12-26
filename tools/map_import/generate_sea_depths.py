#!/usr/bin/env python3
"""Build maps/depth/world_depth_bands.bin from NOAA's worldwide ETOPO 2022 60 arc-second surface GeoTIFF.

    python3 tools/map_import/generate_sea_depths.py ETOPO_2022_v1_60s_N90W180_surface.tif

Every arc-minute of the world gets the number of its depth band: 1 is the first of BANDS_M,
0 is inland. The grid is too coarse for fjords and straits and calls many of them land, so
cells up to REACH cells from the sea take the depth of the nearest one that is wet. Which
points are sea is decided by the coastline, not here.

The file, all little-endian: "HMPDEPTH", uint16 version, uint16 number of bands, uint16 upper
edge of each band in metres, uint32 offsets of the pieces (12 for each row of 21600 cells,
and one more for the end), then the pieces as pairs of bytes: band, run length.
shared/game_sea_depth.hpp reads it. Needs numpy and rasterio.
"""
import argparse
import struct
from pathlib import Path

import numpy as np
import rasterio

# Upper edges. They include every depth at which a rule or a map color changes: 10, 18, 36,
# 50, 200, 1000, 2000, 2100, 3000, 5000 and 6000 m.
BANDS_M = (5, 10, 18, 25, 36, 50, 75, 100, 125, 150, 175, 200, 250, 300, 350, 400, 450, 500, 600, 700, 800, 900,
           1000, 1250, 1500, 1750, 2000, 2100, 2250, 2500, 2750, 3000, 3500, 4000, 4500, 5000, 5500, 6000,
           7000, 8000, 9000, 11000)
REACH = 10
WIDTH, HEIGHT, PIECE = 21600, 10800, 1800


def fill_coast(bands):
    """Nearest wet neighbor, one ring of cells at a time."""
    for _ in range(REACH):
        source = bands.copy()
        for down, right in ((0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            moved = np.roll(source, (down, right), (0, 1))
            if down == 1:
                moved[0] = 0
            elif down == -1:
                moved[-1] = 0
            empty = bands == 0
            bands[empty] = moved[empty]
    return bands


def encode(piece):
    ends = np.append(np.flatnonzero(np.diff(piece)) + 1, len(piece))
    out, start = bytearray(), 0
    for end in ends:
        band, left = int(piece[start]), int(end - start)
        while left > 0:
            out += bytes((band, min(left, 255)))
            left -= 255
        start = end
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("input")
    parser.add_argument("--output", default="maps/depth/world_depth_bands.bin")
    args = parser.parse_args()
    with rasterio.open(args.input) as source:
        if (source.width, source.height) != (WIDTH, HEIGHT):
            raise SystemExit("expected the worldwide 60 arc-second grid")
        metres = source.read(1)
    bands = np.where(metres < 0, np.digitize(-metres, BANDS_M, right=True) + 1, 0).astype(np.uint8)
    bands = fill_coast(bands)
    offsets, data = [0], bytearray()
    for row in bands:
        for column in range(0, WIDTH, PIECE):
            data += encode(row[column:column + PIECE])
            offsets.append(len(data))
    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(b"HMPDEPTH" + struct.pack("<HH", 1, len(BANDS_M)) + struct.pack(f"<{len(BANDS_M)}H", *BANDS_M) +
                       struct.pack(f"<{len(offsets)}I", *offsets) + data)
    print(f"{output}: {output.stat().st_size / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
