# Harpoon MP 2.2 Development and Release Plan

**Active branch:** `version-2.2`  
**Frozen baseline:** `version-2.1`  
**Scope:** Surface ships and surface-to-surface simulation. Aircraft, submarines, helicopters, mines, and land units remain outside this release scope unless explicitly added later. Torpedo support remains in scope as previously agreed.

## Release objective

Deliver a reproducible, buildable Harpoon MP 2.2 application for macOS and Debian Linux, backed by a minimal SQLite reference database and scenario-specific runtime state. The reference database is read-only during a game. Scenario creation copies the selected ship and equipment definitions so later reference-data edits cannot change an active scenario.

Known values are stored as values, known zeroes as zero, and unknown required values as NULL. The loader must report missing or invalid required data; it must not silently substitute invented defaults. Do not add provenance tables or unrelated platform tables during this implementation.

## Implementation sequence and acceptance criteria

### Step 1 — Reproducible build on macOS and Debian

- [ ] Make CMake configuration and dependency discovery reproducible.
- [ ] Build the server and Qt client using C++20.
- [ ] Compile the registered unit tests.
- [ ] Add automated CI builds for macOS and Debian.
- [ ] Correct stale 2.1/2.0 version labels and obsolete build comments.
- [ ] Record actual build/test results; do not mark this step complete until both CI platforms pass.

### Step 2 — 2.2 reference database integration

- [ ] Implement a typed C++ loader for the committed 19-table `database/schema.sql`.
- [ ] Replace all queries against the old 2.1 tables and columns.
- [ ] Validate required values, NULL handling, units, and foreign-key relationships.
- [ ] Enable SQLite foreign-key enforcement on every connection.
- [ ] Keep reference data read-only during scenario execution.

### Step 3 — Scenario database and creation

- [ ] Define scenario tables separately from the reference schema.
- [ ] Store selected ship instances, sides, initial positions, heading, speed, and runtime state.
- [ ] Copy reference ship/equipment definitions into scenario-owned records at scenario creation.
- [ ] Store ammunition, equipment condition, current DP, and other mutable game state in the scenario.
- [ ] Verify that reference database updates do not alter existing scenarios.
- [ ] Provide a repeatable scenario creation/import process.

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

- The committed 2.2 master schema has 19 tables, but the existing simulation loader still queries the old 2.1 schema.
- The existing runtime loader expects an obsolete `scenario_runtime` table; a 2.2 scenario schema and creation process are still required.
- Existing simulation code contains provisional/hardcoded combat behavior that is not accepted as Harpoon V implementation.
- Existing database-dependent tests and fixtures are tied to the old schema and must be replaced.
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
