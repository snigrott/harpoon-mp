#!/usr/bin/env python3
"""Create the compact Norwegian Sea runtime grids from GEBCO 2026 GeoTIFF subsets."""

import argparse
from pathlib import Path
import shutil
import subprocess


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--elevation", required=True, type=Path,
                        help="GEBCO 2026 elevation GeoTIFF downloaded for 0E..10E, 58N..65N")
    parser.add_argument("--tid", required=True, type=Path,
                        help="Matching GEBCO 2026 Type Identifier GeoTIFF")
    parser.add_argument("--output-dir", type=Path, default=Path("maps/regional"))
    parser.add_argument("--gdal-translate", default="gdal_translate")
    args = parser.parse_args()

    executable = shutil.which(args.gdal_translate)
    if not executable:
        parser.error("gdal_translate was not found; install GDAL command-line tools")
    for source in (args.elevation, args.tid):
        if not source.is_file():
            parser.error(f"input file does not exist: {source}")

    args.output_dir.mkdir(parents=True, exist_ok=True)
    jobs = [
        (args.elevation, args.output_dir / "gebco_2026_norwegian_sea_elevation.asc",
         "-32767", "average"),
        (args.tid, args.output_dir / "gebco_2026_norwegian_sea_tid.asc",
         "255", "near"),
    ]
    for source, destination, nodata, resampling in jobs:
        command = [
            executable, "-q", "-of", "AAIGrid",
            "-projwin", "0", "65", "10", "58",
            "-outsize", "1200", "840",
            "-r", resampling,
            "-a_nodata", nodata,
            str(source), str(destination),
        ]
        print("Running:", " ".join(command))
        subprocess.run(command, check=True)
        print(f"Wrote {destination}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
