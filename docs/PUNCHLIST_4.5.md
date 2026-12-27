# Harpoon MP — Integrated development roadmap and punchlist

**Planning baseline:** `version-2.4`  
**Next development line:** `4.5`  
**Status:** Consolidated planning document; items marked open are not claims of implementation.  
**Authority:** Harpoon V rules and the accepted project decisions recorded in the combat-model punch list and GR rule documents.

This document supersedes the earlier category-only 4.5 punchlist as the project-wide execution roadmap. It consolidates the outstanding 2.4 handoff, generalized Harpoon V game mechanics, sensors and contact knowledge, weapons and defence, deterministic/live/asynchronous processing, data, geography, gateway and platform work. Existing issue-specific acceptance criteria and rules remain authoritative where they are more detailed.

## 1. Project objective

Deliver a generalized, data-driven Harpoon V simulation engine in which platforms, sensors, weapons, launchers, armour and damage behavior are defined by characteristics and rules data—not ship-, missile- or scenario-specific code exceptions.

The same authoritative simulation engine must support live multiplayer and asynchronous operation. Each side acts on its own knowledge picture; authoritative truth remains server-private. Static master data describes undamaged platform and equipment capabilities, while scenario/runtime state carries damage, equipment disablement, ammunition, current operating state and other mutable conditions.

A new platform should be usable by supplying its platform, sensor, weapon, launcher and protection characteristics. A new weapon should work with compatible launchers and the common guidance/resolution model. Neither should require a new branch of combat code merely because it is a different named unit.

## 2. Release principles and non-negotiable rules

1. Harpoon V rules and event ordering are the gameplay authority. Do not invent mechanics to simplify implementation.
2. Implement mechanics generically and data-drive differences. No named-platform special cases where a characteristic, rule or equipment record can express the difference.
3. Keep detection, observation, classification, affiliation, positive identification (PID), position solution and fire-control quality distinct.
4. Weapon release consumes the firing side's valid knowledge and fire-control solution—not hidden authoritative target coordinates or identity.
5. Planned fire uses the contact picture available at its prescribed phase; reaction fire may use evidence processed later in the same cycle.
6. Weapon release, weapon flight/guidance, terminal acquisition and weapon resolution are separate events.
7. Master catalogue data describes static/undamaged capabilities. Scenario/runtime state owns damage, current equipment status, ammunition and other mutable state.
8. Keep Harpoon V rules values distinct from CMO/DB3000 source values and from explicitly identified provisional Harpoon-MP estimates.
9. Determinism is a simulation property: random outcomes must be reproducible from scenario, seed, accepted orders and event history.
10. Debian 13 and macOS are the maintained/tested platforms. Windows 11 is also built and tested by CI; acceptance on a Windows 11 PC is outstanding.
11. The browser gateway remains an isolated process and versioned API boundary; it must not become coupled to the Qt client or simulation internals.

## 3. Current baseline — what is and is not established

The 2.4 baseline includes the authoritative multiplayer server, ordered processing/staged orders, side-owned contact pictures, Qt client, browser gateway/UI, initial RADAR/ESM/SONAR architecture, sensor EMCON controls, initial catalogues and eight registered CTest targets. Owner-reported stabilization and CI results are documented in [Project Status 2.4](PROJECT_STATUS_2.4.md).

That baseline does **not** mean the complete Harpoon V game model is implemented. In particular, the following remain open or require functional acceptance:

- Full evidence-driven classification, affiliation and PID policies.
- Complete functional acceptance and calibration of RADAR, ESM and SONAR.
- Generalized movement/acceleration and platform-state effects.
- Generalized damage thresholds, armour penetration and critical effects.
- Surface-to-surface torpedo data and resolution.
- Complete missile guidance/seeker and countermeasure behavior.
- Individual point-defence mount capacity, ammunition, saturation and debris.
- Deterministic replay, durable asynchronous operation and live/async parity.
- Full SI and WGS-84 migration and geographic data/display acceptance.
- Live browser-gateway acceptance and secure remote deployment.

Structural extraction, catalogue fields, a test fixture, a successful compile, or a passing isolated unit test is not by itself gameplay acceptance. Every work package must have regression coverage and integrated scenario evidence.

