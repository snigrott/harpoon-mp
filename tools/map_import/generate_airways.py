#!/usr/bin/env python3
"""Make maps/regional/airways.json: the airways of the world and the waypoints they join (GR-097).

Usage: generate_airways.py awy.dat.gz [OUTPUT]

awy.dat.gz is FlightGear's, data cycle 2013.10, Copyright (c) 2013 Robin A. Peel, GNU General Public License 2 or later:
  https://gitlab.com/flightgear/fgdata/-/raw/next/Navaids/awy.dat.gz

The output is a changed form of that data, so it is under the same license, and is kept apart from the airline routes.
A waypoint is its name, longitude and latitude in thousandths of a degree. An airway segment is two waypoints (their
place in the list), 1 for low, 2 for high or 3 for both, and the place of its name in "names".
"""
import gzip
import json
import sys
from pathlib import Path


def main():
    output = Path(sys.argv[2] if len(sys.argv) > 2 else "maps/regional/airways.json")
    fixes, segments, names = {}, {}, {}
    with gzip.open(sys.argv[1], "rt", encoding="latin1") as file:
        for line in file:
            p = line.split()
            if len(p) != 10 or p[6] not in ("1", "2"):
                continue
            ends = [fixes.setdefault((n, round(float(lon) * 1000), round(float(lat) * 1000)), len(fixes))
                    for n, lat, lon in ((p[0], p[1], p[2]), (p[3], p[4], p[5]))]
            if ends[0] == ends[1]:
                continue
            level, name = segments.get(tuple(sorted(ends)), (0, p[9]))
            segments[tuple(sorted(ends))] = (level | int(p[6]), name)
    rows = [[a, b, level, names.setdefault(name, len(names))] for (a, b), (level, name) in sorted(segments.items())]
    result = {"about": "Airways and waypoints (GR-097). Made by tools/map_import/generate_airways.py from FlightGear's awy.dat, data cycle 2013.10. Not for navigation.",
              "copyright": "Copyright (c) 2013, Robin A. Peel (robin@x-plane.com). Changed for Harpoon-MP in December 2026: other format, positions rounded, one name for each segment.",
              "license": "GNU General Public License, version 2 or later, without any warranty. The text is in maps/licenses/GPL-2.0.txt.",
              "names": list(names), "fixes": [list(f) for f in fixes], "segments": rows}
    output.write_text(json.dumps(result, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf-8")
    print({"fixes": len(fixes), "segments": len(rows), "high": sum(r[2] & 2 > 0 for r in rows), "low": sum(r[2] & 1 for r in rows), "names": len(names), "bytes": output.stat().st_size})


if __name__ == "__main__":
    main()
