#!/usr/bin/env python3
"""Real shipping for a scenario, from the open AIS data of the Norwegian Coastal Administration.

    python3 tools/ais/shipping_traffic.py --scenario scenarios/default.json --start 2026-12-28T12:00 --out busy.json

Takes the ships within --radius nm of the middle of the map at the start time, leaves out most of them, and
adds the rest to a copy of the scenario as neutrals that sail as they really did: same turns, same speeds, same
stops (GR-091). Without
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
MOST_POINTS = 16  # Of a route in the game.
STOP_MIN = 10.0   # Minutes in one place that count as a stop.
OFFSHORE_NM = 8.0  # A ship lying still this far from land is at work, not in port.
MOST_AT_WORK = 0.3  # Of the ships that are kept.
NAMES = ["Astrid", "Bjarne", "Cecilie", "Dagny", "Eirik", "Frida", "Gunnar", "Hedda", "Ingrid", "Jorunn", "Kristin", "Leif",
         "Marit", "Nils", "Oddny", "Peder", "Ragnhild", "Solveig", "Torbjorn", "Unni", "Vidar", "Ylva", "Asbjorn", "Berit",
         "Dagfinn", "Eldrid", "Folke", "Gudrun", "Haakon", "Idunn", "Jostein", "Kari", "Liv", "Magnhild", "Njord", "Olaug",
         "Paal", "Randi", "Sigrid", "Trygve", "Ulrikke", "Vigdis", "Aslaug", "Birger", "Embla", "Frode", "Gerd", "Halvor"]


def fetch(path, body=None):
    request = urllib.request.Request(SERVICE + path, json.dumps(body).encode() if body else None, {"Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(request, timeout=120) as answer:
            data = json.loads(answer.read())
    except urllib.error.HTTPError as error:
        sys.exit(f"{path.split('?')[0]}: {error.code} {error.read()[:200].decode(errors='replace')}")
    return data["data"] if isinstance(data, dict) and "data" in data else data


def present(start, box):
    """{ship: (longitude, latitude)} of everything in the box in the first ten minutes."""
    rows = fetch("positions/within-bbox-time", {"bbox": ",".join(f"{v:.3f}" for v in box), "start": start.strftime("%Y%m%d%H%M"),
                                                "end": (start + datetime.timedelta(minutes=10)).strftime("%Y%m%d%H%M"), "minSpeed": 0})
    found = {}
    for row in rows:
        found.setdefault(row[0], (row[2], row[3]))
    return found


def tracks(ships, start, hours):
    """{ship: [(hours since the start, longitude, latitude)]}"""
    found = collections.defaultdict(list)
    end = start + datetime.timedelta(hours=hours)
    for first in range(0, len(ships), 60):
        rows = fetch("positions/for-mmsis-time", {"mmsiIds": ships[first:first + 60], "start": start.strftime("%Y%m%d%H%M"), "end": end.strftime("%Y%m%d%H%M"), "minSpeed": 0})
        for row in rows:
            found[row[0]].append(((datetime.datetime.fromisoformat(row[1]) - start).total_seconds() / 3600.0, row[2], row[3]))
        print(f"  {min(first + 60, len(ships))} of {len(ships)} tracks", flush=True)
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
        ship = first("mmsi")
        kind = first("shiptype", "aisshiptype")
        bow, stern = first("dimensiontobow", "tobow") or 0, first("dimensiontostern", "tostern") or 0
        length = first("length") or bow + stern
        if ship is not None:
            found[int(ship)] = (int(kind or 0), float(length or 0))
    if records and not any(kind for kind, _ in found.values()):
        print("  No ship types understood. The service names:", sorted(records[0]))
    return found


def platform(kind, length):
    """The class in our database that is nearest, or None for ships to leave out."""
    if kind in (35, 36, 37, 55, 58):  # Warships, yachts, coast guard and police, hospital ships.
        return None
    if kind == 30:
        return "Generic Fishing Trawler"
    if 60 <= kind <= 69:
        return "Generic Ferry"
    if 70 <= kind <= 79:
        return "Generic Coastal Cargo Ship" if length < 130 else "Generic Bulk Carrier" if length < 230 else "Generic Large Container Ship"
    if 80 <= kind <= 89:
        return "Generic Product Tanker" if length < 200 else "Generic Large Oil Tanker"
    # 51 is the rescue ship standing by at an oil field.
    return "Generic Offshore Supply Ship" if 50 <= length <= 170 else None


class Voyages:
    """Where each ship came from and where it went next: its last stop in the five days before, its first one in the
    day and a half after. A ship that leaves the data gets a port that lies in its direction."""
    BACK, AHEAD, EVERY = 120, 36, 2  # Hours.

    def __init__(self, ships, start, places):
        self.start, self.places = start, places
        self.seen = {ship: {} for ship in ships}  # Hours from the start: (latitude, longitude, knots).
        now = datetime.datetime.now(datetime.timezone.utc).replace(tzinfo=None)
        for hour in range(-self.BACK, self.AHEAD + 1, self.EVERY) if ships else ():
            a = start + datetime.timedelta(hours=hour)
            if a > now - datetime.timedelta(minutes=30):
                break
            rows = fetch("positions/for-mmsis-time", {"mmsiIds": ships, "start": a.strftime("%Y%m%d%H%M"),
                                                       "end": (a + datetime.timedelta(minutes=8)).strftime("%Y%m%d%H%M"), "minSpeed": 0})
            here = collections.defaultdict(list)
            for row in rows:
                here[row[0]].append((datetime.datetime.fromisoformat(row[1]), row[3], row[2]))
            for ship, points in here.items():
                (t0, lat0, lon0), (t1, lat1, lon1) = min(points), max(points)
                hours = (t1 - t0).total_seconds() / 3600.0
                self.seen[ship][hour] = (lat0, lon0, self.apart(lat0, lon0, lat1, lon1) / hours if hours > 0.03 else None)
            time.sleep(0.3)

    @staticmethod
    def apart(lat0, lon0, lat1, lon1):
        return math.hypot((lat1 - lat0) * 60.0, (lon1 - lon0) * 60.0 * math.cos(math.radians(lat0)))

    def name(self, lat, lon, offshore):
        """The nearest place, and whether it is an oil field."""
        best = min(((self.apart(lat, lon, *at) * (1.0 if (kind == "fields") == offshore else 2.0), name, kind)
                    for kind in ("ports", "fields") for name, at in self.places[kind].items()))
        return (best[1] + (" field" if best[2] == "fields" else "")) if best[0] < 25.0 else None

    def abroad(self, lat, lon, course):
        """A likely port beyond the data, in the direction the ship was going, or for its origin came from."""
        if lat < 59.5 and 45.0 < course < 130.0:
            return "Gothenburg"
        if 255.0 < course < 310.0:
            return "Reykjavik" if lat > 62.0 else "Aberdeen"
        if 100.0 < course <= 255.0:
            return "Rotterdam"
        return "Murmansk" if lat > 69.0 else "Tromso" if lat > 63.0 else "Trondheim"

    @staticmethod
    def base(lat, name):
        """Where a ship that works at the oil fields belongs."""
        if "Tanker" in name:
            return "Mongstad" if lat < 63.5 else "Kristiansund"
        return "Agotnes" if lat < 60.9 else "Floro" if lat < 62.3 else "Kristiansund" if lat < 65.2 else "Sandnessjoen"

    def of(self, ship, name):
        origin, goal = self.stops(ship, "Trawler" in name)
        lat = self.seen[ship][min(self.seen[ship], key=abs)][0] if self.seen[ship] else 61.0
        idle = [e[2] for hour, e in self.seen[ship].items() if 0 <= hour <= 12 and e[2] is not None]
        if "Tanker" in name and "field" not in goal and idle and 0.7 < sum(idle) / len(idle) < 7.5 and goal not in self.places["ports"]:
            goal = "For orders"
        if goal == origin or goal == "Coastal ports":
            if "field" in origin:
                origin, goal = (self.base(lat, name), origin) if goal == origin else (origin, self.base(lat, name))
            else:
                goal = "Coastal trade"
        return origin, goal

    def stops(self, ship, trawler):
        track = sorted(self.seen[ship].items())
        still = lambda e: e[1][2] is not None and e[1][2] < 0.7
        before, after = [e for e in track if e[0] <= 0], [e for e in track if e[0] >= 0]
        def place(entries):
            for entry in entries:
                if still(entry):
                    lat, lon, _ = entry[1]
                    at = self.name(lat, lon, lon < 4.4 + max(0.0, lat - 62.0) * 1.1)
                    if at:
                        return at
            if len(entries) < 2:
                return None
            (lat0, lon0, _), (lat1, lon1, _) = entries[max(0, len(entries) - 4)][1], entries[-1][1]
            if self.apart(lat0, lon0, lat1, lon1) < 5.0:
                return self.name(lat1, lon1, False)
            return self.abroad(lat1, lon1, math.degrees(math.atan2((lon1 - lon0) * math.cos(math.radians(lat0)), lat1 - lat0)) % 360.0)
        here = place(before[-1:])
        moved = [e for e in reversed(before) if not still(e)]
        if here:  # It lies still now: it has come from somewhere, and that is what matters.
            earlier = [e for e in reversed(before) if moved and e[0] < moved[0][0]]
            return place(earlier) or "Bergen", here
        origin = place(list(reversed(before))) or "Bergen"
        goal = place([e for e in after if e[0] > 0])
        if trawler and (not goal or goal == origin or goal not in self.places["ports"]):
            goal = "Fishing grounds"
        if not goal or goal == origin:  # Out and back: the far end of the trip.
            far = max(after or track, key=lambda e: self.apart(before[-1][1][0], before[-1][1][1], e[1][0], e[1][1]))[1]
            goal = next((n for n in (self.name(far[0], far[1], False), self.name(far[0], far[1], True)) if n and n != origin), "Coastal ports")
        return origin, goal


class Land:
    """The game's own coastline near the map, in its nautical miles. It lacks many narrow channels that ships use."""

    def __init__(self, root, lat0, lon0, lon_nm, south, north):
        self.rows, self.points = collections.defaultdict(list), []
        land = json.loads((root / "maps" / "regional" / "ne_10m_land.geojson").read_text(encoding="utf-8"))
        for feature in land["features"]:
            shape = feature["geometry"]
            for polygon in [shape["coordinates"]] if shape["type"] == "Polygon" else shape["coordinates"]:
                for ring in polygon:
                    line = [((lon - lon0) * lon_nm, (lat - lat0) * 60.0) for lon, lat, *_ in ring]
                    for a, b in zip(line, line[1:]):
                        low, high = min(a[1], b[1]), max(a[1], b[1])
                        if high < south or low > north:
                            continue
                        self.points.append(a)
                        for row in range(math.floor(max(low, south)), math.floor(min(high, north)) + 1):
                            self.rows[row].append((a, b))

    def at(self, x, y):
        inside = False
        for (ax, ay), (bx, by) in self.rows.get(math.floor(y), ()):
            if (ay > y) != (by > y) and x < ax + (y - ay) * (bx - ax) / (by - ay):
                inside = not inside
        return inside

    def clear(self, corners):
        """Whether a ship can sail from corner to corner, with some room to turn."""
        for a, b in zip(corners, corners[1:] or corners):
            steps = max(1, math.ceil(math.dist(a, b) / 0.25))
            for step in range(steps + 1):
                x, y = (p + (q - p) * step / steps for p, q in zip(a, b))
                if any(self.at(x + dx, y + dy) for dx, dy in ((0, 0), (0.4, 0), (-0.4, 0), (0, 0.4), (0, -0.4))):
                    return False
        return True

    def ahead(self, corners, miles=100.0):
        """Whether the last course leads to land."""
        (ax, ay), (bx, by) = corners[-2:]
        size = math.dist((ax, ay), (bx, by)) or 1.0
        return not self.clear([(bx, by), (bx + (bx - ax) / size * miles, by + (by - ay) / size * miles)])

    def away(self, x, y):
        return min((math.dist((x, y), p) for p in self.points), default=100.0)


