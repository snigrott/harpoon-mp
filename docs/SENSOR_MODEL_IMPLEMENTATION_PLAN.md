# Harpoon MP 2.1 — Development Plan

**Project baseline:** Harpoon MP 2.1  
**Active development branch:** `version-2.1`  
**Status:** 2.1 branch and documentation baseline established; sensor implementation steps not yet started.  
**Authoritative scope:** This document is the technical roadmap for the 2.1 development line. GitHub issue [#2](https://github.com/snigrott/harpoon-mp/issues/2) is the progress tracker.

## Project direction

Harpoon MP 2.1 is the continuation of the existing Harpoon-inspired naval simulation. The goal is to retain Harpoon's approachable operational gameplay while improving the simulation where it materially improves fidelity and player decisions. CMO is a source of ideas and data where useful, not a target for reproducing CMO's complexity.

Qt 6 is the current desktop UI technology. It is not the project identity or version name. Server, client, shared simulation code, protocol, tests, data, and documentation developed on this branch are all part of Harpoon MP 2.1.

## Working rules

1. Work only on the `version-2.1` branch for this development line.
2. Treat this plan as the source of truth for implementation order, acceptance criteria, and status.
3. Update this plan and the linked GitHub tracking issue whenever a step changes status or scope.
4. Keep platform and sensor data data-driven. Do not replace supplied vessel records with invented or generic values.
5. Distinguish source-derived Harpoon rules, CMO database values, and simulation approximations in both code and documentation.
6. Preserve the Harpoon-style play experience. Add complexity only where it supports meaningful detection, classification, identification, tracking, command, or engagement decisions.
7. Do not claim a build or test passed unless it was actually run. Record the exact commands and outcomes.
8. Make incremental commits with focused changes and regression tests.

## Current baseline and known limitations

The current branch was forked from the previous Version 2 Qt GUI development line at commit `a2a54ace133bc9b36f54c0ae2dcf732a581727e8`.

The existing simulation still contains simplified sample platform and weapon values. The platform loader does not yet consume the user's supplied CMO vessel JSON records. Radar and ESM behavior are still simplified and are not a complete Harpoon V sensor model. In particular, the current scenario includes a deliberately generous ESM test envelope and provisional ESM bearing/ellipse presentation. Current weapon release behavior for ESM cues is an interim approximation and must be reconciled with the planned fire-control model.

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

### 1. Establish the platform and sensor data model
**Status:** Not started.

- [ ] Inspect the existing SQLite schema, scenario loader, platform structures, weapon inventory, and JSON records supplied for the Perry Long Hull (CMO record 2104) and Krivak I / Project 1135 (CMO record 1842).
- [ ] Define normalized platform, sensor, emitter, weapon, mount, magazine, and target-signature records.
- [ ] Keep platform equipment inventory distinct from mount capacity and magazine quantity; do not add or merge quantities without a source-supported rule.
- [ ] Preserve source provenance and variant identity for every imported value.
- [ ] Define a repeatable import/validation path for supplied JSON records.
- [ ] Avoid adding a dependency or data format without documenting why it is needed.

**Acceptance:** The two supplied ships load from data records rather than hardcoded sample-platform fields; missing or ambiguous values are reported, not silently fabricated.

### 2. Import and validate the initial vessel data
**Status:** Not started.

- [ ] Import the Perry Long Hull and Krivak I records.
- [ ] Import the supplied weapon catalogue records and link them to the correct platforms, mounts, and magazines.
- [ ] Validate sensor fits, weapon fits, quantities, propulsion, signatures, and communications against the source records.
- [ ] Retain the source record identifiers and provenance in the database.
- [ ] Add automated validation for missing references, duplicate identifiers, invalid units, and inconsistent quantities.

**Acceptance:** Scenario setup reads the imported platform and weapon data. Tests demonstrate that values in the source records reach the runtime model without substitution by legacy sample values.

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

## Source and rules references

The implementation must keep three categories separate:

1. **Harpoon rules:** Use the latest accessible Harpoon V rules and official errata as the gameplay reference. Where the full current printing is unavailable, record the exact printing consulted and do not imply the older accessible text is the current complete text.
2. **CMO platform database:** Use the supplied CMO JSON records as the source for the modeled platform's actual equipment and characteristics, preserving variant and provenance.
3. **Harpoon MP 2.1 design choices:** Record deliberate simplifications and approximations explicitly. Do not attribute them to Harpoon or CMO.

## Progress log

- 2026-12-13: Created the `version-2.1` development line from the previous Version 2 branch. Consolidated the root README, removed the separate `README-V2.md`, created this roadmap and tracking issue #2, closed superseded PR #1, and opened draft PR #3. Sensor architecture and rules review completed at planning level; implementation remains outstanding.
