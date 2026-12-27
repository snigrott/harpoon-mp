#!/usr/bin/env python3
"""Build maps/height/world_land_heights.bin from NOAA's worldwide ETOPO 2022 60 arc-second surface GeoTIFF.

    python3 tools/map_import/generate_land_heights.py ETOPO_2022_v1_60s_N90W180_surface.tif

Every arc-minute of the world gets the number of its height band: 1 is the first of BANDS_M,
0 is at or below sea level. The file has the layout of the sea depths, described in
generate_sea_depths.py, but begins with "HMPLANDH". shared/game_land_height.hpp reads it.
The grid holds the mean height of each cell, so single peaks are higher. Needs numpy and rasterio.
"""
import argparse
import struct
from pathlib import Path

import numpy as np
import rasterio

from generate_sea_depths import HEIGHT, PIECE, WIDTH, encode

BANDS_M = (50, 100, 150, 200, 300, 400, 500, 600, 800, 1000, 1250, 1500, 1750, 2000, 2500, 3000, 3500, 4000, 4500,
           5000, 6000, 9000)  # Upper edges.


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("input")
    parser.add_argument("--output", default="maps/height/world_land_heights.bin")
    args = parser.parse_args()
    with rasterio.open(args.input) as source:
        if (source.width, source.height) != (WIDTH, HEIGHT):
            raise SystemExit("expected the worldwide 60 arc-second grid")
        metres = source.read(1)
    bands = np.where(metres > 0, np.digitize(metres, BANDS_M, right=True) + 1, 0).astype(np.uint8)
    offsets, data = [0], bytearray()
    for row in bands:
        for column in range(0, WIDTH, PIECE):
            data += encode(row[column:column + PIECE])
            offsets.append(len(data))
    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(b"HMPLANDH" + struct.pack("<HH", 1, len(BANDS_M)) + struct.pack(f"<{len(BANDS_M)}H", *BANDS_M) +
                       struct.pack(f"<{len(offsets)}I", *offsets) + data)
    print(f"{output}: {output.stat().st_size / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