## 4. Dependency model

The intended dependency chain is:

1. **Static platform/equipment data** — platform characteristics, movement, sensors, weapons, launchers, armour and equipment fit.
2. **Authoritative runtime state** — simulation clock, movement, acceleration, damage, equipment availability, EMCON, ammunition and orders.
3. **Sensor observations** — eligible scheduled sensors produce independent, time-stamped observations with uncertainty.
4. **Side-owned knowledge** — evidence fusion, classification, affiliation, PID, position solution and fire-control quality.
5. **Combat decisions and resolution** — release eligibility, guidance, seekers, countermeasures, point defence, torpedoes, guns and generalized damage.
6. **Persistence and publication** — deterministic event history, replay, asynchronous orders, side-private events, snapshots and reconnect.

The engine must not skip a layer. For example, a sensor observation does not automatically become a known hostile positional track; a hostile-looking contact does not automatically become PID; and an in-flight missile does not continuously home on the server's hidden target position.

## 5. Integrated execution sequence

The work is grouped into release gates rather than treating every subsystem as an independent parallel priority. Work may proceed in parallel where dependencies allow, but a later gate must not be declared accepted while its prerequisites are missing.

### Gate 0 — 2.4 handoff and build foundation (P0)

- [ ] Verify a clean clone of `version-2.4` contains the simulation, gateway, browser UI, workflows, data, scenarios, tests, rules and assets.
- [ ] Verify clean-clone, build, CTest and launch paths on Debian 13 and macOS.
- [ ] Confirm launcher output identifies the checked-out branch/version and never silently switches branches.
- [ ] Confirm gateway remains a separate process using ENet/UDP 7777 toward the simulation and HTTP/WebSocket 8088 toward browsers.
- [ ] Confirm CI covers the main build/tests and gateway build/JavaScript checks on the intended branch.
- [ ] Create the agreed 4.5 development branch from the accepted 2.4 baseline only after the handoff checks pass.
- [ ] Assign every work package an owner/issue, dependencies, rule references, test cases and acceptance evidence.

**Exit condition:** reproducible baseline build/test/launch on Debian and macOS, with the gateway integration and version/branch policy verified.

### Gate 1 — deterministic simulation and authoritative state foundation (P0/P1)

This is the prerequisite for all mechanics that depend on event order, movement, damage and replay.

- [ ] Complete named simulation phases and deterministic event scheduling.
- [ ] Preserve the agreed sequence: clock boundary; accepted orders; platform actions/movement; planned fire; scheduled sensor scans/detection; evidence/contact processing; classification; reaction fire; weapon movement/guidance/defence/resolution; timers and persistence; side-specific publication.
- [ ] Make phase boundaries and order eligibility explicit. Reject or defer orders that arrive outside their legal execution boundary.
- [ ] Replace independently seeded random generators with one explicitly managed, reproducible simulation random-state model. Random draws must not depend on container iteration order or unrelated sensor processing.
- [ ] Define stable event identity/order and sufficient event records to reproduce all gameplay-affecting outcomes.
- [ ] Separate authoritative entity state, mutable scenario/runtime state and side-owned knowledge at module/API boundaries.
- [ ] Define and test state-transition ownership for movement, damage, equipment disablement, EMCON and ammunition.
- [ ] Add regression tests for phase order, same-time event ordering, order acceptance boundaries, random-state reproducibility and independence from iteration order.

**Exit condition:** identical scenario + seed + accepted order/event stream produces identical authoritative outcomes and event history.

### Gate 2 — generalized platform movement, damage and protection (P1; critical missing work)

This workstream is explicitly added to the roadmap. It is a core game mechanic, not a later catalogue-cleanup task.

#### Movement and acceleration

- [x] (Ships and submarines, GR-033) Audit movement, speed, acceleration/deceleration and turn behavior against Harpoon V rules and current runtime fields.
- [ ] Correctly name and document acceleration values and units; remove ambiguous fields or conversions that can be mistaken for speed or distance.
- [ ] Ensure movement calculations use the agreed SI runtime model and do not mix legacy scenario/wire units with authoritative state.
- [x] Apply damage/degradation through defined movement performance thresholds rather than arbitrary linear speed scaling.
- [ ] Test acceleration, deceleration, speed limits, turning and damage effects across representative surface, air and submarine platforms.

