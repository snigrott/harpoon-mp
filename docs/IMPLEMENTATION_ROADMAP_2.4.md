> **Branch policy:** All current work and updates must use `version-2.4` only. Follow the [Development Workflow](DEVELOPMENT_WORKFLOW.md).

# Harpoon MP 2.4 — SI and geographic architecture roadmap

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

## Historical implementation notes

The following original entries are retained for provenance. Their pending/accepted labels describe their dates and are superseded where the current assessment above explicitly records newer evidence.

Version 2.4 is the sole active development branch, not a final accepted release. Older branches are historical only.

## Earlier sensor implementation notes

#4, #10, #13 and the #7 radar baseline are complete. **GR-012 independent radar observations, per-platform sensor custody, co-temporal multi-radar fusion, per-sensor continuity, mixed surface/air coverage, and the separation of terrain eligibility from weather-based detection degradation are implemented**; Debian/macOS CI and live multiplayer acceptance remain. Complete [#8 passive ESM](../rules/GR-011-passive-esm.md) verification next. The platform-owned custody model now provides the sensor-evidence foundation; implement #14 evidence-based classification only after radar/ESM CI and live acceptance. Coastline work waits for completion of all remaining sensor and contact work. See the [master punch list](HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md) and [GR-012 rule](../rules/GR-012-independent-radar-observations.md).

| Work package | Status |
|---|---|
| GR-009 unit standard and conversion helpers | Implemented |
| GR-012 independent radar observations, co-temporal fusion and environmental detection checks | Implemented; Debian/macOS CI and live acceptance pending |
| GR-014 Stage 1 operating domains and unified environmental horizon | Accepted: all six native CTest regressions passed on Viking; live acceptance pending |
| GR-014 Stage 2 independent sensor availability module | Owner confirmed Viking compile and run; all six standalone C++20 regressions pass; native CTest result not separately reported |
| GR-014 Stage 3 independent sensor detection module | Accepted: owner confirmed native regression pass on Viking; live acceptance pending |
| GR-014 Stage 4 independent sensor evidence recording module | Implemented; six standalone regressions pass; owner confirmed native CTest pass; live acceptance pending |
| GR-014 Block 3A private platform knowledge and global phase ordering | Structural separation accepted; owner confirmed native CTest pass; organic fusion, evidence-promotion rules and live acceptance remain pending |
| GR-014 Block 3B side knowledge and fusion separation | Structural separation implemented; six standalone C++20 regressions pass; native CTest and live acceptance pending; expanded datalink and association rules deferred |
| GR-014 Block 3C track-processing separation | Structural extraction implemented; six standalone C++20 regressions pass; native CTest and live acceptance pending; predictor scheduling and further behavior changes deferred |
| Live acceptance follow-up: display continuity and server track-quality feedback | Implemented; native Qt build and live test pending; protocol v9 requires matched client/server |
| Acceptance freeze: pipeline/picture trace, controlled-unit rings, quality labels, ESM display continuity | Implemented; protocol v10, native GUI/live acceptance pending; track-quality rules unchanged |
| Dual-unit scenario authoring and explicit legacy adapter | Implemented |
| Ordinary platform movement SI helper | Implemented; legacy state boundary retained |
| Database catalog mapping with source provenance | Pending |
| Full runtime position/distance/speed and angle migration | Pending |
| Coordinated protocol and client conversion | v6 snapshot framing and join acknowledgment implemented; SI and portable serialization pending |
| Bounded network processing, event gap indication and scenario resets | Implemented; live integration validation pending |
| Custom scenario project root | Implemented |
| Equivalent scenario and full platform CI acceptance | In progress |
| WGS 84 authoritative coordinates and spherical geometry | Pending |
| Coastline and land polygon rendering | Deferred until sensors complete |
| Elevation and bathymetry rendering | Pending |
| Geographic game integration | Pending |

Do not combine raw unit conversion and geographic projection changes in the
same acceptance gate. Do not alter existing authored game rules to compensate
for conversion problems. New generic geometry code uses SI; the explicitly
named legacy state and packet fields remain temporary until the complete coupled
runtime conversion is verified. No geographic data are added in this increment.

See [GR-009](../rules/GR-009-measurement-units.md),
[GR-007](../rules/GR-007-geographic-coordinate-model.md), and the
[geographic map implementation plan](GEOGRAPHIC_MAP_IMPLEMENTATION_PLAN.md).

See [2.4 codebase audit](CODEBASE_AUDIT_2.4.md) for software correctness, scalability and multiplayer acceptance work.


