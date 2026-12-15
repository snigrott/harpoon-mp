#!/usr/bin/env python3
"""Recalculate Harpoon-MP derived radar detection tables from source JSON.

Source values remain untouched. Only derived_attributes are regenerated.
"""
import json
import math
import sys
from pathlib import Path

MODEL_VERSION = "harpoon-mp-radar-v1"
SURFACE_RCS_M2 = {
    "large": 3_000_000.0,
    "medium": 300_000.0,
    "small": 30_000.0,
    "very_small": 3_000.0,
    "stealthy": 300.0,
}
METHOD = (
    "Calibrated fourth-root RCS scaling from CMO max_detection_range_nm "
    "using Harpoon surface signature standards"
)
NOTES = (
    "Harpoon surface RCS standards: Large 3,000,000 m^2; Medium 300,000; "
    "Small 30,000; Very Small 3,000; Stealthy 300. CMO "
    "max_detection_range_nm is treated as the Large-target calibration/reference "
    "range. Derived values are Harpoon-MP calculations, not CMO values."
)

def calculate(reference_nm: float) -> dict[str, float]:
    reference_rcs = SURFACE_RCS_M2["large"]
    return {
        name: round(min(reference_nm, reference_nm * math.pow(rcs / reference_rcs, 0.25)), 1)
        for name, rcs in SURFACE_RCS_M2.items()
    }

def update_file(path: Path) -> bool:
    data = json.loads(path.read_text())
    if data.get("category") != "radar":
        return False
    source = data.get("source_parameters", {})
    reference_nm = source.get("max_detection_range_nm")
    if reference_nm is None:
        print(f"SKIP {path}: no source_parameters.max_detection_range_nm", file=sys.stderr)
        return False
    data["derived_attributes"] = {
        "status": "calculated",
        "method": METHOD,
        "model_version": MODEL_VERSION,
        "surface_detection_range_nm": calculate(float(reference_nm)),
        "notes": NOTES,
    }
    path.write_text(json.dumps(data, indent=2) + "\n")
    print(f"UPDATED {path}")
    return True

def main() -> int:
    root = Path(__file__).resolve().parents[1]
    sensor_dir = root / "database" / "sensors"
    count = sum(update_file(path) for path in sorted(sensor_dir.glob("*.json")))
    print(f"Recalculated {count} radar record(s).")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
