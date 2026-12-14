# Harpoon MP 2.1 — Development Plan

**Project baseline:** Harpoon MP 2.1  
**Active development branch:** `version-2.1`  
**Status:** SQLite source catalog established for the starter Perry/Krivak scenario; sensor behavior implementation has not yet started.  
**Authoritative scope:** This document is the technical roadmap for the 2.1 development line. GitHub issue [#2](https://github.com/snigrott/harpoon-mp/issues/2) is the progress tracker.

## Project direction

Harpoon MP 2.1 is the continuation of the existing Harpoon-inspired naval simulation. The goal is to retain Harpoon's approachable operational gameplay while improving the simulation where it materially improves fidelity and player decisions. The platform and equipment data is being reverse-engineered from online CMO-related sources and assembled by the project owner into the structured format already supplied to this project. There is no local CMO installation or verified `DB3000.db3` file. That supplied format and assembled dataset—not an assumed native DB3000 schema—are the immediate input contract for Harpoon MP 2.1. Preserve source record identifiers and relationships when present, and retain provenance for merged values. Do not claim native DB3000 compatibility or invent undocumented table/column definitions.

Qt 6 is the current desktop UI technology. It is not the project identity or version name. Server, client, shared simulation code, protocol, tests, data, and documentation developed on this branch are all part of Harpoon MP 2.1.

## Working rules

1. Work only on the `version-2.1` branch for this development line.
2. Treat this plan as the source of truth for implementation order, acceptance criteria, and status.
3. Update this plan and the linked GitHub tracking issue whenever a step changes status or scope.
4. Treat the owner's supplied structured data format and assembled platform/equipment records as the current data input contract. These records are reverse-engineered/compiled from online sources, not verified extracts from a native CMO database. Preserve original source identifiers, relationships, variants, and per-field provenance where supplied. Do not invent missing values or undocumented schema details.
5. Distinguish source-derived Harpoon rules, CMO database values, and simulation approximations in both code and documentation.
6. Preserve the Harpoon-style play experience. Add complexity only where it supports meaningful detection, classification, identification, tracking, command, or engagement decisions.
7. Do not claim a build or test passed unless it was actually run. Record the exact commands and outcomes.
8. Make incremental commits with focused changes and regression tests.

## Current baseline and known limitations

The current branch was forked from the previous Version 2 Qt GUI development line at commit `a2a54ace133bc9b36f54c0ae2dcf732a581727e8`.

The server now opens `database/harpoon.db3` by default and loads the supplied ship, weapon, and sensor source catalogs. The starter database also contains a separate temporary `harpoon_runtime_profiles` table/view preserving the existing test engagement. The combat engine still uses that temporary profile for its two weapon slots, gun, and generic detection settings; the new mount/sensor catalogs are loaded but are not yet authoritative in combat. The supplied dataset is a merged, reverse-engineered compilation from online sources; it is not a verified native CMO database export. Radar and ESM behavior are still simplified and are not a complete Harpoon V sensor model. In particular, the current scenario includes a deliberately generous ESM test envelope and provisional ESM bearing/ellipse presentation. Current weapon release behavior for ESM cues is an interim approximation and must be reconciled with the planned fire-control model.

The current code has a Qt 6 Widgets client, an authoritative simulation server, ENet networking, SQLite scenario persistence, shared simulation code, and core tests. Qt remains the current GUI toolkit, but the implementation is referred to as 2.1.

## Implementation sequence

### 0. Establish the 2.1 project baseline
**Status:** Complete.

- [x] Create the `version-2.1` branch from the latest Version 2 development head.
- [x] Consolidate the project overview and build instructions into the root README.
- [x] Make this plan the canonical technical roadmap.
- [x] Create and link the GitHub tracking issue (#2).
- [x] Retire the old Qt/GUI-named pull request as the active development path (PR #1 closed; PR #3 is the new 2.1 baseline).
- [x] Ensure future commits and PRs identify the work as Harpoon MP 2.1.

**Acceptance:** A new contributor can identify the active branch, project scope, build instructions, current limitations, and next implementation step without consulting the old conversation.

### 1. Establish the supplied-data contract and platform/sensor model
**Status:** Partially complete — source mapping, JSON importer, SQLite schema/database, and automatic catalog loading are implemented; build/test execution and broader source validation remain.

- [x] Inspect and document the supplied sample structure for platform and weapon records; see [OWNER_DATA_TO_HARPOON_MAPPING.md](OWNER_DATA_TO_HARPOON_MAPPING.md). This documents the observed sample contract, not every record family in the complete dataset.
- [x] Inventory Perry Long Hull (source record ID 2104), Krivak I / Project 1135 (source record ID 1842), and the 14 weapon definitions referenced by those records.
- [x] Produce the initial field/relationship mapping and distinguish safe candidate mappings from fields that remain source-only or need unit/rules verification. Mapping into the current runtime is not implemented yet.
- [ ] Preserve source record IDs and relationships where supplied. Record the online source/provenance and confidence or conflict notes for merged values wherever available.
- [ ] Keep equipment inventory distinct from mount capacity and magazine quantity; do not add or merge quantities without a source-supported rule.
- [x] Add a focused JSON import layer for the fields currently needed: platform identity, maximum speed, damage points, installed sensor fits, mount instances and their weapon loads, magazine stock, and selected weapon performance/guidance/warhead fields. Unused source attributes are intentionally not imported.
- [x] Add importer tests for typed weapon references, repeated mount definitions with distinct component IDs, separate mount and magazine quantities, weapon warhead values, and unresolved weapon references.
- [x] Integrate the source platform, weapon, and sensor records into automatic SQLite startup loading. Runtime profile values remain separate from source records until their rule mappings are replaced.
- [ ] Document missing, conflicting, or unverified values as such; do not fabricate substitutes. Add Harpoon-specific derived values only in a separate rules/calculation layer with documented provenance.
- [ ] Treat native DB3000 table names, columns, and relationships as unknown unless independently established by reliable source material; do not claim the project reads `DB3000.db3`.

**Acceptance:** The focused importer and SQLite builder preserve selected fields and references. Runtime startup reads the new normalized source catalog. The current combat behavior still uses a separate transitional scenario profile; full scenario acceptance is not yet met.

### 2. Import and validate the initial assembled vessel data
**Status:** Partially complete — starter SQLite catalog created; build/test and full provenance validation remain.

- [x] Import Perry Long Hull (2104) and Krivak I / Project 1135 (1842) into `ships`.
- [x] Import all 14 weapon definitions into `weapons`, including their source JSON and normalized range/guidance/warhead fields.
- [x] Create `sensors` and import 14 unique sensor IDs plus 15 installed sensor fits in `ship_sensors`.
- [x] Preserve 16 installed mount instances, 19 mount weapon-load rows, 4 magazine records, and 4 magazine stock rows separately.
- [x] Add foreign-key validation in the database builder and runtime catalog tests.
- [ ] Run CMake build and CTest against the committed `database/harpoon.db3`.
- [ ] Validate the reconstructed Krivak source fixture against the owner's original record and confirm the complete Perry/weapon input files are the intended versions.
- [ ] Add per-field provenance and explicit unit conventions where the assembled dataset supports them.

**Acceptance:** Scenario startup reads the starter ship and equipment catalogs from SQLite. Build and tests pass, and the imported source records are reconciled with the owner's source files.

### 3. Implement target signatures and active radar detection
**Status:** Not started.

- [ ] Define target signature categories and the data needed to represent them.
- [ ] Represent radar capabilities by actual sensor fit and radar role (surface search, air search, 3D, fire-control, navigation, etc.).
- [ ] Use sensor-specific detection capability against target signature, not one generic radar radius.
- [ ] Ensure a radar intended for air search is not automatically treated as a surface-search sensor.
- [ ] Model detection as a sensor observation with range/bearing and uncertainty appropriate to the current fidelity target.
- [ ] Apply radar emission state, scan/coverage constraints, and any supported environmental modifiers.

**Acceptance:** Radar detection is driven by the observing platform's fitted sensor and the target's signature. Different target sizes and radar types produce different detection outcomes.

### 4. Implement radar horizon and environmental limits
**Status:** Not started.

- [ ] Add antenna/sensor height and target height or target category data.
- [ ] Implement the agreed radar-horizon calculation or a documented Harpoon-table approximation.
- [ ] Cap radar detection by both sensor capability and radar horizon.
- [ ] Add sea state, weather, clutter, ducting, and land masking only to the extent supported by available data and chosen game fidelity.
- [ ] Make units and conversion boundaries explicit and test them.

**Acceptance:** A sensor cannot detect a surface target beyond its effective horizon merely because its instrumented range is greater. Tests cover representative small/medium/large surface targets and differing antenna heights.

### 5. Implement passive ESM/ES detection and emitter behavior
**Status:** Not started.

- [ ] Detect electromagnetic emissions only when the target is actually transmitting.
- [ ] Model the emitter's actual radar/radio type and emission schedule/state.
- [ ] Represent ESM receiver generation/capability and the relevant emitter characteristics.
- [ ] Implement a documented detection-range method using effective horizon and supported generation/emitter modifiers.
- [ ] Add detection probability and scan timing where appropriate to the selected rules fidelity.
- [ ] Publish bearing-only observations for passive detections; do not leak exact position, range, course, or speed.
- [ ] Add bearing uncertainty and retain source/emitter classification separately from platform identification.
- [ ] Support continuous, silent, and intermittent emission behavior and player-facing EMCON controls when the model is ready.

**Acceptance:** Silent targets are not detected by ESM. Active emitters can be detected passively with bearing-only information and without revealing their true platform identity unless the available emitter evidence justifies it.

### 6. Implement progressive classification and identification
**Status:** Not started.

- [ ] Separate detection, emitter classification, contact classification, and platform identification in the data model and UI.
- [ ] Track confidence/quality and the evidence supporting each classification.
- [ ] Do not infer platform nationality or class merely from a generic ESM detection.
- [ ] Allow classification/identification to improve as observations accumulate or additional sensors contribute.
- [ ] Keep unknown and ambiguous contacts genuinely unknown until evidence supports a better result.
- [ ] Define visual identification behavior and any optional simplified/realistic mode.

**Acceptance:** UI labels reflect the quality and source of the information actually available to the side, not hidden scenario truth.

### 7. Implement contact history and multi-observation tracking
**Status:** Not started.

- [ ] Preserve last known radar-quality position after sensor loss without presenting it as current.
- [ ] Preserve bearing-only ESM history without inventing an exact position.
- [ ] Maintain track age, source sensor, confidence, and last observation time.
- [ ] Evaluate successive bearings and multiple receivers for optional emitter location/triangulation.
- [ ] Ensure destroyed, lost, stale, and current contacts remain distinct states.

**Acceptance:** Contact history does not erase better prior information, leak hidden truth, or confuse lost tracks with destroyed targets.

### 8. Implement time-based fire-control solutions and passive RF engagement
**Status:** Not started.

- [ ] Represent fire-control solution quality separately from detection and classification.
- [ ] Accumulate solution quality over time and observations.
- [ ] Apply different information requirements to active range-resolved tracks and passive bearing-only cues.
- [ ] Define WCS HOLD/TIGHT/FREE behavior against the solution model, not a shortcut based on contact type.
- [ ] Permit passive RF weapon employment only when the weapon and fire-control solution support it.
- [ ] Model bearing-cued launch/search and seeker acquisition limits to the agreed game fidelity; do not silently use the target's hidden exact position as if known to the firing unit.
- [ ] Ensure manual and autonomous engagement use the same authoritative validation rules.

**Acceptance:** A passive cue can support only those engagements allowed by the modeled weapon and solution quality. Weapon release does not imply that the missile has magically acquired an exact target location.

### 9. Validate against Harpoon-style scenarios
**Status:** Not started.

- [ ] Build focused tests for silent, continuously emitting, and intermittent emitters.
- [ ] Test active radar detection at and beyond sensor range and radar horizon.
- [ ] Test small/medium/large surface target signatures.
- [ ] Test detection versus classification versus identification.
- [ ] Test stale/lost/destroyed contact history.
- [ ] Test fire-control solution progression and WCS HOLD/TIGHT/FREE behavior.
- [ ] Test passive and active weapon employment, including seeker/search failure cases where modeled.
- [ ] Run core tests, build server and client, and conduct a two-client scenario test.

**Acceptance:** Regression tests demonstrate the intended rules and the build/runtime results are recorded in the repository.

### 10. Documentation, cleanup, and release readiness
**Status:** Not started.

- [ ] Update architecture, data-format, sensor-model, and player documentation.
- [ ] Remove obsolete hardcoded sample sensor/weapon logic after replacement is verified.
- [ ] Remove contradictory or stale README statements.
- [ ] Document any intentional simplifications versus Harpoon V and identify their source.
- [ ] Verify clean build instructions for macOS and Debian.
- [ ] Tag or otherwise identify a 2.1 milestone only after agreed acceptance criteria are met.

**Acceptance:** Documentation matches implemented behavior; no known legacy shortcut is described as a completed Harpoon rule.

## Data-source and schema reference

The source inventory, inspector-confirmed sensor and aircraft fields/relationships, field semantics, abbreviated logical domain schema, provenance requirements, evidence limits, and sample inspection are documented in [docs/DATA_SOURCES_AND_SCHEMA.md](DATA_SOURCES_AND_SCHEMA.md). The initial owner-data-to-Harpoon field mapping is in [docs/OWNER_DATA_TO_HARPOON_MAPPING.md](OWNER_DATA_TO_HARPOON_MAPPING.md). This is a project-level logical model, not a claim about CMO's complete physical database schema. The actual owner-supplied files must still be inspected before the importer contract is finalized.

## Source and rules references

The implementation must keep three categories separate:

1. **Harpoon rules:** Use the latest accessible Harpoon V rules and official errata as the gameplay reference. Where the full current printing is unavailable, record the exact printing consulted and do not imply the older accessible text is the current complete text.
2. **Assembled CMO-derived data:** Use the project owner's structured dataset, compiled from online sources, as the current source for platform/equipment records. Preserve source IDs, relationships, variant identity, and provenance where available. This is not a verified `DB3000.db3` extract, and native DB3000 schema compatibility must not be claimed without evidence.
3. **Harpoon MP 2.1 design choices:** Record deliberate simplifications and approximations explicitly. Do not attribute them to Harpoon or CMO.

## Progress log

- 2026-12-13: Created the `version-2.1` development line from the previous Version 2 branch. Consolidated the root README, removed the separate `README-V2.md`, created this roadmap and tracking issue #2, closed superseded PR #1, and opened draft PR #3. Sensor architecture and rules review completed at planning level. Data-source clarification: the owner does not have CMO installed or a `DB3000.db3` file. Platform/equipment data is reverse-engineered from online sources and merged into the structured format the owner supplied. The implementation will consume that supplied format; native DB3000 schema details remain unverified.


- 2026-12-13: Inspected the supplied Perry Long Hull (2104) and Krivak I (1842) platform records and the weapon lookup containing all 14 referenced weapon definitions. Added the initial source-to-Harpoon mapping document. Confirmed that installed fits are embedded in platform records, weapon definitions are separate, repeated component IDs represent distinct installations, and mount loads must remain separate from magazine stock. No importer or runtime code was changed; no build or tests were run.

- 2026-12-13: Added `shared/platform_import.hpp` with a focused JSON importer and `tests/test_platform_import.cpp`. It imports only the selected platform/equipment fields, preserves separate installed mount instances and magazine stocks, and reports unresolved weapon IDs. Added nlohmann/json as a CMake FetchContent dependency.
- 2026-12-14: Added the first runtime integration. The server accepts optional Blue platform JSON, Red platform JSON, and weapon lookup JSON paths after the SQLite scenario path. `Simulation::load_platform_data()` applies source platform names and positive integer Harpoon DamagePoints to the Blue and Red scenario entities (including the second Red hull), while retaining all imported platform and weapon records in source catalogs. Unit-sensitive MaxSpeed/range fields and sensor/mount/weapon behavior remain unmapped. Added a runtime integration assertion to the importer test. Build and CTest have not yet been run.
- 2026-12-14: Added `database/schema.sql`, `database/build_database.py`, and `database/README.md`. Generated a starter `harpoon.db3` artifact with two ships, 14 weapons, 14 unique sensors, 15 installed sensor fits, 16 mount instances, 19 mount loads, four magazines, four magazine-stock rows, and ten weapon-warhead rows. The SQLite binary is supplied separately from the repository; the committed builder recreates it at `database/harpoon.db3` from the owner Perry/weapon files and the committed Krivak fixture. Added a separate temporary `harpoon_runtime_profiles` table and `scenario_runtime` view to preserve the existing test engagement while source equipment data is integrated. The server now defaults to this database and loads typed source catalogs automatically. Added a database integration test; CMake/CTest have not yet been run. The Krivak JSON in `database/source` is a focused fixture reconstructed from the owner-provided record details and needs comparison with the original file before treating it as canonical.

