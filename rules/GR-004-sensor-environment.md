> **Branch policy:** This document is maintained on the `version-2.4` branch only. All code, rules, tests, and documentation changes must target `version-2.4`. Follow [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# GR-004 — Game weather and terrain visibility

> **Changed by [GR-020](GR-020-radar-and-esm-detection.md):** rain is now radar clutter that shortens range by radar generation, and it no longer affects ESM. The radar and ESM columns below are superseded; the visual column is superseded by [GR-021](GR-021-visual-detection.md).

**Date:** 2026-12-17  
**Status:** Implemented; live acceptance pending  
**Issues:** [#7 radar](https://github.com/snigrott/harpoon-mp/issues/7), [#8 ESM](https://github.com/snigrott/harpoon-mp/issues/8)

## Decision

Add optional scenario-authored visibility modifiers to the existing observation phase. The settings are original game balance rules, not calibrated physical propagation, radar attenuation, measured terrain or real geographic line of sight. No equipment database fields, scan schedule, contact lifetime, or weapon mechanics are changed.

### Weather

The scenario-wide rain setting has four initial game categories:

| Rain | Radar detection-probability factor | ESM game envelope factor | Visual range factor (GR-016) |
|---|---:|---:|---:|
| none | 1.00 | 1.00 | 1.00 |
| light | 0.90 | 0.95 | 0.70 |
| moderate | 0.75 | 0.85 | 0.40 |
| heavy | 0.50 | 0.70 | 0.20 |

The radar factor multiplies the per-sweep detection probability after the target passes radar eligibility checks; it does not shrink the nominal radar envelope. The ESM factor continues to scale ESM reach. These are explicitly provisional balancing choices, not frequency-specific loss measurements or real-world propagation data. Existing weather, visibility_nm and sea_state metadata are not interpreted as sensor-performance inputs.

### Terrain

Optional rectangular **game screens** are scenario-authored in local flat-map nautical-mile coordinates. An intersecting surface-to-surface observation path uses the screen's separately authored radar and ESM factors. Boundary touches count, and if multiple screens intersect, the strongest restriction per channel is used rather than stacking all factors. For radar, zero is a hard line-of-sight block (for example, an island); a partial factor reduces the path's effective detection envelope. For ESM, the factor continues to restrict receiver reach. These are abstract playable map obstructions, not imported topography or height-based terrain masking. Air altitude is not yet implemented, so screens do not apply to airborne interactions. Weather is evaluated separately: rain reduces radar detection probability after range/terrain/horizon eligibility, and continues to reduce ESM reach.

### Configuration

Add the following optional object under the scenario's `environment` member (illustrative fictional map only):

```json
{
  "game_sensor_environment": {
    "rain": "moderate",
    "terrain_screens": [
      {
        "min_x_nm": 1,
        "max_x_nm": 2,
        "min_y_nm": -1,
        "max_y_nm": 1,
        "radar_scale": 0,
        "esm_scale": 0
      }
    ]
  }
}
```

Omitted or null game_sensor_environment, or a missing rain or terrain_screens field, defaults to clear conditions or no screens. Bounds must be finite and strictly ordered; factors must be finite numbers between zero and one. Unsupported rain categories or invalid entries fail scenario loading.

## Integration and privacy

- [game_sensor_environment.hpp](../shared/game_sensor_environment.hpp) defines the rules and parser. The existing Simulation loads them on startup and resets them on scenario reload.
- For radar, scenario visibility, partial terrain screens and the existing surface horizon determine eligibility. A zero terrain factor rejects the radar-target pair before a detection result is rolled. Rain multiplies the per-sweep detection probability only after eligibility succeeds. A missed return creates no observation and does not refresh contact evidence.
- For ESM, emission eligibility is still required; rain and terrain continue to filter receiver reach. Previously observed tracks are retained or age per the existing logic. Bearing/fix geometry and classification rules are unchanged.
- Own-platform radar rings follow weather and the horizon ([GR-023](GR-023-range-rings.md)); ESM LOB display lengths continue to reflect weather-adjusted reach. Target-specific terrain restrictions remain server-private. No target-specific environmental debug values are published to clients. Server startup reports the configured scenario-wide rain factors and terrain-screen count.
- Default North Atlantic scenario explicitly uses moderate rain and no screens for live acceptance testing. Set `rain` to `none` to restore the clear-weather baseline. Scenarios without the game sensor environment setting continue to default to clear. No scenario map rendering or live weather feed is added.

## Planned regional weather and map data (not implemented)

For the initial acceptance milestone, keep the existing global rain category as the scenario-wide default. Small scenarios can use a uniform preset; a large ocean scenario should normally use clear global conditions and optional static regional weather areas once supported. The proposed next iteration adds closed latitude/longitude polygons with a rain category. For simplicity, use the observing unit's local region (receiver for ESM), with the global default outside areas, strongest overlapping category, and inclusive edges. This is a proposed game rule, not atmospheric propagation. Weather overlays may be visible on the tactical map; moving or live weather is deferred.

Coastline vector polylines are a separate map-data work item: use standard geographic coordinates, explicit axis order and CRS, attributed data, and the same map transform as the tactical plot. Open polylines do not establish filled land areas or terrain elevations and must not be automatically substituted for the existing abstract game screens. See the [punch list](../docs/HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md) for scope and acceptance.

## Acceptance

Core regressions cover valid/invalid config, reload reset, game-screen boundaries and overlap, both sensor channels, weather-adjusted nominal display, new observation restrictions, retained contact identity, ESM live/held state and air-domain separation. Full client/server build and live scenario acceptance remain pending. Physical environmental-model validation, real terrain/elevation, moving weather cells, clutter and aircraft-altitude rules remain out of scope for this original gameplay implementation.
