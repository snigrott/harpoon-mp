> **Branch policy:** This document is maintained on the `version-2.4` branch only. All code, rules, tests, and documentation changes must target `version-2.4`. Follow [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# GR-003 — Standard ship class game antenna heights

**Date:** 2026-12-17  
**Status:** Implemented; live acceptance pending  
**Issue:** [#7](https://github.com/snigrott/harpoon-mp/issues/7)

Use one provisional game antenna height per broad ship type until more precise game-design data are available. Values below are synthetic game metres, not measured antenna installations or operationally calibrated values. Overlapping classes are intentional. Published overall air draft is a comparison only, not the antenna height. No specific ship or sensor measurements are inferred from air draft. The December 17 sensitivity review compared the original class values with uniform +10 m and +15 m game variants. The +10 m option for frigate through aircraft carrier is selected as the less aggressive gameplay increase; the other classes remain unchanged. This is a tuning decision, not a fit to typical real military detection ranges: no comparable class-wide measured data were established.

| Group | Ship class | Category key | Default game height (m) | Published overall air draft context (m) |
|---|---|---|---:|---|
| Military | Patrol craft | patrol_craft | 9 | Not established |
| Military | Corvette | corvette | 12 | Not established |
| Military | Frigate | frigate | 26 | Not established |
| Military | Destroyer | destroyer | 30 | Not established |
| Military | Cruiser | cruiser | 30 | Not established |
| Military | Battleship | battleship | 35 | 40–53 (historical examples) |
| Military | Amphibious assault ship | amphibious_assault | 40 | 55 (planning example) |
| Military | Aircraft carrier | aircraft_carrier | 46 | 59–66 (selected examples) |
| Civilian | Fishing craft | fishing_craft | 9 | Not established |
| Civilian | Small merchant | small_merchant | 12 | Not established |
| Civilian | Ferry | ferry | 16 | Not established |
| Civilian | General cargo | general_cargo | 20 | 27–60 |
| Civilian | Refrigerated cargo | reefer | 20 | 30–43 |
| Civilian | Bulk carrier | bulk_carrier | 25 | 32–63 |
| Civilian | Product/chemical tanker | product_tanker | 20 | 28–48 |
| Civilian | Crude oil tanker | crude_tanker | 25 | 47–64 |
| Civilian | LPG carrier | lpg_carrier | 20 | 24–55 |
| Civilian | LNG carrier | lng_carrier | 25 | 45–68 |
| Civilian | Roll-on/roll-off cargo | roro | 25 | 33–53 |
| Civilian | Vehicle carrier | vehicle_carrier | 25 | 40–49 |
| Civilian | Container ship | container_ship | 25 | 43–55 (Panamax/smaller) |
| Civilian | Large container ship | large_container_ship | 36 | 54–76 (post-Panamax) |
| Civilian | Cruise ship | cruise_ship | 36 | 58–70 |

Civilian air drafts are representative port-design values across vessel sizes from PIANC WG 235, *Ship Dimensions and Data for Design of Marine Infrastructure*, Appendix A; not fleet minima/maxima or antenna positions. Public Janes Fighting Ships information does not establish class-wide antenna heights. Historical naval examples and planning heights are contextual only.

## Implementation and ownership

- Numerical values live in [database/game_horizon_classes.json](../database/game_horizon_classes.json) and are read on scenario load by [shared/game_horizon.hpp](../shared/game_horizon.hpp). The file must contain every supported class key with a finite, nonnegative numeric height. The four legacy values remain fixed to preserve override behavior. Missing or invalid catalogs fail scenario loading with a diagnostic.
- Assign the class key once in each ship JSON's `game_attributes.game_horizon_category`; do not duplicate the numeric value in ship or sensor records. The current six ship records select frigate (two), cruiser, battleship, crude tanker, and large container ship.
- An explicit scenario category override wins; missing ship category defaults to standard (16 game m). Invalid and retired input handling is unchanged.
- Every attached radar on a ship inherits the effective platform value through its owning Entity when the existing surface visibility evaluation runs. No per-sensor data change or duplicated runtime field is needed. ESM, sonar, air-domain behavior and aircraft altitude are unaffected.
- The existing normalized gameplay horizon and scenario scale remain unchanged; this is not physical radar propagation calibration. Existing scenarios may see changed gameplay for the newly assigned categories. Use an explicit legacy override where needed; frigate previously used standard, battleship previously used high. Other previous class-specific values are documented in repository history.
- Regression coverage checks category parsing, catalog values, validation, compatibility and loading/override precedence. Live acceptance remains pending.
