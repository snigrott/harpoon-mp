> **Branch policy:** This document is maintained on the `version-2.4` branch only. All code, rules, tests, and documentation changes must target `version-2.4`. Follow [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# GR-009 — Measurement units and conversion standards

**Date:** 2026-12-17  
**Status:** Adopted; first 2.4 increment implemented; runtime migration incomplete

## Decision

Use SI as the authoritative internal measurement system for new code. Geographic
coordinates are WGS 84 decimal degrees (GR-007), not SI linear coordinates.
Linear quantities and calculations must use explicitly identified units.

| Quantity | Authoritative unit | Default presentation |
|---|---|---|
| Local position, distance, dimensions, height, depth | metres (m) | NM for horizontal maritime distance; metres for dimensions and depth |
| Speed | metres/second (m/s) | knots |
| Acceleration | metres/second² | as appropriate |
| Mass | kilograms | kilograms or metric tonnes |
| Simulation time | seconds | seconds/minutes/hours |
| Calculation angles | radians | degrees for heading, bearing and course |
| Temperature | kelvin | Celsius |
| Pressure | pascals | hectopascals |
| Frequency | hertz | scaled frequency units |
| Aircraft altitude | metres, explicit vertical reference | feet by default |
| Damage points | original game-defined points | DP |

Use exact conversion definitions: 1 NM = 1852 m, 1 knot = 1852/3600 m/s,
1 ft = 0.3048 m, 1 metric tonne = 1000 kg. Do not round internal state
for display. Names identify units; never silently reinterpret values.

## 2.4 first implementation

- `shared/units.hpp` owns conversions and a generic SI flat-map position update.
- `shared/scenario_units.hpp` supports schema 1.1 with preferred maritime authoring fields or alternative SI fields `x_m`,
  `y_m`, `speed_mps`, `visibility_m`, `game_surface_horizon_scale_m`,
  `game_radar_visibility_limit_m`, and terrain screen bounds
  `min_x_m`, `max_x_m`, `min_y_m`, `max_y_m`. Schema 1.0 remains supported.
  Geographic positions remain latitude/longitude. Mixing coordinate
  representations or duplicate SI/legacy aliases is rejected.
- Default scenario prefers conventional authoring units; equivalent SI and original 2.3
  scenarios are retained as regression fixtures. Only an in-memory compatibility copy is
  translated to the old runtime representation; source JSON is not rewritten.
- Ordinary platform movement now calls a metres/radians/m/s/seconds helper,
  adapting to the existing flat-map storage at the boundary.
- Retain protocol v5, existing client displays and source catalog values during
  this increment. This is not an assertion that all runtime state is SI.

See [scenario JSON reference](../docs/SCENARIO_JSON_REFERENCE.md) for field-level authoring and validation.

## Remaining migration and acceptance

Before removing the compatibility adapter, convert the complete coupled
distance/position/speed runtime contract and associated game constants in
coordinated, independently tested changes. Preserve existing fictional gameplay
values and source provenance; one conversion only at each boundary. Do not
change game mechanics or calibrate real-world equipment as a consequence of
renaming units. Update the wire version atomically with clients, server, logs
and tests. Validate equivalence against legacy scenarios before proceeding to
spherical geographic calculations. See [2.4 roadmap](../docs/IMPLEMENTATION_ROADMAP_2.4.md).
