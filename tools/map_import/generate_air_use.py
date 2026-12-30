#!/usr/bin/env python3
"""Make maps/regional/air_use.json: airports, their runways, and the routes airlines fly between them (GR-097).

Usage: generate_air_use.py FOLDER [OUTPUT]

FOLDER holds these files:
  airports.csv, runways.csv    OurAirports, public domain
                               https://github.com/davidmegginson/ourairports-data
  routes.dat                   who flies where, OpenFlights, about 2014, Open Database License 1.0
                               https://github.com/jpatokal/openflights/tree/master/data

The routes in the output come from OpenFlights, so the output is under the Open Database License too.
Coordinates are longitude, latitude in thousandths of a degree. A runway is its true heading and its length in metres.
A route is two airports (their place in the list), how many airlines fly it, and the size of what they fly there:
0 propeller, 1 narrow body, 2 wide body.
"""
import csv
import json
import math
import re
import sys
from collections import Counter, defaultdict
from pathlib import Path

SOURCES = ["Airports and runways: OurAirports, public domain",
           "Routes: OpenFlights (openflights.org/data), about 2014, Open Database License 1.0, changed"]
MOVED = {"TXL": "BER", "SXF": "BER", "RYG": "OSL", "TSE": "NQZ", "REP": "SAI"}  # Closed or renamed since.
PROPELLER = {"AT4", "AT5", "AT7", "ATR", "ATP", "DH1", "DH2", "DH3", "DH4", "DH8", "DHT", "SF3", "S20", "J31", "J32", "J41", "BEH", "BE1", "EM2", "F50", "CNA",
             "AN4", "A26", "A40", "AN6", "YN2", "YN7", "MA6", "L4T", "D28", "DHP", "CNC", "BNI", "SWM", "FRJ", "BET", "BES", "PAG", "PA2", "ND2", "142"}
WIDE = {"330", "332", "333", "340", "342", "343", "345", "346", "350", "359", "380", "388", "744", "747", "74E", "74H", "763", "764", "762", "767", "76W",
        "772", "773", "777", "77L", "77W", "787", "788", "789", "AB6", "M11", "D11", "IL9", "IL6", "310", "312", "313"}
MILITARY = re.compile(r"\b(Air Base|Airbase|Air Force|AFB|Air Station|NAS|RAF|RNAS|Army|Military|Naval|MCAS)\b", re.I)
RUNWAY_M = 1500       # A field without airlines needs this much to be listed,
SHORTEST_M = 900      # and a runway this much.


def rows(path):
    with open(path, encoding="utf-8", newline="") as file:
        return list(csv.DictReader(file))


def number(text):
    try:
        return float(text)
    except ValueError:
        return None


def heading(runway):
    """True heading of the lower-numbered end: given, else from the two ends, else from its number."""
    given = number(runway["le_heading_degT"])
    ends = [number(runway[k]) for k in ("le_latitude_deg", "le_longitude_deg", "he_latitude_deg", "he_longitude_deg")]
    if all(v is not None for v in ends) and ends[:2] != ends[2:]:
        given = math.degrees(math.atan2((ends[3] - ends[1]) * math.cos(math.radians(ends[0])), ends[2] - ends[0]))
    if given is None:
        name = re.match(r"\d+", runway["le_ident"])
        given = int(name[0]) * 10 if name and 1 <= int(name[0]) <= 36 else None
    return None if given is None else round(given) % 360


def short(text, most=23):
    return text if len(text.encode()) <= most else ""


def main():
    folder = Path(sys.argv[1])
    output = Path(sys.argv[2] if len(sys.argv) > 2 else "maps/regional/air_use.json")
    fields = [a for a in rows(folder / "airports.csv") if a["type"] in ("large_airport", "medium_airport", "small_airport")]
    rank = {"large_airport": 2, "medium_airport": 1, "small_airport": 0}
    by_code = {}
    for a in sorted(fields, key=lambda a: rank[a["type"]]):
        if a["iata_code"]:
            by_code[a["iata_code"]] = a

    routes, sizes, lost = Counter(), defaultdict(Counter), 0
    with open(folder / "routes.dat", encoding="utf-8", newline="") as file:
        for r in csv.reader(file):
            if r[6] == "Y" or r[7] != "0":
                continue  # A code share counts once; so does a flight with a stop.
            ends = [by_code.get(MOVED.get(c, c)) for c in (r[2], r[4])]
            if None in ends or ends[0] is ends[1]:
                lost += 1
                continue
            pair = tuple(sorted(a["id"] for a in ends))
            routes[pair, r[0]] += 1
            for kind in r[8].split():
                sizes[pair][0 if kind in PROPELLER else 2 if kind in WIDE else 1] += 1
    airlines = Counter(pair for pair, _ in routes)
    traffic = Counter()
    for pair, count in airlines.items():
        for end in pair:
            traffic[end] += count

    runways = defaultdict(dict)
    for r in rows(folder / "runways.csv"):
        length, course = number(r["length_ft"]), heading(r)
        if r["closed"] == "1" or not length or length * 0.3048 < SHORTEST_M or course is None:
            continue
        # Parallel runways count as one.
        near = next((k for k in runways[r["airport_ref"]] if abs((k - course + 90) % 180 - 90) <= 5), course)
        runways[r["airport_ref"]][near] = max(runways[r["airport_ref"]].get(near, 0), round(length * 0.3048))

    airports, place = [], {}
    for a in sorted(fields, key=lambda a: int(a["id"])):
        longest = sorted(runways[a["id"]].items(), key=lambda r: -r[1])[:3]
        if not traffic[a["id"]] and not (a["type"] != "small_airport" and longest and longest[0][1] >= RUNWAY_M):
            continue
        parts = [p.strip() for p in re.sub(r"\s*\(.*?\)|/.*", "", a["municipality"]).split(",")]
        city = next((p for p in parts if p and p in a["name"]), parts[0])
        place[a["id"]] = len(airports)
        entry = {"code": a["icao_code"] or a["ident"], "name": a["name"], "city": short(city) or short(re.sub(r" (International )?Airport$", "", a["name"])) or a["ident"],
                 "at": [round(float(a["longitude_deg"]) * 1000), round(float(a["latitude_deg"]) * 1000)],
                 "elevation_m": round((number(a["elevation_ft"]) or 0) * 0.3048), "runways": [list(r) for r in longest]}
        if MILITARY.search(a["name"]) and a["scheduled_service"] != "yes":
            entry["military"] = True
        airports.append(entry)
    lines = sorted([*sorted(place[e] for e in pair), count, sizes[pair].most_common(1)[0][0] if sizes[pair] else 1] for pair, count in airlines.items())
    result = {"about": "Airports, runways and airline routes (GR-097). Made by tools/map_import/generate_air_use.py. A picture of about 2014, for scenarios. Not for navigation.",
              "license": "Open Database License 1.0, https://opendatacommons.org/licenses/odbl/1-0/", "sources": SOURCES, "airports": airports, "routes": lines}
    output.write_text(json.dumps(result, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf-8")
    print({"airports": len(airports), "military": sum("military" in a for a in airports), "without runway": sum(not a["runways"] for a in airports),
           "routes": len(lines), "sizes": dict(Counter(r[3] for r in lines)), "flights to unknown airports": lost, "bytes": output.stat().st_size})


if __name__ == "__main__":
    main()
