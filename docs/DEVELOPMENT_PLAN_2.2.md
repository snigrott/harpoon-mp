# Harpoon MP 2.2 Development and Release Plan

**Active branch:** `version-2.2`  
**Frozen baseline:** `version-2.1`  
**Scope:** Surface ships and surface-to-surface simulation. Aircraft, submarines, helicopters, mines, and land units remain outside this release scope unless explicitly added later. Torpedo support remains in scope as previously agreed.

## Release objective

Deliver a reproducible, buildable Harpoon MP 2.2 application for macOS and Debian Linux, backed by a minimal SQLite reference database and scenario-specific runtime state. The reference database is read-only during a game. Scenario creation copies the selected ship and equipment definitions so later reference-data edits cannot change an active scenario.

Known values are stored as values, known zeroes as zero, and unknown required values as NULL. The loader must report missing or invalid required data; it must not silently substitute invented defaults. Do not add provenance tables or unrelated platform tables during this implementation.

## Implementation sequence and acceptance criteria

### Step 1 — Reproducible build on macOS and Debian

- [x] Make CMake configuration and dependency discovery reproducible.
- [x] Build the server and Qt client using C++20.
- [x] Compile the registered unit tests.
- [x] Add automated CI builds for macOS and Debian.
- [x] Correct stale 2.1/2.0 version labels and obsolete build comments.
- [x] Record actual build/test results; do not mark this step complete until both CI platforms pass.

**Completion evidence:** Local macOS build and tests passed; GitHub Actions completed successful Debian 13 and macOS builds/tests for the 2.2 build workflow.

### Step 2 — 2.2 reference database integration

- [x] Implement a typed C++ loader for the committed 19-table `database/schema.sql`.
- [x] Replace all queries against the old 2.1 master-reference tables and columns. The transitional `scenario_runtime` query is scenario-state plumbing and remains only until Step 3.
- [x] Preserve SQL NULL as unknown using optional typed fields; retain explicit units in field names and schema documentation; validate required ship values, damage-speed thresholds, and foreign-key relationships.
- [x] Enable SQLite foreign-key settings on database connections and independently run `foreign_key_check` during reference loading.
- [x] Open the master reference database read-only during scenario loading.

**Completion evidence:** `test_reference_database` creates a database from the committed schema, inserts fixtures spanning all 19 tables, verifies typed loading and NULL preservation, and confirms that an incomplete damage-speed curve is rejected. The user's macOS run passed all 3 registered tests. Debian CI passed all 3 tests. The reference database is locally generated and ignored by Git.

### Step 3 — Scenario database and creation

- [x] Define version 2 scenario tables separately from the reference schema: scenario identity/environment, sides, and ship instances.
- [x] Store scenario title, briefing, UTC start time, optional duration and visibility, sea state, and optional geographic origin.
- [x] Store side identity and enforce that each ship references a side belonging to the same scenario.
- [x] Store ship instances, local X/Y nautical-mile positions, heading, speed, current DP, alive state, and creation-time reference snapshots.
- [x] Snapshot each ship's normal reference loadout inside its ship-definition JSON; do not create separate equipment or ammunition runtime tables yet.
- [x] Preserve known gun and torpedo ammunition loads. Keep missile loads explicitly unknown because the current reference schema does not identify ship-specific loaded missile types and quantities.
- [x] Set the default victory rule to `ELIMINATE_OPPOSING_SIDE`; runtime victory evaluation remains a simulation-engine task.
- [x] Add a repeatable Python/SQLite scenario creator with scenario environment options and explicit initial ship conditions.
- [x] Update the C++ loader for scenario schema version 2 and side-table joins; remove dependency on `scenario_metadata` and text side fields.
- [x] Add scenario-creation and C++ loader tests for environment, side ownership, normal-loadout snapshots, and reference snapshot isolation.

**Completion gate:** Run all registered tests locally and require Debian 13 and macOS GitHub Actions to pass before treating this schema update as verified.

### Step 4 — Database-backed simulation engine