#### Generalized damage model

- [x] Implement damage effects using stepped thresholds based on **original/undamaged DP**, not a linear percentage reduction in speed or capability.
- [x] Apply the agreed individual-hit gate: a hit must be at least 1% of the platform's original DP before it can trigger the critical-hit check.
- [x] Implement critical-hit checks and effects in `sim_core`, driven by the rules and platform/equipment characteristics.
- [ ] Implement armour/penetration checks as the gate for applicable starred critical effects.
- [ ] Represent belt and deck armour independently where the rules require it; define the correct impact/attack geometry and penetration comparison.
- [x] Apply damage and critical effects to the appropriate platform systems and fitted equipment, not just a single aggregate platform status.
- [x] Ensure disabled/damaged equipment changes availability for the relevant sensor, weapon, propulsion or defensive function through the common equipment-state model.
- [x] Keep original DP immutable for threshold calculations; current DP/damage is runtime state.
- [ ] Add regression cases at every damage threshold, immediately below/at/above the 1% individual-hit gate, with and without armour penetration, and for system-specific damage.

#### Torpedo and mine damage rule

- [x] Implement the agreed Harpoon V single-hit rule: a single torpedo or mine hit causing damage of at least 60% of original DP triggers the D10 sinking check. (Torpedoes and missiles; there are no mines yet.)
- [ ] Keep this rule in the common combat-resolution engine, not in individual torpedo, mine or ship exceptions.
- [ ] Test below-threshold, exactly-at-threshold and above-threshold damage, including interaction with remaining DP and other damage effects.

#### State and data boundaries

- [ ] Keep static master catalogue records limited to undamaged/static platform and equipment characteristics.
- [ ] Keep damage, disabled equipment, current performance, ammunition and other mutable state in scenario/runtime state.
- [ ] Define save/load behavior so runtime damage never contaminates or rewrites master catalogue data.
- [ ] Add schema validation and scenario tests proving two instances of the same class can have different runtime damage without changing their shared master record.

**Exit condition:** generic movement and damage behavior passes threshold/armour/equipment regressions and works across multiple platform classes without named-unit code paths.

### Gate 3 — complete sensor observations and side-owned contact knowledge (P1)

Build on the existing GR-012/GR-013/GR-014 structure. Preserve separate sensor custody and side-owned contacts; do not replace them with direct target truth.

#### RADAR and ESM

- [ ] Complete RADAR acceptance: physical sensor role/domain eligibility, emission state, horizon/terrain eligibility, weather degradation, scan cadence, probability, measurement uncertainty, continuity and multi-sensor fusion.
- [ ] Validate each physical radar independently; one radar's success or failure must not alter another's result.
- [ ] Complete ESM acceptance: receiver generation, emitter characteristics, current emission state, silent/LPI behavior, detection probability, measured bearing error, timestamps and cross-fix timing.
- [ ] Derive passive-fix quality/uncertainty from bearing uncertainty and crossing geometry; reject or degrade poor/near-parallel geometry.
- [ ] Verify active radar emissions—including eligible missile seeker emissions—can be detected without prematurely disclosing hidden position or identity.
- [ ] Retain provisional probability/error assumptions as explicitly provisional until supported by Harpoon V rules or validated source data.

#### SONAR

- [ ] Complete GR-013 passive sonar detection using acoustic target properties and platform operating state.
- [ ] Complete active sonar echo behavior separately from passive target-noise detection.
- [x] Preserve the distinction between passive bearing/presence evidence, active echo evidence and AIR interception.
- [ ] Validate submerged/periscope/environment eligibility, scan scheduling, acoustic modifiers, target speed/operating-state effects and contact creation/refresh.
- [ ] Add acoustic environment, baffles and convergence-zone effects as separately scoped increments once core sonar behavior is accepted.

#### Classification, affiliation, PID and fire-control quality

