#!/usr/bin/env python3
"""Make maps/regional/sea_use.json: shipping lanes, traffic lanes, ports and military areas (GR-095).

Usage: generate_sea_use.py FOLDER [OUTPUT]          needs shapely (pip install shapely)

FOLDER holds these files. All may be used freely with a credit, which goes into the output:
  Shipping_Lanes_v1.geojson    world lanes, P. Benden after a CIA map, CC BY 4.0
                               https://github.com/newzealandpaul/Shipping-Lanes/tree/main/data
  norway_routes.gml            recommended routes off Norway, Kystverket, NLOD 2.0
  norway_lanes.gml             traffic separation off Norway, the same
                               https://services.kystverket.no/wfs.ashx?service=WFS&version=1.1.0&request=GetFeature
                               &srsName=EPSG:4326&typeName=layer_702 (routes) and layer_706 (lanes)
  shippinglanes.shp and .dbf   lanes and fairways of the United States, NOAA, public domain
                               https://encdirect.noaa.gov/theme_layers/data/shipping_lanes/shippinglanes.zip
  norway_ranges.gml            firing and exercise ranges at sea, Forsvarsbygg, NLOD
                               https://kartkatalog.geonorge.no/metadata/b7f89a26-75af-4ab8-9c78-8b232cfb4e5c (GML, EUREF89 geographic)
  emodnet_militaryareas.json   military areas of 16 countries, EMODnet Human Activities, CC BY 4.0
                               https://ows.emodnet-humanactivities.eu/wfs?SERVICE=WFS&VERSION=1.1.0&request=GetFeature
                               &typeName=emodnet:militaryareaspoly&outputFormat=application/json&srsName=EPSG:4326
  noaa_danger_zones.json       danger zones and restricted areas (33 CFR 334), NOAA, public domain
                               https://coast.noaa.gov/arcgis/rest/services/Hosted/DangerZonesRestrictedAreas/FeatureServer/0
                               /query?where=1=1&outFields=*&outSR=4326&f=geojson
  faa_warning_areas.json       Warning Areas over the sea, FAA, public domain
                               https://services6.arcgis.com/ssFJjBXIUyZDrSYZ/arcgis/rest/services/Special_Use_Airspace
                               /FeatureServer/0/query?where=TYPE_CODE='W'&outFields=*&outSR=4326&f=geojson
  nga/DailyMem*.txt            warnings in force, NGA Maritime Safety Information, public domain; five files, linked from
                               https://msi.nga.mil (while that is being repaired: /apology_objects/DailyMemIV.txt, XII, LAN, PAC, ARC)
  ne_10m_ports.geojson         ports, Natural Earth 5.1.2, public domain

Coordinates in the output are longitude, latitude, longitude, ... in thousandths of a degree.
"""
import heapq
import json
import math
import re
import struct
import sys
from collections import defaultdict
from pathlib import Path

from shapely import make_valid
from shapely.geometry import LineString, Point, Polygon, shape
from shapely.ops import unary_union
from shapely.strtree import STRtree

SOURCES = [
    "Shipping lanes: P. Benden (2022), Global Shipping Lanes, doi.org/10.5281/zenodo.6361763, after a map of the CIA, CC BY 4.0, changed",
    "Routes and lanes off Norway: Kystverket, NLOD 2.0", "Lanes of the United States: NOAA, public domain",
    "Ranges off Norway: Forsvarsbygg, NLOD", "Military areas in Europe: EMODnet Human Activities, CC BY 4.0, simplified",
    "Danger zones and Warning Areas of the United States: NOAA and FAA, public domain", "Areas closed by a warning: NGA Maritime Safety Information, public domain, those in force on 29 December 2026", "Ports: Natural Earth, public domain"]
# Our own estimate of where ships sail between the official routes off Norway and the lanes of the world,
# and in waters where the source has no lanes.
LINKS = [("Utsira to the North Sea", [(4.147, 59.04), (4.0, 57.0), (3.9, 55.0), (4.66, 53.73)]),
         ("Halten to Traena", [(5.55, 64.25), (6.95, 65.75)]),
         ("Utsira to Lindesnes", [(4.147, 59.04), (4.6, 58.6), (5.35, 58.32)]),
         ("Lindesnes to the Skagerrak", [(9.62, 58.45), (10.2, 58.2), (10.62, 58.02)]),
         ("Vardo to Murmansk", [(31.5, 70.8), (33.3, 69.9), (33.9, 69.45)]),
         ("Persian Gulf", [(56.55, 26.45), (56.2, 26.42), (55.3, 25.95), (53.6, 25.75), (52.2, 26.7), (50.9, 28.1), (49.6, 29.2)]),
         ("Black Sea to Novorossiysk", [(29.25, 41.35), (33.0, 42.9), (37.6, 44.45)]),
         ("Black Sea to Odesa", [(29.25, 41.35), (30.3, 44.0), (30.95, 46.2)])]
