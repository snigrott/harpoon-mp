#!/usr/bin/env python3
"""Make maps/regional/reference.json: towns, sea names, borders, rivers, lakes and built-up areas.

Usage: generate_reference.py FOLDER [OUTPUT]

FOLDER holds these files of Natural Earth 5.1.2 (public domain), from
https://github.com/nvkelso/natural-earth-vector/tree/v5.1.2/geojson :
ne_10m_populated_places_simple, ne_10m_geography_marine_polys, ne_10m_admin_0_boundary_lines_land,
ne_10m_rivers_lake_centerlines, ne_10m_lakes, ne_10m_urban_areas (.geojson).

Coordinates are longitude, latitude, longitude, ... in thousandths of a degree. "zoom" is Natural Earth's
own web map zoom from which a thing is worth showing.
"""
import json
import math
import sys
from pathlib import Path

LINES = {"borders": ("admin_0_boundary_lines_land", 0.002), "rivers": ("rivers_lake_centerlines", 0.003),
         "lakes": ("lakes", 0.003), "towns_area": ("urban_areas", 0.006)}
SMALLEST_AREA = 0.0006  # Square degrees; smaller built-up areas are a dot on the map anyway.


def simplify(points, tolerance):
    """Douglas-Peucker, without recursion."""
    keep = {0, len(points) - 1}
    stack = [(0, len(points) - 1)]
    while stack:
        a, b = stack.pop()
        (ax, ay), (bx, by) = points[a][:2], points[b][:2]
        dx, dy = bx - ax, by - ay
        size = dx * dx + dy * dy
        worst, at = 0.0, None
        for i in range(a + 1, b):
            x, y = points[i][:2]
            t = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / size)) if size else 0.0
            off = math.hypot(x - ax - t * dx, y - ay - t * dy)
            if off > worst:
                worst, at = off, i
        if worst > tolerance:
            keep.add(at)
            stack += [(a, at), (at, b)]
    return [points[i] for i in sorted(keep)]


def parts(geometry):
    kind, c = geometry["type"], geometry["coordinates"]
    if kind == "LineString":
        return [c]
    if kind in ("MultiLineString", "Polygon"):
        return c
    return [ring for polygon in c for ring in polygon]


def area(ring):
    return abs(sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(ring, ring[1:]))) / 2


def packed(points):
    return [round(v * 1000) for p in points for v in p[:2]]


def features(folder, name):
    data = json.loads((folder / f"ne_10m_{name}.geojson").read_text(encoding="utf-8"))
    for feature in data["features"]:
        if feature["geometry"] and feature["geometry"]["coordinates"]:
            yield {k.lower(): v for k, v in feature["properties"].items()}, feature["geometry"]


def main():
    folder = Path(sys.argv[1])
    output = Path(sys.argv[2] if len(sys.argv) > 2 else "maps/regional/reference.json")
    result = {"source": "Natural Earth 5.1.2, public domain", "towns": [], "seas": []}
    for p, g in features(folder, "populated_places_simple"):
        x, y = g["coordinates"][:2]
        result["towns"].append({"name": p["name"], "zoom": round(p["min_zoom"], 1), "people": max(0, int(p["pop_max"])),
                                "at": [round(x * 1000), round(y * 1000)]})
    result["towns"].sort(key=lambda t: -t["people"])
    for p, g in features(folder, "geography_marine_polys"):
        name = p.get("name_en") or p.get("name")
        rings = [packed(simplify(r, 0.02)) for r in parts(g) if area(r) > 0.002]
        if name and rings:
            result["seas"].append({"name": name, "zoom": round(p.get("min_label") or 0, 1), "rings": rings})
    for key, (name, tolerance) in LINES.items():
        out = result[key] = []
        for p, g in features(folder, name):
            zoom = round(p.get("min_zoom") or 0, 1)
            shapes = []
            for line in parts(g):
                if len(line) < 2 or (key == "towns_area" and area(line) < SMALLEST_AREA):
                    continue
                line = simplify(line, tolerance)
                if key in ("lakes", "towns_area") and len(line) < 4:
                    continue
                shapes.append(packed(line))
            if shapes:
                entry = {"zoom": zoom, "lines": shapes}
                if key == "borders" and p["featurecla"] != "International boundary (verify)":
                    entry["disputed"] = True
                out.append(entry)
    output.write_text(json.dumps(result, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
    print({k: len(v) for k, v in result.items() if isinstance(v, list)}, output.stat().st_size)


if __name__ == "__main__":
    main()
