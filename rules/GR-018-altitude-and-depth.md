# GR-018 — Altitude, depth and vertical motion

**Decision date:** December 25, 2026
**Status:** Stages 1–3 implemented; live acceptance pending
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

Checked against Harpoon V sections 3.2.1, 4.5 and 5.2.8. The 12° dive angle reproduces the submarine depth-change table (one to five zones per three-minute turn) between 5 and 30 knots. The periscope band, mast speed limit, 30 m very-low band and the descent-to-climb ratio for helicopters are taken from the rules. Emergency blow and minimum water depth are in [GR-035](GR-035-submarine-limits-and-collisions.md). Not modelled: separate surfacing and submerging time.

## Orders and privacy

An order carries a signed elevation (negative is depth) and an optional mast order. Clients offer presets and an exact value. As GR-009 requires, aircraft altitude is shown in feet; depth is shown in metres. Owners see height or depth, ordered value, rate and limits. Nothing about a contact's height or depth is sent to other sides.

## Stage 2 — altitude effects

- **Horizon:** 2.2 × (√h₁ + √h₂) nm with heights in metres, written as `game_surface_horizon_scale_nm: 8.8` with the 16 m reference height. It is the 4/3-earth radar horizon and agrees with the Harpoon V line-of-sight table (5.2.8) within 6% at the heights tested.
- **Slant range:** radar reach is compared with slant range, so a very high target can be out of reach overhead.
- **Sea-skimmers (30 m or lower):** air-search radar range is reduced by sea clutter for the scenario `sea_state`, doubled for shipboard radars, less the radar's clutter resistance (5.2.9). Surface-search radars see them at one tenth of normal range (5.2.4). Sea clutter against ships is in GR-020.
- **Radar generation:** the rules do not date the generations. Catalogue text is mapped by decade (before 1950 first, 1950s–60s second, 1970s third, 1980s fourth, 1990s fifth, later sixth; unknown third). This mapping is provisional, and since December 28, 2026 only a fallback: records use the line by year in [GR-032](GR-032-estimates.md). The result is stored as `game_attributes.radar_generation`, which takes precedence over the text.
- **Contact height:** only radars catalogued as `3d` or `altitude_information` measure it, with up to 0.3° elevation error (provisional). The measurement expires after 60 s.
- **Masts:** a periscope or mast is a stealthy-sized radar target and cannot be detected above sea state 4 (5.2.2).
- **Missiles:** climb at up to 30° and dive at up to 45°, steeper only when needed to reach the target.

## Stage 3 — depth effects

- **Thermal layer:** `environment.thermal_layer` is `none`, `shallow` (25 m), `moderate` (50 m) or `deep` (100 m). The Layer Modifiers and Detection Range Modifiers tables (5-10, 5-11) scale passive, active and intercept reach. No layer is allowed at sea state 6 or above or under ice, and no deep one in water of 200 m or less.
- **Frequency:** each sonar record lists its bands ([GR-022](GR-022-sonar-detection.md)).
- **Array depth:** a streamed array hangs one band below a submarine, or one band below the layer for a surface ship. Towed and variable-depth arrays are treated as always streamed.
- **Cavitation:** follows speed, depth and noise class from the Cavitation Speeds table (5.4.6.5). An unknown noise class never cavitates. Pump-jets are not in the catalogue and are not modelled.
- **Missile launch:** at 50 m or shallower, and under water only at 3 to 10 knots (Harpoon V 10.3). An order outside that is refused and says so; a boat free to fire waits. Computer captains close at 9.5 knots, not 12, once their missiles reach the target. A boat on the surface is not bound by the speed.
- **Display:** the owner sees the layer depth and a cavitation warning.

## Weapons (with GR-017)

- A missile starts at the height of whatever launches it: an aircraft at its altitude, a ship just above the water. From there it climbs at up to 30° or dives at up to 45° to the height it flies at.
- A SAM climbs to its target. When the record lists `target_altitude_max_m`, a higher target cannot be hit. A launch is refused on height only when the side has measured it, so the refusal never reveals hidden information.
- A torpedo runs at 20 m, or its launch depth if deeper (provisional), then moves to its target's depth. With a thermal layer it first goes to its search depth (GR-025). When the record lists `target_depth_max_m`, a deeper target cannot be acquired.
- A submerged boat fires torpedoes and anti-ship missiles, but no guns, surface-to-air missiles or anti-submarine rockets (GR-017).

## Not yet modelled

Array deployment time and airborne radar altitude-band limits. The sonar modifiers, convergence zones and bottom bounce are in [GR-022](GR-022-sonar-detection.md), the sea floor in [GR-035](GR-035-submarine-limits-and-collisions.md) and grounding in [GR-041](GR-041-grounding.md).
