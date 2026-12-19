#!/usr/bin/env python3
"""Create compact ONC-scale land elevation polygons from an ETOPO 2022 GeoTIFF.

Dependencies: rasterio, numpy, shapely.
Input may be a single regional raster or a VRT assembled from NOAA ETOPO tiles.
The output is display-only GeoJSON in WGS84 longitude/latitude order.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

import numpy as np
import rasterio
from affine import Affine
from rasterio.enums import Resampling
from rasterio.features import shapes
from rasterio.windows import from_bounds
from shapely.geometry import shape, mapping
from shapely.ops import unary_union

# These are the established Harpoon/CADRG-style elevation tint thresholds.
BANDS_M = (0, 100, 200, 300, 600, 1200, 1800, 2700, 3600, 5000)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, help="ETOPO 2022 GeoTIFF or GDAL VRT")
    parser.add_argument("--output", default="maps/regional/etopo2022_norwegian_sea_onc_elevation_bands.geojson")
    parser.add_argument("--bbox", nargs=4, type=float, default=(-10.0, 55.0, 20.0, 72.0),
                        metavar=("WEST", "SOUTH", "EAST", "NORTH"))
    parser.add_argument("--resolution-arcsec", type=float, default=30.0,
                        help="Output sample spacing; 30 arc-seconds suits the ONC overview")
    parser.add_argument("--simplify-degrees", type=float, default=0.005,
                        help="Topology-preserving generalization tolerance in degrees")
    args = parser.parse_args()

    west, south, east, north = args.bbox
    if not (west < east and south < north and args.resolution_arcsec > 0):
        parser.error("invalid bounding box or resolution")

    width = max(1, round((east - west) * 3600.0 / args.resolution_arcsec))
    height = max(1, round((north - south) * 3600.0 / args.resolution_arcsec))
    transform = Affine((east - west) / width, 0, west, 0, -(north - south) / height, north)

    with rasterio.open(args.input) as src:
        # NOAA documents these ETOPO tiles as WGS84 longitude/latitude.
        # Some GeoTIFF/VRT combinations omit the CRS tag while retaining
        # degree-based geotransforms, so accept an absent CRS but reject a
        # tagged projected coordinate system.
        if src.crs is not None and not src.crs.is_geographic:
            raise SystemExit("Input must use geographic longitude/latitude coordinates")
        window = from_bounds(west, south, east, north, src.transform).round_offsets().round_lengths()
        data = src.read(1, window=window, out_shape=(height, width),
                        resampling=Resampling.average, masked=True).astype("float32")

    values = np.asarray(data.filled(np.nan), dtype=np.float32)
    valid_land = np.isfinite(values) & (values > 0.0)
    # Class index is the lower-inclusive elevation band threshold.
    classes = np.digitize(values, BANDS_M[1:], right=False).astype(np.uint8)

    features = []
    for index, lower in enumerate(BANDS_M):
        band_mask = valid_land & (classes == index)
        if not np.any(band_mask):
            continue
        geometries = [
            shape(geometry)
            for geometry, value in shapes(classes, mask=band_mask,
                                          transform=transform, connectivity=4)
            if int(value) == index
        ]
        if not geometries:
            continue
        merged = unary_union(geometries)
        if args.simplify_degrees > 0:
            merged = merged.simplify(args.simplify_degrees, preserve_topology=True)
        if merged.is_empty:
            continue
        features.append({
            "type": "Feature",
            "properties": {
                "elevation_min_m": int(lower),
                "elevation_max_m": (int(BANDS_M[index + 1]) if index + 1 < len(BANDS_M) else None),
                "source": "NOAA ETOPO 2022 15 arc-second global relief model",
                "source_vertical_datum": "EGM2008 geoid",
                "display_scale": "ONC 1:1,000,000 generalized to 30 arc-seconds",
            },
            "geometry": mapping(merged),
        })

    if not features:
        raise SystemExit("No positive land elevations found in requested extent")
    document = {
        "type": "FeatureCollection",
        "name": "Norwegian Sea ONC land elevation bands",
        "features": features,
    }
    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(document, separators=(",", ":")) + "\n", encoding="utf-8")
    print(f"Wrote {output}: {len(features)} elevation bands, {width}x{height} samples")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
