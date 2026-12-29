# GR-046 — Sea depths

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** [NOAA ETOPO 2022](https://doi.org/10.25921/fd45-gt74), 60 arc-seconds (public domain in the
United States). The rules that use the depth are Harpoon V 3.2.1 and 5.4.

Every place at sea has a depth, in one of 42 bands. They are 5 to 25 m wide in shallow water and
wider further down, and they change at the depths where a rule does: 18, 36, 200, 2,100 and
5,000 m. The file is described in [maps/README.md](../maps/README.md).

## What it decides

| Rule | Depth used |
|---|---|
| How deep a submarine can go ([GR-035](GR-035-submarine-limits-and-collisions.md)) | Shallow end of the band, here and up to 1 nm ahead |
| Shallow water for sonar, 200 m or less ([GR-022](GR-022-sonar-detection.md)) | The shallower of the two places |
| Convergence zones and bottom bounce (GR-022) | The shallowest on the way, looked up every 2 nm or more |
| Whether a towed or variable-depth array fits | Where the ship is |
| Search depth of a torpedo ([GR-025](GR-025-publisher-corrections.md)) | Where it searches |

Except for the first row, a band counts as its middle depth. The rules themselves have not changed.

- **Submarines** come up by themselves when the sea gets shallower, and go back down to the
  ordered depth beyond. The crew reports shoal water up to 2 nm ahead. Where it is too shallow to stay
  submerged, the boat surfaces. Boats of the computer, and boats that follow others, steer round such water.
- **At the start** a boat placed below the sea floor is moved up, and the server log says so.
- **A scenario can set one depth** for the whole sea with `water_depth_m`. That replaces the map.
- **Without the map file** the sea counts as deep, with no convergence zones or bottom bounce.

## On the map

The sea is colored by depth all over the world, in the colors of [GR-006](GR-006-map-palette.md), with labelled depth
lines. The Bathymetric map style shows the most of them. The depth under the mouse is at the bottom left; that of a submarine is in Unit Status.

## Limitations

- One value to the nautical mile: wrecks, pinnacles and narrow channels are missing. **Not for navigation.**
- Depths in fjords and straits narrower than about 2 nm are those of the nearest sea in the data.
- Surface ships run aground only on the coastline ([GR-041](GR-041-grounding.md)), whatever their draught.
- The bottom is soft everywhere unless the scenario says otherwise. Tides are not included.
- The distances of 1 and 2 nm ahead are provisional.

Code: `shared/game_sea_depth.hpp`, `shared/sim/movement.cpp` (`water_at`, `mind_sea_floor`),
`client/v2/BathymetryMapLayer.cpp`. Tests: `tests/test_core.cpp`, `tests/test_geographic_map_layer.cpp`.