### December 17, 2026 — #8 per-receiver ESM increment

The runtime now retains every fitted ESM receiver and evaluates each against a phase-local snapshot of currently transmitting radar emitters. Intermittent-off, Passive and damaged transmitters are absent from that list. Multiple receivers on one ship can independently report the same emitter, but their shared platform position cannot create a false two-platform passive fix. Regression coverage and GR-011 documentation were updated; CI and live acceptance remain pending.



### December 17, 2026 — GR-013 sonar implementation

[GR-013](../rules/GR-013-sonar-detection-and-contact-fusion.md) adopts sonar as an independent sensor family within the existing detection/contact phase and platform-owned custody architecture. Every successful observation, including presence-only and bearing-only evidence, can create or refresh the side-level contact; only evidence that actually contains geometry may improve its solution. Active sonar echoes and AIR interception remain distinct from passive target-noise detections. Initial runtime/catalog mapping is underway. See the sonar execution sequence in the master punch list. Open-water-only propagation is the initial baseline; acoustic layers, baffles and convergence effects are deferred.

### December 17, 2026 — platform-owned sensor custody

Each observing platform now retains a server-side contact log per target, with independent radar-observation and ESM-bearing histories. The simulation engine fuses current observations from all friendly platforms into one side-level contact per target. This explicitly assumes perfect, instantaneous sharing for now; datalink delay, outages, routing and capacity remain deferred. Sonar will add its own observation history to the same platform-owned contact model rather than creating a separate contact architecture. Regression coverage verifies that two platforms retain distinct local custody and that one platform's silence does not refresh its local record while another continues to refresh the side picture. CI and live multiplayer acceptance remain pending.

### Tactical client — side picture and own-side overlays

The map defaults to the current validated side snapshot. Lost contacts retained in local display history are hidden unless explicitly enabled in View → Contact Display → Show Historical Contacts; hit-testing obeys the same setting. All current own-side non-missile platforms draw enabled, available range rings regardless of selection. Radar rings still respect the existing emission/damage and data checks. The controlled platform retains its ring status strip. A separate, default-visible Sensors / EMCON dock lists the controlled platform's reported sensors and existing EMCON controls. No change to the network protocol or simulation rules. Native Qt and three-client visual acceptance remain required.

### Diagnostic God Mode (protocol 11)

The local test launcher starts the server with `--debug-view`. In a joined client, G (or View → Toggle God Mode) requests a separate live server-truth stream on demand. The map shows current alive entities, including missiles, with authoritative side, entity ID, name, position, course and speed, without interpolation or contact-history overlays. Press G again to stop the stream and return to the independently maintained normal picture. The truth map is read-only: no contact selection or commands, and the server rejects orders from subscribed clients. Available rings are shown using existing options. Regular server launches do not enable the feature; do not enable it for competitive play. The banner reports the existing 512-record cap if exceeded. Only the map is omniscient, not the player inspector or side event log. Regression tests cover wire separation and permission checks; native three-client acceptance remains pending.


## December 19, 2026 — browser gateway integration and 4.5 handoff

The standalone browser gateway and tactical UI are now merged into the main `version-2.4` branch (PR #19, merge commit `749bd1a`). A clean clone contains `web-gateway/` and `web-ui/`; no separate checkout is required. The gateway remains a separate process and translates the existing ENet simulation protocol to browser JSON API v1. It does not modify the simulation server, shared wire protocol or Qt client.

The gateway and main 2.4 build/test workflows passed on the PR head. This is build/syntax CI evidence only; live browser/server runtime acceptance, session isolation, reconnect, failure handling and security deployment remain open. See [Project Status and Handoff](PROJECT_STATUS_2.4.md).

Version 2.4 remains the stabilization baseline. The [integrated development roadmap and punchlist](PUNCHLIST_4.5.md) is the canonical next-version execution plan. It consolidates outstanding 2.4 work with generalized Harpoon V platform movement, damage, armour, critical effects, equipment degradation, sensors/contact knowledge, weapons/launchers, surface torpedoes, defence, deterministic replay, asynchronous multiplayer, SI/geography, browser acceptance and optional Windows work. It defines dependency gates, critical-path order and acceptance criteria; detailed Harpoon V rules and issue-specific criteria remain authoritative for their mechanics. Debian/Linux and macOS remain the active test platforms. Windows is an optional, unverified contributor target; compiler settings and known portability blockers are documented in [BUILDING.md](BUILDING.md).
