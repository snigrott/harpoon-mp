> **Branch policy:** Current development occurs only on `version-2.4`. This document is retained as historical/design context; do not treat any older branch reference or version-specific plan here as authorization to work outside `version-2.4`. Follow [Development Workflow](DEVELOPMENT_WORKFLOW.md).

# Harpoon MP 2.3 — Geographic map implementation plan

Status: Deferred until all remaining sensor and contact work is complete. See the [2.4 roadmap](IMPLEMENTATION_ROADMAP_2.4.md).

## Objective

Deliver a local/offline global vector coastline basemap with optional land fill, land elevation bands and ocean depth bands. Maintain the existing map palette (GR-006) and track presentation (GR-005). Introduce fictional geography-dependent gameplay as separate, opt-in milestones only after display alignment and data handling are accepted. This is not a navigation product or a real-world sensor/ship performance model.

## Data decisions

| Layer | Initial source / format | Purpose |
|---|---|---|
| Global coastlines | [Natural Earth 1:10m coastline](https://www.naturalearthdata.com/downloads/10m-physical-vectors/), GeoJSON lines | Map outline |
| Land | [Natural Earth 1:10m land](https://www.naturalearthdata.com/downloads/10m-physical-vectors/10m-land/), GeoJSON polygons | Land fill, islands, holes; not inferred from arbitrary open lines |
| Overview | Natural Earth 1:110m and optionally 1:50m | Zoom-dependent display detail only |
| Land elevation and seafloor relief | [NOAA ETOPO 2022](https://www.ncei.noaa.gov/products/etopo-global-relief-model), coarser global release plus selected scenario-area display tiles | Generate elevation/depth display polygons and optional contours |
| Optional bathymetric refinement | [GEBCO grid](https://www.gebco.net/data-products-gridded-bathymetry-data/gebco2025-grid) | Alternative display source if needed; no actual sonar performance modeling |

Natural Earth is [public domain](https://www.naturalearthdata.com/about/terms-of-use/); its 1:10m notation is a cartographic scale (1:10 million), not 10-metre resolution. Global outlines are generalized and omit some small features. NOAA ETOPO supplies relief at 15, 30 and 60 arc-second resolutions; begin with coarse, regionally clipped display data, rather than bundle the high-resolution world grid. Keep source version, checksum, attribution, coverage, scale/resolution, vertical datum, sign convention, processing parameters and limitations in a manifest. GEBCO requires acknowledgement and is not for navigation. Do not combine sources silently. Data files are not part of the platform equipment database.

Store map vectors using [GeoJSON RFC 7946](https://www.rfc-editor.org/rfc/rfc7946), WGS84 longitude-first coordinates. Separate closed land polygons from display coastline lines, validate multipart geometry and interior rings, split across longitude wrap where necessary, and retain explicit unknown/no-data. Use documented vertical datums for numerical source relief. Signed land elevation and positive-down ocean depth are separate; negative land heights do not imply water. For polygons keep lower-inclusive upper-exclusive bounds in metres, independent of RGB colors. Generate banded polygons offline (e.g. [GDAL polygonize](https://gdal.org/en/stable/programs/gdal_polygonize.html)), mask with land/water extent and clip to tiles; preserve source grids separately, never estimate relief from the color rendered on screen. Ship only the compact global vector overview initially; add display relief tiles as optional downloadable/local packs. No internet request in the simulation tick.

## Adopted geographic coordinate standard

[GR-007](../rules/GR-007-geographic-coordinate-model.md) is authoritative for WGS 84 (EPSG:4326) latitude/longitude positions in decimal degrees; GeoJSON arrays remain longitude-first. Use a spherical Earth approximation with a fixed shared mean radius of 6,371,008 m, great-circle GIS geometry and metres internally (nautical miles for game display). WGS 84 itself is ellipsoidal; the spherical model is an intentional game approximation. Map projections serve display only, not distance or state authority. Integrate this migration into GEO-01, ahead of coastline alignment; preserve compatibility for old local-coordinate scenarios. Handle antimeridian and polar behavior explicitly and test before claiming global simulation support.

Earth curvature remains an explicit requirement of the game's RADAR visibility abstraction, coordinated with GR-001 and GR-003. The current class-based cap is an abstract game tuning rule, not a real propagation model. Preserve it during geographic migration and stage any revised fictional curvature rule separately under GEO-07, without counting curvature twice or changing the ordered event loop.

## Current code dependencies

- `shared/sim_core.hpp` scenario loading reduces geographic coordinates to local east/north nautical-mile positions using `map.center_lat` and `map.center_lon`; local approximation is not a worldwide projection.
- `shared/protocol.hpp` SnapshotPacket contains track coordinates and time but no geographic map origin. The server must publish scenario map metadata in a reliable, versioned message at join/rejoin before the client aligns the map. Do not send hidden entity data. Validate compatible map pack versions when game rules use geographic data.
- `client/v2/TacticalPlotWidget.cpp` maps local coordinates to pixels, supports pan/zoom, and currently paints flat water. Use the same public map reference for coastlines and tracks; avoid maintaining two independent map transforms. Global basemap coverage does not itself enable a continuous global simulation. Migrate authoritative local positions to geographic latitude/longitude under GR-007, with explicitly tested compatibility for regional scenarios; defer unsupported polar/large-area display or simulation behavior until independently validated.
- `shared/map_palette.hpp`, `config/map_palette.json` and GR-006 already define style choices and band colors. Geometry and data are independent of client style; selecting a color cannot change game behavior.
- Existing ordered real-time phase pipeline remains authoritative. Public map data is not a contact evidence source and must not reveal hostile unit positions.

## Proposed project organization (names provisional)

- `maps/manifest.json`: dataset identities, checksums, attribution, units, coordinate and coverage metadata.
- `maps/global/`: coastline line and land polygon packs.
- `maps/tiles/`: optional banded elevation/depth/contour display packs, indexed by extent and detail level.
- `tools/map_import/`: reproducible offline import/validation tools for development.
- `shared/map_reference.hpp`: consistent game-map coordinate metadata and transform contract; shared, unit-tested.
- `client/v2/GeographicMapLayer.*`: map vector loading, cached path drawing, layer switches and legend.
- `tests/`: synthetic geometry, map metadata and visual acceptance fixtures. Keep gameplay fixtures separate from public geographic display packs.

## Execution plan

| Step | Work | Acceptance gate |
|---|---|---|
| GEO-01 | Dataset manifest, offline import, spherical GIS geometry and geographic coordinate migration | Valid attributed vectors; malformed/unknown data reported; spherical distance and position regressions; compatibility with existing local scenario coordinates and reliable join/rejoin metadata |
| GEO-02 | Coastline outline in the Qt plot | Outline visible at the appropriate zoom; correct alignment with scenario markers, pan, zoom, resize and rejoin; no spurious longitude-wrap segments; no gameplay changes |
| GEO-03 | Land polygons and global detail levels | Correct island fill, holes and multipart regions; no false land inferred from open lines; matching coastline and land display |
| GEO-04 | Elevation band polygons and contour overlay | GR-006 palette intervals, labelled metre/optional feet legend, below-sea-level land and missing-data distinction; no physical terrain behavior yet |
| GEO-05 | Bathymetric band polygons and contour overlay | Positive-down depths, clear shallow/deep display, independent water mask, no-data state; no actual navigation or acoustic use of chart data |
| GEO-06 | Fictional vessel environmental interaction | Scenario-authored game land/obstacle and shallow/deep zones, deterministic movement-phase grounding, damage notification and stop; test using fictional fixtures |
| GEO-07 | Fictional terrain visibility modifier | Reconcile abstract radar curvature with spherical geometry; optional abstract terrain zone effects in existing scheduled observation activities; no calibrated propagation model or real-world performance claims |
| GEO-08 | Fictional submarine operating environment | Scenario-authored depth categories, operating restrictions, grounding state and abstract acoustic categories; define rules when submarine and sonar game subsystems exist |
| GEO-09 | Integrated acceptance | Source attribution, caching, responsiveness, fog-of-war, live/replay parity, and both existing default and dedicated synthetic test scenarios |

GEO-01 includes the coordinate-engine migration and may change geometry-derived values; validate that change explicitly before additional gameplay effects are enabled. GEO-02–05 add presentation only. GEO-06–08 require explicit game-rule decisions and scenario-defined fictional geography/operating categories, isolated from actual chart values and platform performance; do not couple generalized public cartographic display datasets directly to real-world navigation, weapons, RF or acoustic modeling. Do not silently switch gameplay on merely because a map is loaded.

## Rendering

Draw in layer order: water background, optional depth fill, land fill, optional elevation fill, selected contours, coastline boundary, overlays, tactical track symbols/labels and inspector. User controls: coastline, land fill, elevation, depth, contours; Tactical starts with the coastline and muted flat land/water, Topographic enables elevation display, Bathymetric enables depth display. Enable toggles only once available and indicate missing coverage. Draw visible/cached tiles instead of parsing and projecting the world each frame. Simplified overview or zoom level affects appearance only; it cannot change game state.

## Future gameplay decision scope

- **Surface ships:** entry into a designated game land/obstacle or non-navigable shallow zone creates a grounding/collision game event, stops movement and applies game damage. Distinguish that event from weapons damage; avoid repeated damage merely from remaining in the same stopped contact; recovery/refloating is a separate rule decision. Use authored abstract game obstacles, not general-purpose nautical chart geometry for real navigation. Do not add real draft/under-keel clearance calculations at this stage.
- **Elevation:** gameplay visibility shall be affected through optional, coarse authored terrain visibility zones within the existing abstract scheduled sensor mechanics; no automatic target classification or identification. No topography-dependent aircraft flight restrictions in the initial scope. Aircraft altitude remains a separate GR-002 gameplay decision. Do not implement precise real-world visibility or terrain masking physics.
- **Water depth:** represent authored shallow/deep and restricted game zones, later use them for fictional submarine operating limits and bottom/land collision events. Water depth is not the sole determinant of acoustic behavior. Establish independent scenario-authored acoustic categories/modifiers for abstract sonar rules; no physical propagation, detection range calibration, thermocline, or real submarine depth envelopes in this plan. Leave existing sonar and movement models unchanged until those gameplay rules and acceptance fixtures are agreed.
- **Authority:** the server owns fictional game-zone state, movement consequences and damage; clients own visual preferences only. Apply new gameplay activities in the current legal phase order and preserve side-private event filtering. Keep map pack versioning separate from scenario game-zone versioning. Missing game data must be explicit, not treated as navigable or hostile terrain; old scenarios continue with geography gameplay disabled.

## First delivery

Start with GEO-01 and GEO-02 only: global coastline vector files plus shared spherical geographic geometry, tested coordinate migration, public scenario map metadata and a Qt outline layer. Test with a coastal cartographic fixture and existing open-water scenario, including pan/zoom and reconnection. No new land collision, elevation physics, depth effects, sonar modifiers, or broader combat work in the first delivery; coordinate-derived differences must be separately measured. Confirm scope before advancing to additional stages. GR-006 remains the style reference; create additional rule records when game-zone rules are agreed.