def stops(points):
    """[(from, to)]: stretches of the track that stay in one place."""
    found, i = [], 0
    while i < len(points):
        j = i
        while j + 1 < len(points) and math.dist(points[i][1:], points[j + 1][1:]) < 0.3:
            j += 1
        if (points[j][0] - points[i][0]) * 60.0 >= STOP_MIN:
            found.append((i, j))
            i = j + 1
        else:
            i += 1
    return found


def corners(points, fixed, most):
    """Numbers of the points to keep, so that a ship sailing straight between them is never far from where it really
    was at that time. So changes of speed count like turns."""
    keep = sorted(set(fixed) | {0, len(points) - 1})
    while len(keep) < most:
        worst, at = 0.3, None  # Nautical miles.
        for a, b in zip(keep, keep[1:]):
            (ta, ax, ay), (tb, bx, by) = points[a], points[b]
            for i in range(a + 1, b):
                t, x, y = points[i]
                part = (t - ta) / (tb - ta) if tb > ta else 0.0
                off = math.hypot(x - ax - part * (bx - ax), y - ay - part * (by - ay))
                if off > worst:
                    worst, at = off, i
        if at is None:
            break
        keep = sorted(keep + [at])
    return keep


def voyage(points, fastest):
    """The ship's start and route for the scenario: place, course and speed, and points with speeds and stops."""
    halts = dict(stops(points)[:4])
    ends = [n for pair in halts.items() for n in pair]
    keep = corners(points, ends, MOST_POINTS - 2 * len(halts))
    legs = []  # [from, to, speed, minutes to stay at its end]
    for a, b in zip(keep, keep[1:]):
        if halts.get(a) == b:
            continue
        hours = points[b][0] - points[a][0]
        speed = math.dist(points[a][1:], points[b][1:]) / hours if hours > 0 else 0.0
        if math.dist(points[a][1:], points[b][1:]) < 0.05:
            continue
        stay = round((points[halts[b]][0] - points[b][0]) * 60.0) if b in halts else 0
        legs.append([points[a][1:], points[b][1:], max(1.0, min(speed, fastest)), stay])
    if not legs:
        return points[0][1:], 90.0, 0.0, []
    toward = lambda a, b: round(math.degrees(math.atan2(b[0] - a[0], b[1] - a[1])) % 360.0, 1) % 360.0
    along = lambda a, b, far: tuple(p + (q - p) * min(0.5, far / math.dist(a, b)) for p, q in zip(a, b))
    route, now = [], legs[0][2]
    start, speed = points[0][1:], legs[0][2]
    if 0 in halts:  # It lies still at first. The game takes up the speed again that a ship had before a stop.
        route.append({"at": along(legs[0][0], legs[0][1], 0.1), "speed_kts": 0.0, "hold_min": round((points[halts[0]][0] - points[0][0]) * 60.0)})
    for number, (_, end, _, stay) in enumerate(legs):
        following = legs[number + 1] if number + 1 < len(legs) else None
        point = {"at": end}
        if stay:
            point.update(speed_kts=0.0, hold_min=stay)
        elif following and abs(following[2] - now) >= 0.5:
            now = following[2]
            point["speed_kts"] = round(now, 1)
        route.append(point)
        if stay and following and abs(following[2] - now) >= 1.0:  # Its new speed, soon after the stop.
            now = following[2]
            route.append({"at": along(following[0], following[1], 0.3), "speed_kts": round(now, 1)})
    route = [{"x_nm": round(p["at"][0], 2), "y_nm": round(p["at"][1], 2), **{k: v for k, v in p.items() if k != "at"}} for p in route[:MOST_POINTS]]
    return start, toward(legs[0][0], legs[0][1]), round(speed, 1), route


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--scenario", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--start", help="UTC, for example 2026-12-28T12:00")
    parser.add_argument("--hours", type=int, default=3)
    parser.add_argument("--around", type=float, nargs=2, default=(0.0, 0.0), metavar=("X", "Y"), help="nautical miles east and north of the middle of the map")
    parser.add_argument("--clear", type=float, nargs=3, metavar=("X", "Y", "R"), help="no ships that start within R nm of this point")
    parser.add_argument("--radius", type=float, default=80, help="nautical miles")
    parser.add_argument("--count", type=int, default=12, help="how many ships to keep")
    parser.add_argument("--apart", type=float, default=4, help="least distance between two ships at the start, nautical miles")
    options = parser.parse_args()
    now = datetime.datetime.now(datetime.timezone.utc).replace(tzinfo=None)
    start = datetime.datetime.fromisoformat(options.start) if options.start else (now - datetime.timedelta(days=1)).replace(hour=12, minute=0, second=0, microsecond=0)
    if not 1 <= options.hours <= 12 or not 1 <= options.count <= 60 or not 1 <= options.radius <= 200:
        sys.exit("1 to 12 hours, 1 to 60 ships and 1 to 200 nm, please.")

    scenario = json.loads(options.scenario.read_text(encoding="utf-8"))
    root = Path(__file__).resolve().parents[2]
    classes = {}
    for file in (root / "database" / "ships").glob("generic_*.json"):
        record = json.loads(file.read_text(encoding="utf-8"))
        classes[record["name"]] = record
    lat0, lon0 = scenario["map"]["center_lat"], scenario["map"]["center_lon"]
    lon_nm = 60.0 * math.cos(math.radians(lat0))  # The game's own flat map (GR-007).
    reach = options.radius + 10.0
    cx, cy = options.around
    box = (lon0 + (cx - reach) / lon_nm, lat0 + (cy - reach) / 60.0, lon0 + (cx + reach) / lon_nm, lat0 + (cy + reach) / 60.0)
    print(f"Ships from {start:%Y-%m-%d %H:%M} UTC, {options.hours} h:")
    everything = present(start, box)
    land = Land(root, lat0, lon0, lon_nm, cy - reach - 130.0, cy + reach + 130.0)

    left_out = collections.Counter()
    near = []
    for ship, (lon, lat) in everything.items():
        if not 200000000 <= ship < 800000000:
            left_out["no ships: aircraft, buoys, beacons"] += 1
        elif math.dist(((lon - lon0) * lon_nm, (lat - lat0) * 60.0), (cx, cy)) > options.radius:
            left_out[f"over {options.radius:g} nm away"] += 1
        elif options.clear and math.dist(((lon - lon0) * lon_nm, (lat - lat0) * 60.0), options.clear[:2]) < options.clear[2]:
            left_out["where the scenario wants none"] += 1
        else:
            near.append(ship)
    known = particulars(sorted(near), start) if near else {}
    classed = {ship: platform(*known.get(ship, (0, 0.0))) for ship in near}
    left_out["warships, yachts, coast guard or of unknown kind"] += sum(not name for name in classed.values())
    candidates = []
    for ship, points in tracks(sorted(s for s in near if classed[s]), start, options.hours).items():
        points = [(t, (lon - lon0) * lon_nm, (lat - lat0) * 60.0) for t, lon, lat in points]
        span = points[-1][0] - points[0][0]
        farthest = max(math.dist(points[0][1:], p[1:]) for p in points)
        if points[0][0] > 0.25 or span < 0.6 * options.hours:
            left_out["gone from the data too soon"] += 1
        elif farthest < 2.0 * span:
            if land.away(*points[0][1:]) > OFFSHORE_NM:
                candidates.append((classed[ship], points, 0.0, ship))
            else:
                left_out["in port or at anchor by the coast"] += 1
        else:
            fastest = classes[classed[ship]]["game_attributes"]["max_speed_kts"]
            for part in (1.0, 0.9, 0.8, 0.7, 0.6, 0.5):  # It may wait off the coast instead of entering a fjord.
                sailed = [p for p in points if p[0] <= points[0][0] + part * span]
                start_at, _, knots, route = voyage(sailed, fastest)
                if knots and land.clear([start_at] + [(p["x_nm"], p["y_nm"]) for p in route]):
                    candidates.append((classed[ship], sailed, farthest / span, ship))
                    break
            else:
                left_out["in channels that the game's map does not have"] += 1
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
            closest = min(math.dist(p[1:], (cx, cy)) for p in candidate[1])  # To the middle, some time or other.
            return min(gap, 20.0) / (1.0 + 0.5 * kinds[candidate[0]]) / (1.0 + (closest / (0.4 * options.radius)) ** 2)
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
    taken = {u.get("name") for u in scenario["units"]}
    names = (first + second for second in ("", " II", " III", " IV") for first in NAMES)
    voyages = Voyages([ship for _, _, _, ship in chosen], start, json.loads((Path(__file__).parent / "places.json").read_text(encoding="utf-8")))
    for number, (name, points, speed, ship) in enumerate(chosen):
        record = classes[name]
        (x, y), course, knots, route = voyage(points, record["game_attributes"]["max_speed_kts"]) if speed else (points[0][1:], 90.0, 0.0, [])
        if route and (points[-1][0] < 0.95 * options.hours or land.ahead([(x, y)] + [(p["x_nm"], p["y_nm"]) for p in route])):
            route[-1].update(speed_kts=0.0, hold_min=24 * 60)  # Waits for a pilot.
        prefix = "FV" if "Trawler" in name else "MT" if "Tanker" in name else "MV"
        called = next(f"{prefix} {n}" for n in names if not any(f"{p} {n}" in taken for p in ("FV", "MT", "MV")))
        scenario["units"].append({
            "unit_id": unit_id + number, "ship_id": record["ship_id"], "name": called, "side": "NEUTRAL",
            "position": {"x_nm": round(x, 2), "y_nm": round(y, 2)},
            "navigation": {"course_deg": course, "heading_deg": course, "speed_kts": knots},
            "emcon": {"radar": "active"}, "voyage": dict(zip(("from", "to"), voyages.of(ship, name))),
            **({"route": route} if route else {})})
    notes = scenario["scenario"]
    if CREDIT not in notes.get("description", ""):
        notes["description"] = (notes.get("description", "") + " " + CREDIT).strip()
    options.out.write_text(json.dumps(scenario, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"{len(everything)} ships in the area, {len(chosen)} added, {at_work} of them lying still at sea:")
    for name, count in kinds.most_common():
        print(f"  {count:3} {name}")
    print("Left out:")
    for reason, count in left_out.most_common():
        print(f"  {count:3} {reason}")


if __name__ == "__main__":
    main()
