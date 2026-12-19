# Harpoon MP 4.5 — development punchlist

**Status:** Planning backlog; implementation has not started.  
**Baseline:** `version-2.4`, including browser gateway integration PR #19.

This list groups outstanding work from the 2.4 roadmap, codebase audit, gameplay rules, open GitHub issues and gateway integration. Existing issue acceptance criteria remain authoritative.

## Release principles

1. Harpoon V event ordering and gameplay rules remain authoritative.
2. Live and asynchronous play use one simulation engine.
3. Server truth remains private; clients receive side-owned knowledge and submit orders.
4. Gameplay logic remains data-driven and reusable.
5. Debian/Linux and macOS remain the actively developed and tested platforms.
6. Windows is an optional contributor build target. Document compiler settings and blockers; do not claim maintainer-tested support.
7. Keep the browser gateway isolated behind its versioned JSON boundary.

## P0 — handoff and foundation

- [ ] Verify a clean clone of `version-2.4` contains `web-gateway/`, `web-ui/`, workflows, data and all assets.
- [ ] Verify clean-clone, build, test and launch paths on Debian 13 and macOS after the merge.
- [ ] Preserve gateway separate-process architecture and document ENet/UDP 7777 and HTTP/WebSocket 8088.
- [ ] Ensure launcher output and docs identify the active branch/version; launcher must not silently switch branches.
- [ ] Establish 4.5 branch/version policy and update CI naming/version metadata.
- [ ] Audit Windows portability blockers: POSIX sockets/signals/file APIs, shell scripts, compiler flags, Qt deployment, ENet and runtime packaging.

## P1 — sensors and contact processing

### RADAR and ESM
- [ ] Complete RADAR acceptance: sensor role/domain eligibility, horizon/terrain eligibility, weather degradation, scan cadence, measurement uncertainty, continuity and multi-sensor fusion.
- [ ] Complete ESM acceptance: receiver generation, emitter characteristics, silent/LPI behavior, detection probability, measured bearing error, timestamps and cross-fix timing.
- [ ] Derive passive-fix quality/ellipse from bearing uncertainty and crossing geometry; reject or degrade poor/near-parallel geometry.
- [ ] Keep emitter recognition, domain classification, affiliation and PID separate.
- [ ] Verify ESM can detect an actively radiating missile when eligible without disclosing hidden position/identity prematurely.

### SONAR
- [ ] Complete GR-013 acceptance for passive/active sonar, including presence-only, bearing-only and geometry-bearing observations.
- [ ] Validate target-noise, active echo and AIR-interception distinctions.
- [ ] Add acoustic environment, baffles and convergence effects as separately scoped increments.
- [ ] Verify sonar uses platform-owned custody and side-level contact fusion.

### Contact processing and privacy
- [ ] Complete GR-014 evidence-driven designator/classification transitions.
- [ ] Independently progress domain/type classification, affiliation, PID, position solution and fire-control quality.
- [ ] Audit snapshots, events, command results, debug paths and reconnect for hidden-truth leakage.
- [ ] Verify opaque side-scoped handles, stale/invalid handle rejection and cross-side isolation.
- [ ] Complete contact association/fusion boundary tests.

## P1 — weapons and defence

- [ ] Model launch aim point and midcourse/inertial guidance rather than continuous homing on authoritative target coordinates.
- [ ] Add seeker activation/search/acquisition, terminal track, reacquisition, miss and lost-track states using weapon data.
- [ ] Treat active seeker emissions as ESM-detectable when appropriate.
- [ ] Remove immediate missile self-destruction solely because the original target disappears.
- [ ] Replace fixed chaff probability/range/timer with seeker/ECCM/countermeasure resolution and explicit decoy outcomes.
- [ ] Model individual point-defence mounts, ammunition, servicing capacity, simultaneous engagement limits and applicable CIWS behavior.
- [ ] Implement applicable Harpoon V close-in debris/Three-Second Rule effects.
- [ ] Validate saturation attacks against actual mount capacity.
- [ ] Preserve distinct planned-fire and reaction-fire contact-picture timing.

## P1 — deterministic processing and asynchronous multiplayer

- [ ] Complete named deterministic phases/event scheduler and legal order boundaries.
- [ ] Preserve sequence: clock boundary; accepted orders; movement; planned fire; sensor scans/detection; evidence/contact processing; classification; reaction fire; weapon/guidance/defence; timers/persistence; side-specific publication.
- [ ] Replace independently seeded random generators with reproducible, explicitly managed simulation random state.
- [ ] Implement deterministic replay from scenario, seed, accepted orders and event history.
- [ ] Persist simulation time, event queue, pending orders, random state and per-side notification cursors.
- [ ] Implement durable order records, status/results and phase-boundary execution.
- [ ] Add live-continuous, accelerated-asynchronous and decision-window/hold policies.
- [ ] Define timeout behavior: hold, auto-continue or pre-authorized doctrine.
- [ ] Add side-private notifications, acknowledgement and reconnect without duplicate/missing delivery.
- [ ] Prove equivalent outcomes for equivalent live/asynchronous orders and simulation-time schedules.