- [ ] Complete GR-014 evidence-driven classification/designator transitions.
- [ ] Progress domain/type classification, affiliation, PID, position solution and fire-control quality independently.
- [ ] Do not infer domain/type or affiliation from authoritative entity class/side at initial detection.
- [ ] Keep UNKNOWN affiliation until modeled evidence or explicit operator assessment supports a change.
- [ ] Define evidence requirements, confidence/progression, decay and contradictory-evidence behavior for each knowledge dimension.
- [ ] Ensure a single ESM line of bearing cannot invent range or positional fire-control quality.
- [ ] Complete contact association/fusion rules without leaking authoritative target keys to clients.
- [ ] Audit snapshots, events, command results, diagnostics, reconnect and browser translation for hidden-truth leakage.
- [ ] Verify opaque side-scoped handles, stale/invalid handle rejection and BLUE/RED/NEUTRAL isolation.

**Exit condition:** sensor evidence produces a consistent, side-private contact picture with independently tested knowledge dimensions and no authoritative-truth shortcut.

### Gate 4 — generalized weapons, launchers and combat resolution (P1)

#### Shared weapon and launcher model

- [ ] Define reusable weapon characteristics and launcher compatibility independently of platform-specific code.
- [ ] Validate launch eligibility from the firing platform's fitted/available launcher, ammunition, weapon role, target domain, range/geometry and side-owned fire-control solution.
- [ ] Separate weapon release from flight, guidance, terminal acquisition and resolution.
- [ ] Ensure weapon behavior is driven by weapon/seeker/launcher data and generic rules.
- [ ] Ensure invalid or stale contacts cannot be used to launch merely because the server knows the target's true position.

#### Anti-ship missile guidance and seekers (#5)

Implemented for active-radar seekers under [GR-015](../rules/GR-015-missile-guidance.md), including bearing-only launch. SAMs, torpedoes and ASW weapons follow [GR-017](../rules/GR-017-sam-torpedo-asw-employment.md). Missiles without a radar seeker are steered by their launcher's track.

- [x] Model launch aim point and midcourse/inertial guidance rather than continuous homing on authoritative target coordinates.
- [x] Implement seeker activation, search, acquisition, terminal track, reacquisition, miss and lost-track states using weapon characteristics.
- [x] Define target-loss behavior; do not destroy a missile immediately solely because its original target entity disappears.
- [x] Treat active seeker emissions as ESM-detectable when applicable.
- [ ] Test target movement, target loss, decoys, seeker activation timing, reacquisition and terminal resolution.

#### Surface-to-surface torpedoes

The initial torpedo scope is deliberately limited to surface-target torpedoes and only the data needed by the agreed Harpoon V model.

- [ ] Add the `torpedoes` catalogue with: `name`, `diameter_mm`, `guidance`, `generation`, `damage_vs_surface`.
- [ ] Add `torpedo_performance` records for speed and range by mode.
- [ ] Add `launcher_torpedoes` compatibility records linking launchers to torpedoes.
- [ ] Do not add submarine-only fields, invented minimum range, propulsion fields, separate distance/turn fields or static inventory unless a cited rule requirement is established.
- [ ] Implement generic surface-target torpedo launch, movement/search/guidance and hit/miss resolution using the agreed data and Harpoon V rules.
- [ ] Route torpedo hit damage through the generalized damage/armour engine and the 60%-of-original-DP D10 sinking rule.
- [ ] Validate launcher compatibility, performance by mode, target eligibility, hit/miss outcomes and damage integration.

#### Guns and other weapons

- [ ] Audit gunfire and remaining weapon families against Harpoon V rules and the common contact/FCS preconditions.
- [ ] Ensure gunfire uses side-owned contact/FCS range and never authoritative target range as a shortcut.
- [ ] Add other weapon families only when their rules and required data are defined; reuse common launch/resolution and damage services.

**Exit condition:** representative missile, torpedo and gun engagements execute through generic launch, guidance/resolution and damage paths using valid side-owned knowledge.

### Gate 5 — generalized defence, countermeasures and saturation (P1)