CLEAR = 0.05   # Degrees a lane keeps from land when it is led around it.
STEP = 0.1     # Degrees of the grid it is led around on.


def gml_points(text):
    v = [float(x) for x in text.split()]
    return [(v[i + 1], v[i]) for i in range(0, len(v), 2)]


def gml_features(path, kind):
    text = path.read_text(encoding="utf-8")
    for m in re.finditer(rf"<(\w+:{kind}) gml:id.*?</\1>", text, re.S):
        yield m[0]


def tag(text, name):
    m = re.search(rf":{name}>([^<]*)<", text)
    return m[1].strip() if m else ""


def shapefile(stem):
    data, table = stem.with_suffix(".shp").read_bytes(), stem.with_suffix(".dbf").read_bytes()
    count, head, size = struct.unpack("<IHH", table[4:12])
    fields, at = [], 32
    while table[at] != 13:
        fields.append((table[at:at + 11].split(b"\0")[0].decode(), table[at + 16]))
        at += 32
    at = 100
    for row in range(count):
        length = struct.unpack(">i", data[at + 4:at + 8])[0] * 2
        body, place, values = data[at + 8:at + 8 + length], head + row * size + 1, {}
        at += 8 + length
        for name, width in fields:
            values[name] = table[place:place + width].decode("latin1").strip()
            place += width
        if struct.unpack("<i", body[:4])[0] % 10 not in (3, 5):
            continue
        parts, points = struct.unpack("<ii", body[36:44])
        starts = list(struct.unpack(f"<{parts}i", body[44:44 + 4 * parts])) + [points]
        xy = struct.unpack(f"<{2 * points}d", body[44 + 4 * parts:44 + 4 * parts + 16 * points])
        yield values, [[(xy[2 * i], xy[2 * i + 1]) for i in range(a, b)] for a, b in zip(starts, starts[1:])]


def packed(points):
    return [round(v * 1000) for p in points for v in p[:2]]


class Land:
    def __init__(self, path):
        self.shapes = [make_valid(shape(f["geometry"])) for f in json.loads(path.read_text(encoding="utf-8"))["features"]]
        self.tree = STRtree(self.shapes)

    def crossed(self, a, b, room=0.0):
        line = LineString([a, b]) if a != b else Point(a)
        line = line.buffer(room) if room else line
        return len(self.tree.query(line, predicate="intersects")) > 0

    def around(self, a, b):
        """A way by sea from a to b on a grid, pulled tight. Nothing if there is none nearby."""
        west, south = min(a[0], b[0]) - 4, max(-70, min(a[1], b[1]) - 4)
        nx, ny = int((max(a[0], b[0]) + 4 - west) / STEP), int((min(82, max(a[1], b[1]) + 4) - south) / STEP)
        at = lambda c: (west + c[0] * STEP, south + c[1] * STEP)
        cell = lambda p: (round((p[0] - west) / STEP), round((p[1] - south) / STEP))
        shut, start, goal, narrow = {}, cell(a), cell(b), math.cos(math.radians((a[1] + b[1]) / 2))

        def closed(c):
            if c not in shut:
                shut[c] = not (0 <= c[0] < nx and 0 <= c[1] < ny) or self.crossed(at(c), at(c), 0.07)
            return shut[c]
        far = lambda c, d: math.hypot((c[0] - d[0]) * narrow, c[1] - d[1])
        shut[start] = shut[goal] = False
        best, before, heap = {start: 0.0}, {}, [(far(start, goal), start)]
        while heap:
            _, c = heapq.heappop(heap)
            if c == goal:
                way = [c]
                while c in before:
                    c = before[c]
                    way.append(c)
                way = [a] + [at(c) for c in reversed(way[1:-1])] + [b]
                tight, i = [way[0]], 0
                while i < len(way) - 1:
                    j = len(way) - 1
                    while j > i + 1 and self.crossed(way[i], way[j], CLEAR):
                        j -= 1
                    tight.append(way[j])
                    i = j
                return tight
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    d = (c[0] + dx, c[1] + dy)
                    if d == c or closed(d):
                        continue
                    cost = best[c] + far(c, d)
                    if cost < best.get(d, 1e9):
                        best[d], before[d] = cost, c
                        heapq.heappush(heap, (cost + far(d, goal), d))
        return None


def length(points):
    return sum(math.hypot((b[0] - a[0]) * math.cos(math.radians(a[1])), b[1] - a[1]) for a, b in zip(points, points[1:]))


