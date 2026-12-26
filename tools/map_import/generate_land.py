#!/usr/bin/env python3
"""Build maps/regional/ne_10m_land.geojson from Natural Earth's 1:10m shapefiles.

    python3 tools/map_import/generate_land.py --output maps/regional/ne_10m_land.geojson \
        ne_10m_land.shp

Standard library only. Coordinates are kept to 4 decimals, about 11 m.
"""
import argparse
import json
import struct


def rings(path):
    """Yield, for each record, its rings. Outer rings run clockwise, holes the other way."""
    data = open(path, "rb").read()
    at = 100
    while at < len(data):
        length = struct.unpack_from(">i", data, at + 4)[0] * 2
        at += 8
        kind = struct.unpack_from("<i", data, at)[0]
        if kind == 5:
            parts, points = struct.unpack_from("<2i", data, at + 36)
            starts = struct.unpack_from(f"<{parts}i", data, at + 44) + (points,)
            xy = struct.unpack_from(f"<{2 * points}d", data, at + 44 + 4 * parts)
            yield [[(xy[2 * i], xy[2 * i + 1]) for i in range(a, b)] for a, b in zip(starts, starts[1:])]
        elif kind != 0:
            raise SystemExit(f"{path}: shape type {kind} is not a polygon")
        at += length


def doubled_area(ring):
    return sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(ring, ring[1:]))


def contains(ring, x, y):
    inside = False
    for (x1, y1), (x2, y2) in zip(ring, ring[1:]):
        if (y1 > y) != (y2 > y) and x < x1 + (y - y1) * (x2 - x1) / (y2 - y1):
            inside = not inside
    return inside


def polygons(record):
    outer = sorted((r for r in record if doubled_area(r) < 0), key=lambda r: abs(doubled_area(r)))
    found = [[r] for r in outer]
    for hole in (r for r in record if doubled_area(r) > 0):
        for polygon in found:  # The smallest that holds it.
            if contains(polygon[0], *hole[0]):
                polygon.append(hole)
                break
        else:
            raise SystemExit("a hole lies outside every polygon")
    return found


def rounded(ring):
    result = []
    for x, y in ring:
        point = [round(x, 4) + 0.0, round(y, 4) + 0.0]
        if not result or point != result[-1]:
            result.append(point)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("shapefiles", nargs="+")
    parser.add_argument("--output", required=True)
    args = parser.parse_args()
    lines = []
    for path in args.shapefiles:
        for record in rings(path):
            for polygon in polygons(record):
                shape = [r for r in map(rounded, polygon) if len(r) >= 4]
                if shape:
                    lines.append(json.dumps({"type": "Feature", "properties": {}, "geometry":
                        {"type": "Polygon", "coordinates": shape}}, separators=(",", ":")))
    with open(args.output, "w", encoding="utf-8", newline="\n") as out:
        out.write('{"type":"FeatureCollection","name":"ne_10m_land","features":[\n' + ",\n".join(lines) + "\n]}\n")
    print(len(lines), "polygons")


if __name__ == "__main__":
    main()
