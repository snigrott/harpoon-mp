#!/usr/bin/env python3
"""Download native EMODnet bathymetric contour vectors as regional GeoJSON.

This workflow requests vector LineString features from the EMODnet Bathymetry
WFS. It does not download, read, generate, or convert raster data.
"""
import argparse
import json
import math
import sys
import time
from pathlib import Path
from urllib.error import HTTPError, URLError
from urllib.parse import urlencode
from urllib.request import Request, urlopen

WFS_URL = "https://ows.emodnet-bathymetry.eu/wfs"
FEATURE_TYPE = "emodnet:contours"
WEST, SOUTH, EAST, NORTH = 0.0, 58.0, 10.0, 65.0
PAGE_SIZE = 1000
DEPTH_FIELDS = (
    "depth_m", "depth", "depthvalue", "depth_value",
    "elevation", "elevation1", "contour", "contour_depth", "value",
)
CONTOUR_LEVELS = {50, 100, 200, 500, 1000, 2000, 5000}


def fetch_page(start_index):
    params = {
        "service": "WFS",
        "version": "2.0.0",
        "request": "GetFeature",
        "typeNames": FEATURE_TYPE,
        "outputFormat": "application/json",
        "srsName": "urn:ogc:def:crs:OGC::CRS84",
        "bbox": f"{WEST},{SOUTH},{EAST},{NORTH},urn:ogc:def:crs:OGC::CRS84",
        "count": str(PAGE_SIZE),
        "startIndex": str(start_index),
    }
    request = Request(
        WFS_URL + "?" + urlencode(params),
        headers={"User-Agent": "HarpoonMP/2.4 vector bathymetry downloader"},
    )
    try:
        with urlopen(request, timeout=90) as response:
            payload = response.read()
    except (HTTPError, URLError, TimeoutError) as exc:
        raise RuntimeError(f"EMODnet WFS request failed at feature {start_index}: {exc}") from exc
    try:
        data = json.loads(payload)
    except json.JSONDecodeError as exc:
        preview = payload[:300].decode("utf-8", errors="replace")
        raise RuntimeError(
            "EMODnet WFS did not return GeoJSON. "
            f"Response begins: {preview!r}"
        ) from exc
    if not isinstance(data, dict) or not isinstance(data.get("features"), list):
        raise RuntimeError(f"Unexpected WFS GeoJSON response at feature {start_index}")
    return data


def depth_from_properties(properties):
    lowered = {str(key).lower(): value for key, value in properties.items()}
    for field in DEPTH_FIELDS:
        value = lowered.get(field)
        if value is None:
            continue
        try:
            depth = abs(float(value))
        except (TypeError, ValueError):
            continue
        if math.isfinite(depth) and depth > 0:
            rounded = int(round(depth))
            if rounded in CONTOUR_LEVELS:
                return rounded
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--output",
        type=Path,
        default=Path("maps/regional/emodnet_2024_norwegian_sea_contours.geojson"),
        help="output GeoJSON path",
    )
    args = parser.parse_args()
    args.output.parent.mkdir(parents=True, exist_ok=True)

    features = []
    start_index = 0
    while True:
        page = fetch_page(start_index)
        batch = page["features"]
        if not batch:
            break
        accepted = 0
        for feature in batch:
            if not isinstance(feature, dict):
                continue
            geometry = feature.get("geometry") or {}
            if geometry.get("type") not in ("LineString", "MultiLineString"):
                continue
            depth = depth_from_properties(feature.get("properties") or {})
            if depth is None:
                continue
            properties = dict(feature.get("properties") or {})
            properties["depth_m"] = depth
            features.append({
                "type": "Feature",
                "id": feature.get("id"),
                "properties": properties,
                "geometry": geometry,
            })
            accepted += 1

        print(
            f"Fetched {start_index + len(batch)} WFS features; "
            f"{len(features)} usable contours retained.",
            flush=True,
        )
        start_index += len(batch)
        if len(batch) < PAGE_SIZE:
            break
        time.sleep(0.15)

    if not features:
        sys.exit(
            "No usable depth contours were returned. Check the EMODnet WFS "
            "feature schema and its depth attribute names before retrying."
        )

    collection = {
        "type": "FeatureCollection",
        "name": "EMODnet Bathymetry 2024 - Norwegian Sea contours",
        "features": features,
    }
    args.output.write_text(
        json.dumps(collection, separators=(",", ":"), ensure_ascii=False) + "\n",
        encoding="utf-8",
    )
    print(f"Wrote {args.output}: {len(features)} vector contour features.")


if __name__ == "__main__":
    main()