## P1 — integrated acceptance

- [ ] Add instrumented scenarios recording phase timestamps and stable event ordering.
- [ ] Test movement → planned fire → detection → reaction fire → weapon resolution.
- [ ] Test scans only when due and no duplicate sensor/target/timestamp observations.
- [ ] Prove planned fire cannot use a contact first detected later in the same cycle; reaction fire can.
- [ ] Test classification, affiliation, PID, position and FCS quality independently.
- [ ] Test ESM timing/geometry, radar role/domain eligibility and sonar evidence.
- [ ] Test opaque handles, stale handles, reconnect, side privacy and malformed commands.
- [ ] Test deterministic replay and restart persistence.
- [ ] Require Debian and macOS CI; perform live Qt inspection for changed contact presentation.
- [ ] Record acceptance evidence in linked issues before closing them.

## P2 — SI, geography and data quality

- [ ] Complete coordinated SI conversion across authoritative runtime state, calculations, protocol, snapshots, commands and clients.
- [ ] Remove legacy-unit compatibility fields only after migration tests pass.
- [ ] Keep scenario authoring units readable and explicitly documented; validate conversion at load time.
- [ ] Implement authoritative WGS-84 coordinates and robust spherical/geodesic calculations.
- [ ] Complete coastline/land rendering and coordinate-to-screen mapping validation.
- [ ] Complete elevation/bathymetry band generation and display; validate Norwegian Sea coverage before broader expansion.
- [ ] Keep chart palettes and depth bands consistent with the documented chart model.
- [ ] Add geographic gameplay effects only after display geometry/data are accepted.
- [ ] Review catalog provenance, schemas, ID registry, duplicate records, missing fields and scenario references.
- [ ] Expand scenario validation without ship-specific gameplay exceptions.

## P2 — browser gateway and UI

- [ ] Live-test against a real server; distinguish runtime acceptance from CI build/syntax checks.
- [ ] Test multiple sessions, side separation, connection-slot exhaustion and reconnect.
- [ ] Test command validation, invalid handles, malformed/oversized frames, disconnect cleanup and server restart.
- [ ] Test snapshot/event ordering and behavior during packet loss or gateway/server interruption.
- [ ] Add gateway regression tests for protocol translation and browser JSON API v1.
- [ ] Keep browser JSON contract stable/additive and document version changes.
- [ ] Define authenticated HTTPS reverse-proxy deployment, origin policy, firewall/VPN guidance and operational logging before remote use.
- [ ] Maintain a capability matrix against the Qt client; browser feature parity is not currently claimed.
- [ ] Do not fold gateway internals into `sim_server` or couple browser UI to `shared/protocol.hpp`.

## P2 — optional Windows build target

- [ ] Establish Visual Studio 2022 x64 / MSVC v143 / C++20 / Qt 6 MSVC kit configuration.
- [ ] Provide CMake configure/build commands using Visual Studio generator and matching Qt prefix.
- [ ] Audit and isolate POSIX APIs in server/client/gateway; port or conditionally compile platform adapters as required.
- [ ] Replace POSIX-only launcher with documented manual CMake/CTest commands or PowerShell equivalent.
- [ ] Document Qt runtime deployment (`windeployqt`), required DLLs, working directory/data paths and firewall rules.
- [ ] State clearly that Windows is a community/contributor build, not exercised by maintainer or project CI.
- [ ] Do not mark Windows verified until independent Windows CI/test ownership exists.

**Intended Windows settings:** Windows 10/11 x64; Visual Studio 2022 17.x; MSVC v143; Windows SDK 10.0.19041 or newer; CMake 3.20+; Qt 6 Widgets built for MSVC 2022 x64; C++20; Visual Studio 17 2022 generator with `-A x64`. Example commands and known blockers are in [BUILDING.md](BUILDING.md). The current gateway source uses POSIX socket APIs and is not Windows-ready.

## P3 — operations and future quality

- [ ] Add structured diagnostics for tick duration, network latency, queue depth and sensor-processing cost.
- [ ] Define save/restart compatibility and migration policy.
- [ ] Add protocol/API compatibility tests and explicit version negotiation/failure messaging.
- [ ] Document deployment topology, firewall ports, log rotation, backups and recovery.
- [ ] Review performance under representative multi-platform, multi-client and high-contact scenarios.
- [ ] Maintain traceable source/provenance records for rules, catalog data and derived values.

## Open 2.4 issue carry-forward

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

Issues #7, #10 and #13 are implemented prerequisites/work packages; retain their acceptance evidence and regression coverage rather than reopening without a concrete defect. Issue #12 is a completed design/sequence review, not outstanding implementation work.

## Definition of ready for 4.5 implementation

- [ ] 2.4 gateway integration and documentation are merged on `version-2.4`.
- [ ] Debian and macOS clean-clone build/test/launch paths are confirmed after merge.
- [ ] 4.5 branch is created from the agreed 2.4 baseline.
- [ ] Each 4.5 task has priority, dependencies, acceptance test and linked issue.
- [ ] Windows remains explicitly optional/unverified, with compatibility blockers visible.
