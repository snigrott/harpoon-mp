# GR-017 — Altitude, depth and vertical motion

**Decision date:** December 25, 2026
**Status:** Stage 1 implemented (motion and orders); live acceptance pending
**Branch:** `version-2.5`
**Extends:** GR-002

## Decision

Altitude and depth are continuous, in metres from mean sea level, and change in real time under physical limits. Discrete bands are not stored. A rule that needs a band derives it.

| Quantity | Aircraft | Submarine |
|---|---|---|
| Limits | 15 m to `max_altitude_ft` (default 3000 m) | Surface to `max_depth_m` (default 300 m) |
| Vertical speed | `climb_rate_mps` (default 7 m/s); descent is 1.5 times it | Forward speed × sin 12°, from 0.3 m/s (ballast) to 4.5 m/s |
| Vertical acceleration | 2 m/s² | 0.1 m/s² (about 1° of pitch per second at speed) |

The unit accelerates to its vertical speed and brakes to level off exactly at the ordered height or depth. An order outside the limits is held at the limit. Values other than catalogue limits are provisional game values.

Catalogue depths: the Improved Los Angeles uses 290 m (950 ft), the operating depth given in Tyler, *Running Critical* (1986); other published figures range from 200 m to 450 m. The Victor III value, 400 m, is provisional and has no confirmed source.

## Submarine states

The operating domain follows from depth: surfaced above 3 m, periscope depth to 25 m, submerged below that. The periscope preset is 18 m. A mast can be raised only at periscope depth and at 15 knots or less, is needed there for radar and ESM, and is lowered automatically on leaving it.

Scenarios may set `depth_m`. If they set only `operating_domain`, a submerged boat starts at 60 m. Nothing moves vertically until it is ordered to.

## Rulebook basis

Checked against Harpoon V sections 3.2.1, 4.5 and 5.2.8. The 12° dive angle reproduces the submarine depth-change table (one to five zones per three-minute turn) between 5 and 30 knots. The periscope band, mast speed limit, 30 m very-low band and the descent-to-climb ratio for helicopters are taken from the rules. Not modelled: separate surfacing and submerging time, emergency blow, minimum water depth.

## Orders and privacy

An order carries a signed elevation (negative is depth) and an optional mast order. Clients offer presets and an exact value. As GR-009 requires, aircraft altitude is shown in feet; depth is shown in metres. Owners see height or depth, ordered value, rate and limits. Nothing about a contact's height or depth is sent to other sides.

## Next stages

2. True 4/3-earth horizon, slant range, low-altitude clutter, contact height from 3D radars, missile climb and descent.
3. Thermal layer, array depth, cavitation from speed and depth, weapon depth limits.
4. Sea floor, convergence zones and bottom bounce.