- [ ] Replace hardcoded platform and equipment performance values with loaded reference data.
- [ ] Load ship dimensions, DP, armor, maneuvering, and damage-speed steps.
- [ ] Load installed radar and ESM systems and their actual characteristics.
- [ ] Load gun, ammunition, missile, launcher, and torpedo data and compatibility.
- [ ] Select gun penetration values using the correct range band.
- [ ] Report missing required data explicitly; do not silently default.
- [ ] Keep scenario-specific state separate from reference definitions.

### Step 5 — Harpoon V damage and critical integration

- [ ] Integrate the reviewed hull-damage implementation.
- [ ] Verify armor-zone and weapon-penetration handling against the rulebook.
- [ ] Integrate the applicable critical-hit tables as rules data.
- [ ] Connect equipment critical effects to installed equipment condition.
- [ ] Enforce propulsion speed and course-change restrictions in movement.
- [ ] Verify ordinary DP sinking and broken-keel ordering against the rules.
- [ ] Add deterministic tests for damage thresholds, rolls, and failure paths.

### Step 6 — Simulation and protocol regression tests

- [ ] Test database creation, integrity, and loader validation.
- [ ] Test scenario creation, reload, and isolation from reference-data changes.
- [ ] Test ship movement and maneuvering restrictions.
- [ ] Test radar and ESM detection, classification, and identification.
- [ ] Test missile, gun, and torpedo engagements as implemented.
- [ ] Test damage, critical effects, and equipment condition.
- [ ] Test client/server connection, side assignment, orders, and snapshots.
- [ ] Remove or replace tests and fixtures that depend on the obsolete 2.1 database layout.

### Step 7 — First runnable 2.2 release

- [ ] Supply a valid reference database and a sample scenario.
- [ ] Run a Perry-versus-Krivak surface engagement using database-backed values.
- [ ] Start the server and connect Blue and Red clients.
- [ ] Display ships, contacts, and tactical positions.
- [ ] Exercise movement, detection, weapon release, and damage.
- [ ] Save and reload a scenario.
- [ ] Pass all automated tests on macOS and Debian.
- [ ] Update README with dependency installation, build, database setup, and run instructions.
- [ ] Tag the release only after all acceptance criteria are met.

## First integration scenario

Use the USS Oliver Hazard Perry (FFG-7) and Project 1135 Krivak I as the initial opposing surface combatants. Populate actual ship configurations and installed equipment rather than assuming every ship of a class has an identical fit.

## Current known blockers

- The scenario loader reads version 2 scenario, side, and ship records. Normal reference loadouts are captured inside each ship snapshot; mapping those snapshots into operational sensor, weapon, and maneuvering behavior is Step 4.
- The scenario schema records the default opposing-side elimination victory rule, but runtime victory evaluation is not implemented yet.
- Ship-specific loaded missile types and quantities are not represented in the current reference schema. The scenario creator therefore preserves missile compatibility but does not invent a loaded missile count.
- The simulation has not yet been switched to consume the reference catalog for operational ship, sensor, and weapon performance. That is Step 4; the current loader integration only proves catalog loading and validation.
- Existing simulation code contains provisional/hardcoded combat behavior that is not accepted as Harpoon V implementation.
- Existing database-dependent tests and fixtures tied to the old scenario layout must be replaced as the scenario schema is implemented.
- The damage implementation has been reviewed but is not yet integrated into the simulation.
- A successful compile is not proof of rules correctness or release readiness.

## Working rules

1. Work only on `version-2.2`; keep `version-2.1` frozen.
2. Do not redesign the GUI as a prerequisite for database and engine integration.
3. Do not add aircraft, submarine, mine, or unrelated schema support to this surface-ship milestone.
4. Do not invent missing rules or performance data.
5. Keep reference data immutable during gameplay; mutable state belongs to the scenario.
6. Keep buildability and Harpoon V rules correctness as separate acceptance gates.
7. Update this plan as work is completed, recording commits and test results.