def at_sea(line, land):
    """The lane without the land it crosses: led around it, or cut in two where there is only a canal."""
    line = [tuple(p[:2]) for p in line]
    line = [p for i, p in enumerate(line) if not i or p != line[i - 1]]
    while line and land.crossed(line[0], line[0], 0.02):
        line.pop(0)
    while line and land.crossed(line[-1], line[-1], 0.02):
        line.pop()
    pieces, now, i = [], line[:1], 0
    while i < len(line) - 1:
        j = i + 1
        while j < len(line) and land.crossed(line[j], line[j], 0.02):
            j += 1
        if j >= len(line):
            break
        if j == i + 1 and not land.crossed(line[i], line[j]):
            now.append(line[j])
        else:
            straight, way = length(line[i:j + 1]), land.around(line[i], line[j])
            if way and length(way) < 1.6 * straight + 1.5:
                now += way[1:]
            else:
                pieces.append(now)
                now = [line[j]]
        i = j
    return [p for p in pieces + [now] if len(p) > 1]


def rings(geometry, tolerance, smallest):
    """Outer rings and holes of whatever is left after making it simple."""
    whole = make_valid(geometry).simplify(tolerance)
    for part in getattr(whole, "geoms", [whole]):
        if isinstance(part, Polygon) and part.area > smallest:
            yield [packed(r.coords) for r in [part.exterior, *part.interiors] if Polygon(r).area > smallest]


def military(folder):
    """(name, country, kind, shapes). "closed": no civilians. "exercise": watched, but ships pass through."""
    closed, exercise = defaultdict(list), defaultdict(list)
    for f in gml_features(folder / "norway_ranges.gml", "SkytefeltSjø"):
        name = tag(f, "skytefeltNavn")
        for hull in re.findall(r"<gml:exterior>.*?<gml:posList[^>]*>([^<]*)", f, re.S):
            closed[name, "Norway"].append(Polygon(gml_points(hull)))
    kinds = {"National Defence Area": "defence area", "Firing Area": "firing area", "Air Force Exercise": "air exercise area",
             "Underwater Exercise": "submarine exercise area", "Mine Hunting Exercise": "mine exercise area", "Surface Exercise": "naval exercise area"}
    for f in json.loads((folder / "emodnet_militaryareas.json").read_text(encoding="utf-8"))["features"]:
        p = f["properties"]
        if not f["geometry"] or p["status"] == "Deactivated":
            continue
        # France divides all its waters into numbered squares; that closes nothing.
        into = exercise if p["country"] == "France" else closed
        into[f"{p['country']} {kinds[p['type_1']] if p['country'] != 'France' else 'exercise area'}", p["country"]].append(shape(f["geometry"]))
    for f in json.loads((folder / "noaa_danger_zones.json").read_text(encoding="utf-8"))["features"]:
        p = f["properties"]
        name = re.split(r"\s+-\s+|;", p["boundaryname"] or p["boundarytype"])[0].strip()
        closed[name[:60], "United States"].append(shape(f["geometry"]))
    for f in json.loads((folder / "faa_warning_areas.json").read_text(encoding="utf-8"))["features"]:
        p = f["properties"]
        if int(p["LOWER_VAL"] or 0) > 1000 or p["LOWER_UOM"] == "FL":
            continue  # Only the air high above.
        exercise[re.match(r"W-\d+", p["NAME"])[0], "United States"].append(shape(f["geometry"]))
    for kind, areas in (("closed", closed), ("exercise", exercise)):
        for (name, country), shapes in sorted(areas.items()):
            joined = unary_union([make_valid(s).buffer(0.002, join_style="mitre") for s in shapes])
            yield name, country, kind, joined.buffer(-0.002, join_style="mitre")


def warnings(folder):
    """Areas of firing, missiles and other hazardous operations in NGA's lists of warnings. (name, kind, polygon)"""
    found = {}
    head = r"(NAVAREA (?:IV|XII)|HYDROLANT|HYDROPAC|HYDROARC)\s+(\d+/\d\d)"
    place = re.compile(r"(\d\d)-(\d\d(?:\.\d+)?)(?:-?\d\d)?([NS])\s+(\d\d\d)-(\d\d(?:\.\d+)?)(?:-?\d\d)?([EW])")
    for path in sorted((folder / "nga").glob("*.txt")):
        text = path.read_text(encoding="ascii", errors="replace")
        for m in re.finditer(head + r"\.?(.*?)(?=\n\s*\d{6}Z [A-Z]{3} \d\d|\Z)", text, re.S):
            body = " ".join(m[3].split())
            what = re.search(r"GUNNERY|MISSILE|ROCKET|HAZARDOUS OPERATIONS|FIRING|NAVAL EXERCISE|MILITARY EXERCISE", body)
            if not what or re.search(r"MINE(S|D| DANGER)|SPACE DEBRIS", body[:400]):
                continue
            title = {"GUNNERY": "Gunnery", "FIRING": "Firing", "MISSILE": "Missile firing", "ROCKET": "Rocket launch", "HAZARDOUS OPERATIONS": "Hazardous operations"}.get(what[0], "Exercise")
            # One warning may name several areas, each a list of corners after "BOUND BY" or a letter.
            for part in re.split(r"BOUND BY|\b[A-Z]\. ", body)[1:]:
                corners = []
                for p in place.finditer(re.split(r"\b\d\. [A-Z]|CANCEL", part)[0]):
                    lat, lon = int(p[1]) + float(p[2]) / 60, int(p[4]) + float(p[5]) / 60
                    corners.append((-lon if p[6] == "W" else lon, -lat if p[3] == "S" else lat))
                if len(corners) < 3 or max(c[0] for c in corners) - min(c[0] for c in corners) > 20:
                    continue
                area = make_valid(Polygon(corners))
                if 1e-4 < area.area < 60:
                    # Ships do not all go around an area as large as a sea.
                    found[tuple(corners)] = (f"{title}, {m[1]} {m[2]}", "closed" if area.area < 1.5 else "exercise", area)
    return found.values()


