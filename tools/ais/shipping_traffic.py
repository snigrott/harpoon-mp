#!/usr/bin/env python3
"""Real shipping for a scenario, from the open AIS data of the Norwegian Coastal Administration.

    python3 tools/ais/shipping_traffic.py --scenario scenarios/default.json --start 2026-12-28T12:00 --out busy.json

Takes the ships within --radius nm of the middle of the map at the start time, leaves out most of them, and
adds the rest to a copy of the scenario as neutrals that sail the routes they really sailed (GR-091). Without
--start it is noon UTC yesterday. Names, call signs and numbers of the real ships are never written.

Data: kystdatahuset.kystverket.no, from 2026 on, Norwegian waters only, ships of 45 m and more, no login.
License: Norwegian Licence for Open Government Data (NLOD). Needs only Python.
"""
import argparse
import collections
import datetime
import json
import math
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

SERVICE = "https://kystdatahuset.kystverket.no/ws/api/ais/"
CREDIT = "Shipping: contains data under the Norwegian licence for Open Government data (NLOD) distributed by the Norwegian Coastal Administration."
MOST_LEGS = 8  # As in the scenario editor.
OFFSHORE_NM = 8.0  # A ship lying still this far from land is at work, not in port.
MOST_AT_WORK = 0.3  # Of the ships that are kept.
NAMES = ["Astrid", "Bjarne", "Cecilie", "Dagny", "Eirik", "Frida", "Gunnar", "Hedda", "Ingrid", "Jorunn", "Kristin", "Leif",
         "Marit", "Nils", "Oddny", "Peder", "Ragnhild", "Solveig", "Torbjorn", "Unni", "Vidar", "Ylva", "Asbjorn", "Berit"]