- [x] Replace fixed chaff probability/range/timer behavior with seeker/ECCM/countermeasure resolution and explicit decoy outcomes (#6).
- [ ] Model individual point-defence mounts rather than one abstract best defensive weapon (#9).
- [ ] Represent mount arcs, engagement envelopes, service/engagement capacity, firing cadence and ammunition/burst consumption as data/state.
- [ ] Resolve multiple simultaneous or closely spaced threats against actual mount capacity.
- [ ] Implement applicable Harpoon V CIWS behavior and close-in debris/Three-Second Rule effects.
- [ ] Preserve distinct weapon detection, threat evaluation, mount assignment, engagement and kill/miss resolution.
- [ ] Ensure damage or disablement of a mount changes its availability through the common equipment-state model.
- [ ] Add saturation tests with multiple mounts, limited ammunition, simultaneous inbound weapons, decoys and damaged defences.
- [ ] Keep formation/area-defence doctrine as a later increment; it must use valid side-owned/local or explicitly shared tracks and never grant hidden truth.

**Exit condition:** defensive outcomes depend on actual mounts, readiness, ammunition, capacity, seeker/decoy interaction and ordered event timing—not a single platform-wide probability shortcut.

### Gate 6 — deterministic replay and asynchronous multiplayer (P1)

- [ ] Persist simulation time, event queue, accepted/pending orders, deterministic random state, scenario state and per-side notification cursors.
- [ ] Implement durable order records with validation, status, result and phase-boundary execution.
- [ ] Add live-continuous, accelerated-asynchronous and decision-window/hold operating policies using the same simulation engine.
- [ ] Define timeout behavior: hold, auto-continue or pre-authorized doctrine.
- [ ] Implement side-private notifications, acknowledgement and reconnect without duplicate or missing delivery.
- [ ] Implement replay from scenario, seed, accepted orders and event history.
- [ ] Prove equivalent outcomes for equivalent live/asynchronous orders and simulation-time schedules.
- [ ] Test crash/restart during pending orders, notification redelivery, stale cursors, duplicate commands and simultaneous sides.

**Exit condition:** deterministic replay and restart recovery work, and live/asynchronous modes produce equivalent authoritative outcomes for equivalent inputs.

### Gate 7 — integrated gameplay acceptance (P1 release gate)

- [x] Build instrumented scenarios that record phase timestamps and stable event ordering. (`tests/test_full_sequence.cpp`)
- [x] Test movement → planned fire → detection → evidence/contact update → reaction fire → weapon resolution. (`tests/test_full_sequence.cpp`)
- [x] Prove planned fire cannot use a contact first detected later in the same cycle; reaction fire can use the updated picture. (`tests/test_full_sequence.cpp`)
- [ ] Test all sensor families, per-sensor EMCON, damage/availability, observation timing and contact fusion.
- [ ] Test classification, affiliation, PID, position solution and FCS quality independently.
- [ ] Test weapon launch eligibility, guidance, seeker emissions, countermeasures, point defence, saturation, torpedo hits and damage thresholds.
- [ ] Test armor penetration, critical effects, equipment disablement and torpedo/mine sinking checks.
- [x] Test opaque handles, stale handles, malformed commands, reconnect, side privacy and no hidden-truth leakage. (`tests/test_full_sequence.cpp`; reconnect by hand with two clients, #113)
- [x] Test deterministic replay, save/restart and live/asynchronous parity. (`tests/test_full_sequence.cpp`)
- [ ] Run full CTest and CI on Debian and macOS; perform native Qt and live multiplayer acceptance for affected behavior.
- [ ] Require scenario-based acceptance evidence before closing each linked issue or marking a mechanic complete.

**Exit condition:** one integrated acceptance suite exercises the generalized combat loop end-to-end on both maintained platforms.

### Gate 8 — SI, geography and data quality (P2, with SI prerequisites pulled forward)

#### SI and coordinate model

- [ ] Complete coordinated SI conversion across authoritative runtime state, calculations, protocol, snapshots, commands and clients.
- [ ] Keep scenario authoring units readable and explicitly documented; validate conversion at load boundaries.
- [ ] Remove legacy-unit compatibility fields only after migration tests pass.
- [ ] Complete authoritative WGS-84 coordinates and robust spherical/geodesic calculations.
- [ ] Add explicit tests for coordinate order, axis scale, projection, aspect ratio and screen mapping; specifically verify E-W and N-S distances render at the correct relative scale.
- [ ] Do not combine raw unit conversion and geographic projection changes in one acceptance gate.

#### Terrain, charts and data

- [ ] Complete coastline/land rendering and coordinate-to-screen mapping validation.
- [ ] Complete elevation/bathymetry band generation and display; validate Norwegian Sea coverage before broadening.
- [ ] Keep chart palettes/depth bands consistent with the selected chart model, including ONC-like and dark equivalents and the agreed smaller-scale chart representation.
- [ ] Add geographic gameplay effects only after display geometry and source data are accepted.
- [ ] Review catalogue provenance, schema coverage, ID registry, duplicate records, missing fields, invalid fits and scenario references.
- [x] Altitude and depth stage 1 (GR-018): motion, limits, orders and controls.
- [ ] Live acceptance of GR-018 stages 1–3 by players.
- [x] Altitude and depth stage 2: physical horizon, slant range, low-altitude clutter, 3D radar height, missile climb and descent.
- [x] Altitude and depth stage 3: thermal layer, array depth, cavitation, weapon depth limits.
- [ ] Altitude and depth stage 4: remaining sonar modifiers, sea floor, convergence zones, bottom bounce.
- [ ] Ensure GR-013 and GR-014 are correctly indexed and cross-referenced in the rules index.
- [ ] Expand scenario validation without ship-specific gameplay exceptions.

**Exit condition:** units, coordinates, charts and data pass separate correctness gates; geographic display work does not conceal gameplay-model errors.

### Gate 9 — browser gateway and UI acceptance (P2)

- [ ] Live-test against a real simulation server; distinguish runtime acceptance from CI build/syntax checks.
- [ ] Test multiple sessions, side separation, connection-slot exhaustion and reconnect.
- [ ] Test command validation, invalid handles, malformed/oversized frames, disconnect cleanup and server restart.
- [ ] Test snapshot/event ordering and behavior during packet loss or gateway/server interruption.
- [ ] Add gateway regression tests for protocol translation and browser JSON API v1.
- [ ] Keep the browser JSON contract stable/additive and document version changes.
- [ ] Define authenticated HTTPS reverse-proxy deployment, origin policy, firewall/VPN guidance and operational logging before remote use.
- [ ] Maintain a capability matrix against the Qt client; do not claim browser feature parity until accepted.
- [ ] Keep gateway internals out of `sim_server` and do not couple browser UI to `shared/protocol.hpp`.

**Exit condition:** browser live play, isolation, recovery and deployment boundary are accepted; public exposure is not permitted without an authenticated TLS-protected deployment.

### Gate 10 — optional Windows contributor build (P2, non-blocking)

- [ ] Establish Visual Studio 2022 x64 / MSVC v143 / C++20 / Qt 6 MSVC kit configuration.
- [ ] Provide CMake configure/build commands using the Visual Studio generator and matching Qt prefix.
- [ ] Audit POSIX sockets/signals/file APIs in server/client/gateway; port or isolate platform adapters where practical.
- [ ] Provide documented manual CMake/CTest commands or a PowerShell launcher.
- [ ] Document Qt runtime deployment, required DLLs, working directory/data paths and firewall rules.
- [ ] State clearly that Windows is a community/contributor build, not maintainer-tested or CI-verified.
- [ ] Do not mark Windows verified until independent Windows CI/test ownership exists.

**Progress:** the port (server, client, gateway, launcher, CI jobs, documentation) is implemented; see [WINDOWS.md](WINDOWS.md). Check the items above off once the Windows CI jobs pass and a session has been played on a Windows 11 host.

### Gate 11 — operations and scale (P3)

- [ ] Add structured diagnostics for tick duration, network latency, queue depth, event backlog and sensor-processing cost.
- [ ] Define save/restart compatibility and migration policy.
- [ ] Add protocol/API compatibility tests and explicit version negotiation/failure messaging.
- [ ] Document deployment topology, firewall ports, log rotation, backups and recovery.
- [ ] Review performance under representative multi-platform, multi-client and high-contact scenarios.
- [ ] Maintain traceable source/provenance records for rules, catalogue data and derived values.

## 6. Issue carry-forward and ownership

Existing issue numbers are immutable identifiers, not execution order. Retain their acceptance criteria and use this roadmap to sequence cross-cutting dependencies.

| Issue | Scope | Roadmap gate |
|---|---|---|
| #5 | Missile midcourse and terminal seeker states | 4 |
| #6 | Seeker/countermeasure resolution | 5 |
| #8 | ESM generation, bearing accuracy and emitter-dependent detection | 3 |
| #9 | Point-defence mounts, ammunition and debris | 5 |
| #11 | Ordered real-time processing architecture umbrella | 1, 6, 7 |
| #14 | Evidence-driven contact classification and PID | 3 |
| #15 | Durable asynchronous order queue, decision windows and notifications | 6 |
| #16 | Integrated processing-order, privacy, replay and mode-parity acceptance | 7 |
| #18 | Ship-level EMCON control acceptance |
| #20 | Generalized platform movement, damage, armour and critical effects |
| #21 | Surface-to-surface torpedo data and generalized resolution | 3, 7 |
| #20 | Generalized platform movement, damage, armour and critical effects | 1, 2 |
| #21 | Surface-to-surface torpedo data and generalized resolution | 1, 2, 3, 4 |

Issues #7, #10 and #13 are implemented prerequisites/work packages; preserve their regression coverage and acceptance evidence rather than reopening without a concrete defect. Issue #12 is a completed design/sequence review, not outstanding implementation work. GR-012/GR-013/GR-014 retain their specific sensor/contact scope. Create or extend issues for the generalized movement, damage/armour/critical-hit and surface-torpedo work so these new critical requirements are independently trackable.

## 7. Definition of done for every mechanic

A mechanic is not complete merely because its code compiles or its data schema exists. Each work package must have:

- [ ] A cited Harpoon V rule reference and an explicit statement of any unavoidable interpretation.
- [ ] A data model that separates static characteristics from mutable runtime state.
- [ ] A generic implementation with no named-platform special cases.
- [ ] Boundary-value regression tests, including invalid/missing data and interacting mechanics.
- [ ] At least one integrated scenario demonstrating the mechanic in the full ordered simulation.
- [ ] Debian and macOS build/CTest evidence; native client/live acceptance where applicable.
- [ ] Updated rule, schema, roadmap and issue documentation.
- [ ] Explicitly documented limitations and provisional values; no unsupported claim of full fidelity.

## 8. Recommended implementation order

The critical path is:

1. **Gate 0:** verify and freeze the 2.4 handoff.
2. **Gate 1:** finish deterministic event/state foundations.
3. **Gate 2:** implement generalized movement, damage, armour, critical effects and equipment degradation.
4. **Gate 3:** finish sensor acceptance and side-owned knowledge progression; sensor work can proceed in parallel with Gate 2 where interfaces are stable.
5. **Gate 4:** complete generic weapons, missile guidance and surface torpedoes, consuming valid side knowledge and the shared damage engine.
6. **Gate 5:** complete seeker-aware countermeasures, point defence and saturation.
7. **Gate 6:** complete replay and asynchronous durability on the same simulation core.
8. **Gate 7:** run integrated Harpoon V gameplay acceptance and close the release gate.
9. **Gates 8–11:** complete remaining SI/geography/data, browser operational acceptance, optional Windows contributor support and scale/operations work. SI correctness that blocks simulation mechanics must be pulled forward; geographic display expansion must not displace the combat-model critical path.

The highest-priority correction to the previous punchlist is the explicit addition of **generalized platform state and damage**, followed by **surface torpedo mechanics** and their integration with generic weapons and the common damage engine. These are core Harpoon V gameplay requirements and must not be lost behind the sensor, geography or UI backlog.

## 9. Open 2.4 issue carry-forward

The following issues remain the tracked carry-forward from the 2.4 line. Check current issue state before starting work; this table is a planning map, not a live issue-status query.

| Issue | Subject |
|---|---|
| #5 | Missile midcourse and terminal seeker states |
| #6 | Seeker/countermeasure resolution |
| #8 | ESM generation, bearing accuracy and emitter-dependent detection |
| #9 | Point-defence mounts, ammunition and debris |
| #11 | Harpoon V ordered real-time processing architecture epic |
| #14 | Evidence-driven contact classification and PID |
| #15 | Durable asynchronous order queue, decision windows and notifications |
| #16 | Integrated processing-order, privacy, replay and mode-parity acceptance |
| #18 | Ship-level EMCON control acceptance |

