# Harpoon MP 2.4 (development)

> **ACTIVE DEVELOPMENT — `version-2.4` ONLY.** All code, tests, rules, issues, and documentation changes must be based on and committed to `version-2.4`. Do not use `version-2.3` or any other branch as a development baseline. See [Development Workflow](docs/DEVELOPMENT_WORKFLOW.md).

Harpoon MP is a multiplayer naval combat simulation.

<img width="803" height="427" alt="Screenshot 2026-12-15 at 03 14 23" src="https://github.com/user-attachments/assets/d51d371f-4434-4e0d-8e93-c13ed0a081a5" />

## Project status

The `version-2.4` branch is the **sole active development branch and authoritative project baseline**. The prior `version-2.3` work is preserved for historical reference only; do not make changes there or use it as a source for current implementation decisions. Other versioned branches and documents are historical unless explicitly designated otherwise in the 2.4 roadmap. Current work is tracked in `docs/HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md`, the 2.4 roadmap, and GitHub issues #4–#18. The former Harpoon MP 2.1 roadmap is superseded and should be treated as historical context only.

The side-owned contact model, opaque handles, ordered game loop and radar baseline are complete. [Passive ESM rules](rules/GR-011-passive-esm.md) cover receiver tiers, emission profiles, horizon limits, measured bearings and radar handoffs. Current network protocol is v12. The FFG-7 Standard Missile remains unavailable for surface combat.

See the [scenario JSON reference](docs/SCENARIO_JSON_REFERENCE.md) for accepted fields and units.

For current work sequencing, use the [2.4 implementation roadmap](docs/IMPLEMENTATION_ROADMAP_2.4.md), the [master combat-model punch list](docs/HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md), and the [development workflow](docs/DEVELOPMENT_WORKFLOW.md). Documents labeled 2.2 or 2.3 are historical context only.

## Current assessment — December 19, 2026

**Active baseline:** `version-2.4` only. Last owner-validated runtime commit: [4bfe358](https://github.com/snigrott/harpoon-mp/commit/4bfe358336f2b9cb387e04174ffb60afc6446bcd). All older versions and dated implementation notes are historical, not current acceptance evidence.

### Accepted stabilization

The project owner confirmed all eleven checks: matched server/client rebuild; BLUE/RED missile movement; God mode missile movement; missile diagnostics; passive radar rings hidden; active rings and individual overrides; three-side EMCON; map label backgrounds; contact smoothing; six CTest suites; Debian 13 and macOS CI. These are owner-reported results, not independently rerun in this documentation review.

### Current work and next gates

| Workstream | Status / next gate |
|---|---|
| JSON loading, ordered tick, staged orders, side-owned pictures | Implemented baseline |
| EMCON and diagnostic display (#18) | Owner-accepted stabilization |
| RADAR (#7 / GR-012) | Baseline implemented; specialized acceptance and provisional model validation remain |
| ESM (#8) | Independent observations and custody implemented; remaining dedicated acceptance open |
| SONAR (GR-013) | Initial runtime and regression coverage present; functional acceptance open |
| Contact processing (GR-014 / #14) | Separate internal phases present; classification/PID and boundary validation remain |
| Deterministic replay (#11/#16) | Open; simulation core still contains independently seeded random generators |
| SI migration | Partial; complete coordinated runtime/wire conversion |
| Remaining game mechanics (#5/#6/#9) | Open; retain existing issue-specific requirements |
| Geographic layers | Deferred until sensor/contact backlog is complete |
| Asynchronous multiplayer (#15) | Open; persistence, decision windows and notifications |
| Integrated acceptance (#16) | Open; final cross-platform and mode-parity gate |

Next: finish outstanding RADAR/ESM acceptance, basic SONAR, then classification/PID and deterministic replay. Preserve the existing scoped acceptance criteria; the stabilization pass does not certify every specialized sensor or game-mechanics requirement. The current assessment is a partial static review of the simulation core, core tests, CMake and issue tracker, not an exhaustive source audit.

## 2.4 migration

[GR-009 — Measurement standards](rules/GR-009-measurement-units.md) defines SI as the target internal standard. Scenario schema 1.1 prefers readable maritime authoring units and supports explicit SI alternatives with a compatibility adapter to the legacy maritime-unit runtime and current wire format. Platform movement calculations now use a shared SI helper. This is the first increment, not yet full runtime conversion. See [2.4 migration plan](docs/IMPLEMENTATION_ROADMAP_2.4.md) and [codebase audit](docs/CODEBASE_AUDIT_2.4.md).

## Data layout

- `scenarios/*.json` contains scenario identity, map/environment data, sides, units, navigation state, and EMCON settings.
- `database/ships/*.json` contains ship definitions keyed by `ship_id`.
- `database/game_horizon_classes.json` contains the shared provisional class-height table referenced by ship records and validated at scenario load. See [GR-003](rules/GR-003-ship-class-heights.md).
- `database/sensors/*.json` contains sensor reference definitions.
- `database/weapons/*.json` contains weapon definitions.
- `database/schemas/*.schema.json` contains JSON schemas for reference data.

The server loads the scenario JSON directly and resolves each scenario unit's `ship_id` against `database/ships`.

## Building

See [Building Harpoon MP](docs/BUILDING.md) for the complete dependency list, Linux and macOS installation commands, build/test instructions, and troubleshooting.

Quick build after dependencies are installed:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

## Map palette

The Qt client uses `config/map_palette.json` for map colors. Select **View > Map Style** (Tactical, Topographic or Bathymetric); edit the JSON and choose **View > Reload Map Palette** or restart the client. The open-ocean plot uses the selected style’s water color; actual land, elevation and depth layers are pending geographic data. See [GR-006](rules/GR-006-map-palette.md) for the adopted JOG/DTED/CADRG, IHO and symbology design references, defaults and validation.

The separate [geographic map implementation plan](docs/GEOGRAPHIC_MAP_IMPLEMENTATION_PLAN.md) stages the global vector basemap, optional elevation/depth display packs and future fictional environmental gameplay without changing the combat punch list.

## Running

See [Running Harpoon MP](docs/RUNNING.md) for server/client command-line options, local and remote multiplayer startup examples, process cleanup commands, and a complete server + Blue + Red launch sequence.

## Combat-model development

Current priority is remaining RADAR/ESM acceptance, basic SONAR acceptance, then #14 classification. Coastline work is deferred until the sensor backlog is complete. See the [master punch list](docs/HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md).

Radar classification must be evidence driven. A measured speed may support a domain assessment, but speed alone must not convert a CONTACT into a SKUNK or BOGEY. The radar's modeled function and detection geometry must first make the observation legitimate. For example, AN/SPS-49 is an air-search radar and must not be treated as a 250 nmi surface-search set, while AN/SPS-55 is a surface-search/navigation radar.

New combat behavior should be data-driven and reusable across platforms rather than implemented as ship-specific special cases.

## Game logic and rules reference

See [rules/](rules/README.md) for versioned gameplay decisions, data ownership, rationale and acceptance status. [GR-004](rules/GR-004-sensor-environment.md) documents optional scenario-authored game rain and terrain effects on radar and ESM.

**Network compatibility:** Development branch 2.4 protocol v12 requires rebuilding server and clients together; ship-level EMCON orders use **Active**, **Passive**, and **Intermittent**, while **Mixed** is a derived display state. Individual sensor overrides remain independent until the next ship-level EMCON order (see [GR-008](rules/GR-008-radar-emcon-control.md)).