def fetch(path, body=None):
    request = urllib.request.Request(SERVICE + path, json.dumps(body).encode() if body else None, {"Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(request, timeout=120) as answer:
            data = json.loads(answer.read())
    except urllib.error.HTTPError as error:
        sys.exit(f"{path.split('?')[0]}: {error.code} {error.read()[:200].decode(errors='replace')}")
    return data["data"] if isinstance(data, dict) and "data" in data else data


def tracks(start, hours, box):
    """{ship: [(hours since the start, longitude, latitude)]}"""
    found = collections.defaultdict(list)
    for hour in range(hours):
        a, b = start + datetime.timedelta(hours=hour), start + datetime.timedelta(hours=hour + 1)
        rows = fetch("positions/within-bbox-time", {"bbox": ",".join(f"{v:.3f}" for v in box), "start": a.strftime("%Y%m%d%H%M"),
                                                    "end": b.strftime("%Y%m%d%H%M"), "minSpeed": 0})
        for row in rows:
            when = datetime.datetime.fromisoformat(row[1])
            found[row[0]].append(((when - start).total_seconds() / 3600.0, row[2], row[3]))
        print(f"  {a:%H:%M}: {len(rows)} positions")
        time.sleep(1)  # It is a public service.
    return {ship: sorted(points) for ship, points in found.items()}


def particulars(ships, start):
    """{ship: (AIS type, length)}, from the last whole month before this one."""
    end = min(start, datetime.datetime.now(datetime.timezone.utc).replace(tzinfo=None)).replace(day=1, hour=0, minute=0)
    begin = (end - datetime.timedelta(days=1)).replace(day=1)
    query = [("start", begin.isoformat() + "Z"), ("end", end.isoformat() + "Z")] + [("mmsi", s) for s in ships]
    records = fetch("static-messages?" + urllib.parse.urlencode(query))
    found = {}
    for record in records:
        low = {key.lower().replace("_", ""): value for key, value in record.items()}
        first = lambda *keys: next((low[k] for k in keys if low.get(k) is not None), None)
        ship = first("mmsi", "userid")
        kind = first("aisshiptype", "shiptype", "typeofship", "typeofshipandcargotype", "typeofshipandcargo")
        bow, stern = first("tobow", "dimensiona", "a") or 0, first("tostern", "dimensionb", "b") or 0
        length = first("length") or bow + stern
        if ship is not None:
            found[int(ship)] = (int(kind or 0), float(length or 0))
    if records and not any(kind for kind, _ in found.values()):
        print("  No ship types understood. The service names:", sorted(records[0]))
    return found


def platform(kind, length):
    """The class in our database that is nearest, or None for ships to leave out."""
    if kind in (35, 36, 37, 51, 55, 58):  # Warships, yachts, rescue, police and hospital ships.
        return None
    if kind == 30:
        return "Generic Fishing Trawler"
    if 60 <= kind <= 69:
        return "Generic Ferry"
    if 70 <= kind <= 79:
        return "Generic Coastal Cargo Ship" if length < 130 else "Generic Bulk Carrier" if length < 230 else "Generic Large Container Ship"
    if 80 <= kind <= 89:
        return "Generic Product Tanker" if length < 200 else "Generic Large Oil Tanker"
    return "Generic Offshore Supply Ship" if 50 <= length <= 170 else None


def coast(root, lat0, lon0, lon_nm, reach):
    """Points of the coastline near the map, in its nautical miles."""
    land = json.loads((root / "maps" / "regional" / "ne_10m_land.geojson").read_text(encoding="utf-8"))
    found = []
    for feature in land["features"]:
        shape = feature["geometry"]
        for polygon in [shape["coordinates"]] if shape["type"] == "Polygon" else shape["coordinates"]:
            for ring in polygon:
                for lon, lat, *_ in ring:
                    x, y = (lon - lon0) * lon_nm, (lat - lat0) * 60.0
                    if abs(x) < reach and abs(y) < reach:
                        found.append((x, y))
    return found


def simplify(points, legs):
    """The corners that matter most, at most `legs` after the first."""
    keep = [0, len(points) - 1]
    while len(keep) <= legs:
        worst, at = 0.25, None  # Nautical miles.
        for a, b in zip(keep, keep[1:]):
            (_, ax, ay), (_, bx, by) = points[a], points[b]
            size = (bx - ax) ** 2 + (by - ay) ** 2
            for i in range(a + 1, b):
                _, x, y = points[i]
                t = max(0.0, min(1.0, ((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / size)) if size else 0.0
                off = math.hypot(x - ax - t * (bx - ax), y - ay - t * (by - ay))
                if off > worst:
                    worst, at = off, i
        if at is None:
            break
        keep = sorted(keep + [at])
    return [points[i] for i in keep]


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--scenario", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--start", help="UTC, for example 2026-12-28T12:00")
    parser.add_argument("--hours", type=int, default=3)
    parser.add_argument("--radius", type=float, default=80, help="nautical miles")
    parser.add_argument("--count", type=int, default=12, help="how many ships to keep")
    parser.add_argument("--apart", type=float, default=4, help="least distance between two ships at the start, nautical miles")
    options = parser.parse_args()
    now = datetime.datetime.now(datetime.timezone.utc).replace(tzinfo=None)
    start = datetime.datetime.fromisoformat(options.start) if options.start else (now - datetime.timedelta(days=1)).replace(hour=12, minute=0, second=0, microsecond=0)
    if not 1 <= options.hours <= 12 or not 1 <= options.count <= 40 or not 1 <= options.radius <= 200:
        sys.exit("1 to 12 hours, 1 to 40 ships and 1 to 200 nm, please.")

    scenario = json.loads(options.scenario.read_text(encoding="utf-8"))
    root = Path(__file__).resolve().parents[2]
    classes = {}
    for file in (root / "database" / "ships").glob("generic_*.json"):
        record = json.loads(file.read_text(encoding="utf-8"))
        classes[record["name"]] = record
    lat0, lon0 = scenario["map"]["center_lat"], scenario["map"]["center_lon"]
    lon_nm = 60.0 * math.cos(math.radians(lat0))  # The game's own flat map (GR-007).
    reach = options.radius + 15.0 * options.hours
    box = (lon0 - reach / lon_nm, lat0 - reach / 60.0, lon0 + reach / lon_nm, lat0 + reach / 60.0)
    print(f"Ships from {start:%Y-%m-%d %H:%M} UTC, {options.hours} h:")
    everything = tracks(start, options.hours, box)

    shore = coast(root, lat0, lon0, lon_nm, reach)
    left_out = collections.Counter()
    moving = {}
    for ship, points in everything.items():
        points = [(t, (lon - lon0) * lon_nm, (lat - lat0) * 60.0) for t, lon, lat in points]
        sailed = sum(math.dist(a[1:], b[1:]) for a, b in zip(points, points[1:]))
        span = points[-1][0] - points[0][0]
        if not 200000000 <= ship < 800000000:
            left_out["no ships: aircraft, buoys, beacons"] += 1
        elif points[0][0] > 0.15:
            left_out["not there yet at the start"] += 1
        elif math.hypot(*points[0][1:]) > options.radius:
            left_out[f"over {options.radius:g} nm away"] += 1
        elif span < 0.75 * options.hours:
            left_out["gone from the data too soon"] += 1
        elif sailed / span < 3.0 or math.dist(points[0][1:], points[-1][1:]) < 2.0 * span:
            if min((math.dist(points[0][1:], p) for p in shore), default=100.0) > OFFSHORE_NM:
                moving[ship] = (points, 0.0)
            else:
                left_out["in port, at anchor or calling at many places"] += 1
        else:
            moving[ship] = (points, sailed / span)
    known = particulars(sorted(moving), start) if moving else {}
    candidates = []
    for ship, (points, speed) in moving.items():
        name = platform(*known.get(ship, (0, 0.0)))
        if not name:
            left_out["warships, yachts, rescue or of unknown kind"] += 1
            continue
        candidates.append((name, points, speed))
    # Not by the number of the ship, so that nothing here leads back to it.
    candidates.sort(key=lambda c: (c[1][0][1], c[1][0][2]))

    places = [(u["position"].get("x_nm", 0.0), u["position"].get("y_nm", 0.0)) for u in scenario["units"]
              if u.get("position") and "lat" not in u["position"]]
    chosen, kinds = [], collections.Counter()
    at_work = 0
    while candidates and len(chosen) < options.count:
        # Passing near the middle, away from the others, and of a kind that there are few of.
        def worth(candidate):
            gap = min((math.dist(candidate[1][0][1:], p) for p in places), default=100.0)
            if gap < options.apart or (not candidate[2] and at_work >= MOST_AT_WORK * options.count):
                return -1.0
            closest = min(math.hypot(x, y) for _, x, y in candidate[1])  # To the middle, some time or other.
            return min(gap, 20.0) / (1.0 + 0.5 * kinds[candidate[0]]) / (1.0 + (closest / 25.0) ** 2)
        best = max(candidates, key=worth)
        if worth(best) < 0.0:
            left_out["too close to another ship, or enough of its kind"] += len(candidates)
            break
        candidates.remove(best)
        chosen.append(best)
        kinds[best[0]] += 1
        at_work += not best[2]
        places.append(best[1][0][1:])
    else:
        left_out["enough without them"] += len(candidates)

    unit_id = max((u["unit_id"] for u in scenario["units"]), default=0) + 1
    for number, (name, points, speed) in enumerate(chosen):
        record = classes[name]
        corners = simplify(points, MOST_LEGS) if speed else points[:1]
        _, x, y = corners[0]
        _, nx, ny = corners[1] if speed else (0, x + 1.0, y)
        course = round(math.degrees(math.atan2(nx - x, ny - y)) % 360.0, 1) % 360.0
        prefix = "FV" if "Trawler" in name else "MT" if "Tanker" in name else "MV"
        called = NAMES[number % len(NAMES)] + (" II" if number >= len(NAMES) else "")
        scenario["units"].append({
            "unit_id": unit_id + number, "ship_id": record["ship_id"], "name": f"{prefix} {called}", "side": "NEUTRAL",
            "position": {"x_nm": round(x, 2), "y_nm": round(y, 2)},
            "navigation": {"course_deg": course, "heading_deg": course, "speed_kts": round(min(speed, record["game_attributes"]["max_speed_kts"]), 1)},
            "emcon": {"radar": "active"},
            **({"route": [{"x_nm": round(px, 2), "y_nm": round(py, 2)} for _, px, py in corners[1:]]} if speed else {})})
    notes = scenario["scenario"]
    if CREDIT not in notes.get("description", ""):
        notes["description"] = (notes.get("description", "") + " " + CREDIT).strip()
    options.out.write_text(json.dumps(scenario, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"{len(everything)} ships in the data, {len(chosen)} added, {at_work} of them lying still at sea:")
    for name, count in kinds.most_common():
        print(f"  {count:3} {name}")
    print("Left out:")
    for reason, count in left_out.most_common():
        print(f"  {count:3} {reason}")


if __name__ == "__main__":
    main()