def main():
    folder = Path(sys.argv[1])
    output = Path(sys.argv[2] if len(sys.argv) > 2 else "maps/regional/sea_use.json")
    land = Land(Path("maps/regional/ne_10m_land.geojson"))
    result = {"about": "Shipping lanes, traffic lanes, ports and military areas (GR-095). Made by tools/map_import/generate_sea_use.py. "
                       "A picture of today, for scenarios. Not for navigation.",
              "sources": SOURCES, "lanes": [], "traffic": [], "areas": [], "ports": []}

    def lane(kind, line, name=""):
        simple = list(LineString(line).simplify(0.01).coords)
        if not any(land.crossed(p, q) for p, q in zip(simple, simple[1:])):
            line = simple
        result["lanes"].append({"kind": kind, **({"name": name} if name else {}), "line": packed(line)})
    for f in json.loads((folder / "Shipping_Lanes_v1.geojson").read_text(encoding="utf-8"))["features"]:
        for line in f["geometry"]["coordinates"]:
            for piece in at_sea(line, land):
                if length(piece) > 0.3:
                    lane(f["properties"]["Type"].lower(), piece)
    routes = [gml_points(re.search(r"<gml:posList[^>]*>([^<]*)", f, re.S)[1]) for f in gml_features(folder / "norway_routes.gml", "layer_702")]
    while routes:  # Joined through the traffic separation between them.
        chain, grown = routes.pop(0), True
        while grown:
            grown = False
            for i, other in enumerate(routes):
                for a, b in ((chain, other), (chain, other[::-1]), (other, chain), (other[::-1], chain)):
                    if math.dist(a[-1], b[0]) < 0.7:
                        chain, grown = a + b, True
                        routes.pop(i)
                        break
                if grown:
                    break
        lane("recommended", chain, "Route off Norway")
    for name, line in LINKS:
        lane("estimate", line, name)
    for f in gml_features(folder / "norway_lanes.gml", "layer_706"):
        kind = {"Seilingsled": "lane", "Separasjonssone": "separation"}.get(tag(f, "objekttype"))
        for hull in re.findall(r"<gml:posList[^>]*>([^<]*)", f) if kind else []:
            result["traffic"].append({"kind": kind, "rings": [packed(gml_points(hull))]})
    us = {"Traffic Separation Schemes/Traffic Lanes": "lane", "Traffic Separation Schemes": "separation",
          "Shipping Fairways Lanes and Zones": "lane", "Recommended Routes": "lane", "Precautionary Areas": "lane"}
    for p, parts in shapefile(folder / "shippinglanes"):
        if p["THEMELAYER"] in us:
            for ring in parts:
                if len(ring) > 3:
                    for simple in rings(Polygon(ring), 0.001, 1e-6):
                        result["traffic"].append({"kind": us[p["THEMELAYER"]], "rings": simple})
    for name, country, kind, area in military(folder):
        for simple in rings(area, 0.002, 2e-5):
            result["areas"].append({"name": name, "country": country, "kind": kind, "rings": simple})
    for name, kind, area in warnings(folder):
        for simple in rings(area, 0.002, 2e-5):
            result["areas"].append({"name": name, "country": "", "kind": kind, "rings": simple})
    for f in json.loads((folder / "ne_10m_ports.geojson").read_text(encoding="utf-8"))["features"]:
        p, (x, y) = f["properties"], f["geometry"]["coordinates"][:2]
        if len(p["name"].encode()) < 24:
            result["ports"].append({"name": p["name"], "size": 9 - int(p["scalerank"]), "at": packed([(x, y)])})
    output.write_text(json.dumps(result, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf-8")
    print({k: len(v) for k, v in result.items() if isinstance(v, list)}, output.stat().st_size)


if __name__ == "__main__":
    main()
