# Harpoon MP 2.4 (development)

Harpoon MP is a multiplayer naval combat simulation.

<img width="803" height="427" alt="Screenshot 2026-12-15 at 03 14 23" src="https://github.com/user-attachments/assets/d51d371f-4434-4e0d-8e93-c13ed0a081a5" />

## Project status

The `version-2.4` branch is the active geographic and SI development branch. `version-2.3` remains the preserved baseline; its release acceptance is tracked separately. `version-2.2` is retained for final closure validation and historical reference. Current combat-model fidelity work is tracked in `docs/HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md` and GitHub issues #4–#9. The former Harpoon MP 2.1 roadmap is superseded and should be treated as historical context only.

As of December 15, 2026, the side-owned contact architecture is in final live validation for Issue #4. BLUE/RED ESM acquisition/loss, two-receiver fixes, launch events, safe contact designators and reliable event delivery have been verified in client/server logs. The December 17 GR-005 follow-up supersedes the earlier mixed-source label and palette behavior: primary radar tracks suppress ESM geometry on the map, while the inspector retains ESM status. Protocol v4 requires rebuilding the server and client together; live visual acceptance remains pending. The Standard Missile is now shown in the FFG-7 inventory as carried but unavailable for surface combat. See the [combat-model punch list](docs/HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md) for exact acceptance gates and remaining work. Sensor functions, scan timing and Harpoon V tracking-turn fidelity remain #7/#8 work and must not be treated as completed.

See the [scenario JSON reference](docs/SCENARIO_JSON_REFERENCE.md) for accepted fields and units.

For the detailed transition scope see [Development Plan 2.3](docs/DEVELOPMENT_PLAN_2.3.md). Do not close Issue #4 or tag a 2.2/2.3 release before the agreed CI and live-validation gates.

## 2.4 migration

[GR-009 — Measurement standards](rules/GR-009-measurement-units.md) defines SI as the target internal standard. Scenario schema 1.1 prefers readable maritime authoring units and supports explicit SI alternatives with a compatibility adapter to the existing version-5 wire format and legacy runtime. Platform movement calculations now use a shared SI helper. This is the first increment, not yet full runtime conversion. See [2.4 migration plan](docs/IMPLEMENTATION_ROADMAP_2.4.md) and [codebase audit](docs/CODEBASE_AUDIT_2.4.md).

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

A successful build or scenario startup does not by itself prove Harpoon V combat-rule correctness. Current implementation priority is: finish the outstanding #4 visual/release checks; address #10 opaque contact handles; implement #7 radar function/scan timing/geometry and #8 ESM fidelity; then #5 missile seekers, #6 countermeasures, and #9 point defense. The current branch is a development line, not a released 2.3.0.

Radar classification must be evidence driven. A measured speed may support a domain assessment, but speed alone must not convert a CONTACT into a SKUNK or BOGEY. The radar's modeled function and detection geometry must first make the observation legitimate. For example, AN/SPS-49 is an air-search radar and must not be treated as a 250 nmi surface-search set, while AN/SPS-55 is a surface-search/navigation radar.

New combat behavior should be data-driven and reusable across platforms rather than implemented as ship-specific special cases.

## Game logic and rules reference

See [rules/](rules/README.md) for versioned gameplay decisions, data ownership, rationale and acceptance status. [GR-004](rules/GR-004-sensor-environment.md) documents optional scenario-authored game rain and terrain effects on radar and ESM.

**Network compatibility:** Development branch 2.4 protocol v6 requires rebuilding server and clients together (2.3/v5 is incompatible); radar mode orders are separate from live emission state (see [GR-008](rules/GR-008-radar-emcon-control.md)).
