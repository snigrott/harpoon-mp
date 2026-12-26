#!/usr/bin/env python3
"""Build maps/elevation/ from NOAA's worldwide ETOPO 2022 60 arc-second surface GeoTIFF.

    python3 tools/map_import/generate_elevation_tiles.py ETOPO_2022_v1_60s_N90W180_surface.tif

Each pixel holds the number of its height band: 0 is at or below sea level, 1 the first
band of BANDS_M, and so on. LEVEL is added where the ground is nearly level,
and 1 to 3 times SHADE for shaded relief, lit from the northwest. Tiles are 30 degrees square, one pixel to the arc-minute; a
tile without land is left out. world.png covers everything at 4 arc-minutes. The client
gives the bands their colors. Needs numpy and rasterio.
"""
import argparse
import struct
import zlib
from pathlib import Path

import numpy as np
import rasterio

# The client's palettes and the JOG, TPC and ONC chart series all fit these steps; the
# charts' own are in feet, for example 500, 1000, 5000 and 9000.
BANDS_M = (0, 100, 150, 200, 300, 600, 1200, 1500, 1800, 2700, 3600, 5000)
LEVEL = 16
# ONC charts call ground under a 5% slope level. A one-mile grid flattens slopes, so this
# is the height range within one cell each way that gives about the same areas (compared
# by eye with sheet ONC G-10).
LEVEL_RANGE_M = 60
SHADE = 32
SHADE_SLOPES = (0.02, 0.05, 0.10)  # Fall away from the light, as a slope on this grid.
TILE = 1800


def write_png(path, bands):
    """An 8-bit palette PNG. The palette is only for looking at the file by itself."""
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    height, width = bands.shape
    rows = np.hstack([np.zeros((height, 1), np.uint8), bands]).tobytes()
    palette = bytes(v for i in range(4 * SHADE)
                    for v in (i % LEVEL * 17 // (1 + i // SHADE),) * 3)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 3, 0, 0, 0)) +
                     chunk(b"PLTE", palette) + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def classify(metres):
    return np.where(metres > 0, np.digitize(metres, BANDS_M), 0).astype(np.uint8)


def around(values, combine):
    """Combine each cell with its eight neighbors. Columns wrap round the world."""
    for axis in (0, 1):
        before, after = np.roll(values, 1, axis), np.roll(values, -1, axis)
        if axis == 0:
            before[0], after[-1] = values[0], values[-1]
        values = combine(combine(values, before), after)
    return values


def ground(metres):
    """LEVEL and SHADE for every cell. The sea counts as height 0."""
    height = np.maximum(metres, 0)
    flat = around(height, np.maximum) - around(height, np.minimum) < LEVEL_RANGE_M
    flat = around(flat.astype(np.int8), np.add) >= 5  # No stray cells.
    latitude = np.radians(90 - (np.arange(height.shape[0]) + 0.5) / 60)
    south = np.gradient(height, axis=0) / 1852.0
    east = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) / (2 * 1852.0 * np.maximum(np.cos(latitude), 0.05))[:, None]
    shade = np.digitize(-(south + east) / np.sqrt(2), SHADE_SLOPES)
    return np.where(flat, LEVEL, shade * SHADE).astype(np.uint8)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("input")
    parser.add_argument("--output", default="maps/elevation")
    args = parser.parse_args()
    with rasterio.open(args.input) as source:
        if (source.width, source.height) != (21600, 10800):
            raise SystemExit("expected the worldwide 60 arc-second grid")
        metres = source.read(1)
    detail = ground(metres)
    output = Path(args.output)
    output.mkdir(parents=True, exist_ok=True)
    tiles = 0
    for row in range(0, 10800, TILE):
        for column in range(0, 21600, TILE):
            part = np.s_[row:row + TILE, column:column + TILE]
            bands = classify(metres[part])
            if bands.any():
                bands += np.where(bands > 0, detail[part], 0).astype(np.uint8)
                write_png(output / f"r{row // TILE}c{column // TILE:02}.png", bands)
                tiles += 1
    metres = metres.reshape(2700, 4, 5400, 4).mean(axis=(1, 3))
    world = classify(metres)
    flat = (detail == LEVEL).reshape(2700, 4, 5400, 4).mean(axis=(1, 3)) > 0.5
    world[(world > 0) & flat] += LEVEL
    write_png(output / "world.png", world)
    print(tiles, "tiles")


if __name__ == "__main__":
    main()
