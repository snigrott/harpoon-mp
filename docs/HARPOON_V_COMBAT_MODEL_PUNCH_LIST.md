> **Branch policy:** All current work and updates must use `version-2.4` only. Follow the [Development Workflow](DEVELOPMENT_WORKFLOW.md).

# Harpoon V Combat Model Punch List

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
| Contact processing (GR-014 / #14) | Domain classification and visual PID implemented (GR-016); ESM emitter recognition, missile typing, IFF and live acceptance remain |
| Deterministic replay (#11/#16) | Open; simulation core still contains independently seeded random generators |
| SI migration | Partial; complete coordinated runtime/wire conversion |
| Remaining game mechanics (#5/#6/#9) | Open; retain existing issue-specific requirements |
| Geographic layers | Deferred until sensor/contact backlog is complete |
| Asynchronous multiplayer (#15) | Open; persistence, decision windows and notifications |
| Integrated acceptance (#16) | Open; final cross-platform and mode-parity gate |

Next: finish outstanding RADAR/ESM acceptance, basic SONAR, then classification/PID and deterministic replay. Preserve the existing scoped acceptance criteria; the stabilization pass does not certify every specialized sensor or game-mechanics requirement. The current assessment is a partial static review of the simulation core, core tests, CMake and issue tracker, not an exhaustive source audit.

## Historical implementation notes

The following original entries are retained for provenance. Their pending/accepted labels describe their dates and are superseded where the current assessment above explicitly records newer evidence.

This document tracks the immediate Harpoon V fidelity work identified during the December 2026 sensor, ESM, weapons-release, missile-defense, and saturation testing.

Harpoon V is the rules/model authority. CMO/DB3000 remains a source for platform, sensor, and weapon parameters where appropriate. Source values and Harpoon-MP derived/game values must remain explicitly separated.

## December 18, 2026 — GR-014 Stage 1 environmental horizon

- Domain state and common environmental horizon path added for AIR, SURFACE, PERISCOPE and SUBMERGED; legacy surface scale preserved. Very Low is a provisional original game profile; no physical calibration.
- Remove submarine height categories and initialize the sonar fixture explicitly submerged. Radar and ESM require electromagnetic exposure; sonar emissions are independent of radar emissions.
- Targeted synthetic domain/horizon and sonar checks added to core. Updated stale Slava and Perry fixture IDs, moved positive sonar catalog coverage to a fixture with a declared fit, and aligned the cadence regression with the existing radar retention rule. All six standalone C++20 regression executables pass. Native CMake/CTest and live acceptance pending. No runtime or catalog data tuning in the regression follow-up.
- Stage 1 accepted after the project owner confirmed all six native CTest regressions pass on Viking. Live acceptance remains pending.

## December 18, 2026 — GR-014 Stage 2 sensor availability

- Centralize physical sensor availability and cadence in [game_sensor_availability.hpp](../shared/game_sensor_availability.hpp). Platform environment restrictions precede scheduling; per-pair environment restrictions precede per-pair availability.
- One phase snapshot supplies current radar emissions, independent active sonar emissions and due ESM receivers. Scheduling runs once per physical sensor, independent of target and viewing side. EMCON command/clock advancement remains in Platform Actions.
- Preserve legacy synthetic receiver/emitter compatibility, current detection probability/range inputs, existing acoustic role selection, observation history and track logic. No catalog performance values or new propagation rules.
- Targeted coverage verifies independent equipment clocks, override behavior, damage, mast/submerged restrictions, passive listening, missed-scan coalescing, invalid cadence, and pair-role eligibility. Stage 3 separates the detection algorithms; Stage 4 separates evidence recording. Vertical transitions and acoustic environment remain follow-up work.
- All six standalone C++20 regression executables pass. Project owner confirmed Stage 2 compiles and runs on Viking; native CTest result was not separately reported.

## December 18, 2026 — GR-014 Stage 3 sensor detection

- Extract existing measurement generation and abstract gameplay detection functions to [game_sensor_detection.hpp](../shared/game_sensor_detection.hpp).
- RADAR, ESM, passive SONAR and active SONAR return independent observations from read-only observer/target, environment, and availability inputs. The module cannot mutate sensor cadence or contact knowledge. Environment output now includes the existing scenario visibility and ESM weather inputs.
- Primary RADAR report selection and between-scan track continuity remain in the contact processor. Evidence recording, retained observations and fusion are unchanged and await Stage 4 separation.
- Added direct synthetic tests for deterministic measurements, independent sensor identity, electromagnetic path/weather/visibility restrictions, acoustic independence and unchanged scan clocks. No game performance tuning or new propagation model. All six standalone C++20 regression executables pass; owner confirmed native regression pass on Viking. Live acceptance pending.

## December 18, 2026 — GR-014 Stage 4 sensor evidence recording

- [game_sensor_evidence.hpp](../shared/game_sensor_evidence.hpp) now owns platform-local custody recording, independent per-sensor/per-family sample replacement, bounded retention, stale custody expiry and ESM missed-scan invalidation.
- Fresh detections are accumulated separately from retained ESM samples. Contact processing receives temporary compatibility copies of valid held geometry; stored timestamps and custody records are not refreshed by these copies.
- Correct the initial ESM-only custody creation timestamp and include fresh active-only sonar echoes in the existing side evidence freshness clock. No new sensor performance values, detection probabilities or fusion rules.
- Direct synthetic tests cover observer and sensor isolation, bounded history, creation and freshness clocks, missed scans, held sample timestamps and independent expiry. All six standalone C++20 regression executables pass; native CTest and live acceptance pending.
- Stage 4 accepted: owner confirmed native regression pass on Viking. Live acceptance remains pending.

## December 18, 2026 — GR-014 Block 3A platform knowledge separation

- [game_platform_knowledge.hpp](../shared/game_platform_knowledge.hpp) owns platform-private classification normalization, affiliation assessment placeholder and identification guard; no authoritative target entity or side track is passed to this module.
- Complete detection and record evidence for every side and target before assessing any platform knowledge. Complete all private assessments before running existing side contact fusion and tracking.
- Preserve the existing primary-report selection, between-scan continuity and side contact behavior. Detailed organic positional fusion, evidence association beyond existing target keys, and new classification, affiliation and PID promotion rules are not implemented by this structural change.
- Regression coverage proves private knowledge isolation, invalid classification normalization, preservation of evidence and affiliation, and the global phase order. All six standalone C++20 regressions pass; native CTest and live acceptance pending.
- Block 3A structural separation accepted: owner confirmed native regression pass on Viking.

## December 18, 2026 — GR-014 Block 3B side knowledge and fusion separation

- [game_side_knowledge.hpp](../shared/game_side_knowledge.hpp) owns side-local aggregation of existing private knowledge, primary radar selection, preparation of retained side evidence, and existing radar, ESM and sonar fusion. Side preparation completes globally before tactical track updates.
- Read only prior side-owned sensor history; no tactical position, motion, uncertainty or track clock is modified by preparation. Keep existing sensor provenance, retention limits, expired-track exclusion, ESM sharing and sonar sharing eligibility. Retained estimates and hold decisions remain in the track processor.
- Project already assessed classification and PID onto existing or newly created side contacts after legacy track application; retain manual affiliation and event ordering. No new association, datalink, or knowledge-promotion rules; existing target keys remain internal.
- Tests cover side isolation, deterministic report selection, read-only fused measurements, prior history expiry, manual affiliation, and phase order. Six standalone C++20 regressions pass; native CTest and live acceptance pending.
- Owner requested proceeding to Block 3C; separate native CTest result for 3B not yet reported.

## December 18, 2026 — GR-014 Block 3C track management separation

- [game_track_management.hpp](../shared/game_track_management.hpp) owns tactical contact state, aging and expiry, bearing-only representation, ESM continuity, per-radar track history, quality and uncertainty, and application of already fused side measurements. The simulation delegates each side using explicit state, time, numbering, event and handle-allocation interfaces.
- Preserve existing measurement application, continuity decisions, event ordering, degradation and contact-retention rules. Existing optional predictor is extracted but not newly scheduled; coordinated prediction and uncertainty clocks require a separate behavior change.
- Fix pre-existing primary radar history pointer invalidation when a later sensor grows the history vector; snapshot the necessary scalar before appending. No sensor parameters or gameplay tuning.
- Direct tests cover single-contact creation from multiple prepared synthetic reports, primary continuity initialization, unknown identity retention, side-local event and handle allocation, elapsed-time-only aging, degradation and exact expiry boundary. Six standalone C++20 regressions pass; native CTest and live acceptance pending.
- Block 2 and Block 3 structural module separation is now in place. Remaining work includes native/live acceptance, prediction scheduling, organic fusion, datalink/association and evidence-driven knowledge policies.

## December 18, 2026 — Live acceptance follow-up: contact display and track quality

- User reported jumping map symbols and rejected engagements during the default scenario. Server log confirmed two RED commands rejected for bearing-only game track quality despite RADAR contact symbols, while two BLUE commands succeeded.
- Publish existing side-owned track quality in protocol v9; show it in the contact inspector and use it to explain/disable client engagement controls when that existing server precondition fails. The server still validates every command and retains all existing progression and eligibility rules.
- [display_motion.hpp](../shared/display_motion.hpp) makes visual transitions continuous across overlapping snapshots. The plot and click selection share the same current rendered position. Bearing-only contacts never gain an interpolated fix. Ignore older snapshots in the client.
- Interpolation uses a presentation-only 800 ms transition for non-own positional contacts; existing tactical estimates, track prediction scheduling, and game rules are unchanged. Live macOS visual acceptance remains required; server-side prediction and calibration remain follow-up.
- Native client and server must be rebuilt together for protocol v9.

## December 18, 2026 — Neutral player isolation follow-up

- Owner reported a neutral client displaying exact BLUE identities and locations while RED was absent. Root cause not reproduced from the available log (which predates this observation and contained no neutral join).
- Parse explicit side arguments before Qt processes argv and reject unknown side text instead of silently selecting BLUE; preserve the no-argument BLUE default. Preserve per-client timestamped logs, including the requested side.
- Server suppresses snapshots containing exact tracks outside the joined side; client independently rejects and clears wrongly scoped contact pictures. No changes to detection or visibility rules, and no wire-format change.
- Network regressions exercise all three side joins, exact own-side snapshots, cross-side rejection and neutral contacts for both foreign sides without authoritative names or positions. Native GUI/live acceptance and latest server/client logs remain required.

## December 18, 2026 — Acceptance freeze: contact trace and display corrections

- Latest three-client logs confirm all three side joins. BLUE recorded a passive ESM fix on Petrov and RADAR observations of a merchant only; NEUTRAL recorded RADAR observations of both RED ships. No submitted engagements appear in that run. Reported live display differs from the server's recorded picture.
- Server-only 15-second contact traces count existing fresh observation samples, platform custody, current ESM fusion result and resulting track/quality. New per-side picture TX/RX logs report side-safe published labels, solution, quality, live/retained LOB counts and own RADAR ring availability. Summaries are throttled to avoid frame-rate log spam.
- Keep own range rings attached to the controlled platform rather than losing them upon target selection; display low game track quality on positional contact labels. Missing ring data is not fabricated, and only controlled own-unit rings are shown.
- Protocol v10 carries existing side-owned ESM observer/receiver provenance so the renderer can interpolate consecutive lines from the same source (including circular angle wrap). Held or switched-source bearings are not blended; drawing and hit testing use the same displayed geometry. No evidence, geometry selection, sensor parameters or engagement policies are changed.
- Feature development remains frozen until native client/server rebuild and three-side acceptance complete. Track-quality progression and server-side prediction remain open.

## December 17, 2026 — GR-012 independent radar observations and fused contacts (IMPLEMENTED; CI/LIVE ACCEPTANCE PENDING)

**Work package GR-012 — Independent radar observations and fused contacts.** This follows the radar/EMCON baseline and precedes evidence-based classification (#14). Preserve one side-owned contact per target while treating each installed radar as an independent sensor.

### Execution sequence

1. **Sensor-level scan eligibility** — verify each ship's current emission state, each radar's own scan schedule, search role/domain, sensor-specific signature envelope, scenario visibility, path-specific terrain obstruction and radar horizon. A zero terrain factor is a hard block; partial terrain factors reduce the effective envelope. No event is generated for a radar that is not transmitting, is damaged, is not due, or cannot search the target domain.
2. **Independent detection outcome** — after eligibility succeeds, calculate a per-radar detection probability using range and weather degradation, then make a stable per-target/platform/sensor/scan determination. Weather changes the chance of a return, not the nominal range boundary. A sensor's result must not depend on iteration order or another sensor's success.
3. **Independent observation records** — retain sensor identity, observation time, probability/outcome and sensor-specific measured data for every successful radar. Bound retention and replace only that sensor's previous sample.
4. **Single-contact fusion** — DONE for co-temporal observations. One side-owned contact retains independent sensor records and fuses their measured positions by provisional inverse-variance weighting. Different-time observations are not treated as simultaneous.
5. **Track continuity and sensor loss** — DONE in the automated model. Per-observer/per-sensor histories prevent a primary-sensor switch from fabricating motion; removing one radar leaves the contact and remaining radar continuity intact.
6. **Air-search extension** — DONE in the automated model. Surface and air envelopes are independently gated; mixed-role regression proves that surface range cannot leak into air search.
7. **Acceptance and calibration** — deterministic/statistical regression coverage added. Debian/macOS CI must pass, followed by live multiplayer acceptance with two surface radars, mixed search roles, staggered scans, sensor damage/EMCON and target movement. Probability and measurement values remain provisional pending validated Harpoon V or source data.

### Initial implementation status

- [x] Enumerate every due radar and evaluate its own domain envelope.
- [x] Create independent sensor-specific detection outcomes using a stable per-scan roll.
- [x] Retain successful observations independently in the side-owned contact (bounded to 32 latest sensor contributors).
- [x] Keep one fused contact while retaining every successful sensor observation and emitting an individual side-private observation event.
- [x] Fuse co-temporal sensor positions using inverse-variance weighting; publish the reduced provisional uncertainty.
- [x] Maintain per-sensor continuity and preserve the contact when one radar is removed or becomes unavailable.
- [x] Apply the same pipeline to air-search and mixed surface/air fits without cross-domain envelope borrowing.
- [x] Separate hard/partial terrain eligibility from weather-based per-sweep probability degradation; add regressions for island blocking and rain-reduced detection probability.
- [x] Run a 50,000-sample deterministic base-probability sanity check and verify that the larger effective envelope produces the higher observed detection rate.
- [ ] Debian/macOS CI pass and live multiplayer acceptance (two clients, EMCON/damage, staggered scans, sensor loss and movement).
- [ ] Replace provisional game probability curve and measurement errors with validated rules/data.

**Provisional probability rule:** in clear weather, the configured eligible envelope corresponds to 75% detection probability, increasing quadratically toward 100% at zero range. Rain multiplies that per-sweep probability without shrinking the nominal envelope. Terrain is a separate eligibility modifier: a zero factor blocks the path (for example, an island), while a partial factor reduces the effective envelope. These are explicit gameplay placeholders, not Harpoon V probability tables or equipment calibration. The deterministic roll is keyed independently by target, observing platform, radar sensor and scan time.

**Fusion limitation:** current fusion is a co-temporal, scalar inverse-variance Cartesian approximation. It does not yet model correlated navigation error, anisotropic covariance, outlier gating or asynchronous motion-compensated fusion. These are explicit limitations, not hidden assumptions. See [GR-012](../rules/GR-012-independent-radar-observations.md).

---

## Current 2.4 handoff — December 17, 2026

Historical handoff; superseded by the December 19 assessment above. #4 and #10 are complete. #13 is closed for logical event order. #7 is closed for the game radar baseline. The six earlier Qt checks passed on 6a01b62 and Slava ring visibility was confirmed after baf8731. Neither result validates the new ESM model.

**Current gate** — GR-012 implementation and automated regressions are complete; finish its Debian/macOS CI and live multiplayer acceptance. Then #8 live verification and tuning under [GR-011](../rules/GR-011-passive-esm.md), including independent platform custody and side fusion, followed by #14 evidence-based classification, then #5, #6 and #9. Defer coastline work until all sensor and contact work is complete. Keep #15 and #16 on the wider #11 roadmap.


### December 17, 2026 — platform-owned sensor custody

- Implemented a separate server-side contact custody log for each observing platform and target. Each log retains its own radar observations and ESM receiver bearings; one platform's detection does not refresh another platform's local evidence timestamp.
- The game engine continues to publish one fused side-level contact per target, combining current evidence from all friendly platforms. This deliberately assumes perfect, instantaneous datalink sharing; actual communications behavior is deferred.
- Sonar is planned as another sensor-specific observation history within the same platform-owned record. Do not build a separate sonar contact system.
- Regression coverage verifies independent ship records and continued side-level contact while one ship loses its ESM evidence. Debian/macOS CI and live acceptance remain pending.


## December 17, 2026 — GR-013 sonar detection and contact fusion (DESIGN ADOPTED; IMPLEMENTATION IN PROGRESS)

**Work package GR-013 — Independent sonar sensors, acoustic observations and fused contacts.** Sonar extends the existing platform-owned sensor custody model. It does not create a parallel contact architecture.

### Governing contact rule

**Every successful sonar observation is retained in the detecting platform's custody and is eligible to create or refresh the side-level contact, even if it provides only presence or a line of bearing. A position fix is an improvement to a contact, not a prerequisite for contact existence.** Presence-only evidence must not fabricate geometry. Bearing-only observations remain LOBs. Independent, fresh observations from distinct platforms may support a fix.

Keep three acoustic evidence families distinct:
- Passive sonar detects target radiated noise (normally bearing-only; range only when explicitly supported).
- Active sonar detects an echo and may provide bearing plus range; the transmission is separately detectable by AIR.
- AIR detects an enemy active-sonar emission. It is an emission intercept, not a passive echo and not evidence of the target's radiated-noise signature.

### Execution punch list

1. **Independent sonar runtime and catalogue mapping — IMPLEMENTED; detection still pending.**
   - [x] Add one runtime record per fitted sonar; retain sensor ID/name, active/passive capabilities, independent scan interval, ranges, array type, bearing error and passive-ranging capability.
   - [x] Map sonar catalogue records without collapsing them into only the platform's maximum active range.
   - [x] Add per-sonar operating mode and scan scheduler, independent of radar EMCON.
   - [x] Add platform-default plus per-physical-sonar EMCON overrides, independent intermittent clocks and unknown-ID/mode validation.
   - [x] Regression coverage for passive-only, active-only and dual-mode sensors and per-array operating modes.
2. **Target acoustic properties — IMPLEMENTED; CI REGRESSION FOLLOW-UP.**
   - [ ] Add radiated-noise signature, separate from radar signature.
   - [ ] Add active-sonar target-strength property, separate from radiated noise.
   - [ ] Establish documented provisional game scales and defaults; do not invent source-calibrated values.
3. **Passive sonar search — IMPLEMENTED (PROVISIONAL GAME MODEL); CI/LIVE ACCEPTANCE PENDING.**
   - [x] Evaluate every due passive-capable sonar independently using its own scan cadence, target passive-noise class, target speed, ultra-quiet/cavitation state and source maximum range as a provisional upper bound.
   - [x] Generate deterministic bearing-only observations; add range only when the sensor explicitly declares passive-ranging capability.
   - [x] Record each successful observation independently in the detecting platform's custody and fused side contact; bound retained history.
   - [x] Create/refresh one side-level contact from a sonar LOB without reading target coordinates, affiliation or identity into the contact solution.
   - [ ] Add presence-only contact publication and explicit sonar-LOB tactical-plot rendering in the follow-on presentation work.
4. **Passive geometry and contact fusion — NOT STARTED.**
   - [ ] Retain per-sensor observations and freshness independently.
   - [ ] Permit cross-fix only from suitable fresh bearings from distinct observer platforms.
   - [ ] Prevent two arrays on one platform from creating false triangulation.
   - [ ] Preserve radar/ESM/other-sonar evidence when one source becomes silent.
5. **Active sonar — IMPLEMENTED (PROVISIONAL GAME MODEL); CI/LIVE ACCEPTANCE PENDING.**
   - [x] Model active transmission and echo detection as separate from passive listening.
   - [x] Produce bearing/range echo observations with explicit provisional errors.
   - [x] Snapshot actual active sonar emissions for the detection phase.
   - [x] Keep active sonar EMCON independent from radar EMCON.
   - [ ] Validate probability factors, measurement errors, scan cadence, sensor loss and two-client event presentation.
6. **Acoustic intercept receiver (AIR) — IMPLEMENTED; live acceptance pending.**
   - [x] Evaluate each AIR receiver against actual current active-sonar emissions.
   - [x] Store intercept bearings as emission evidence, distinct from passive target-noise and active echo records.
   - [x] Ensure the receiving platform's own active-sonar/radar mode does not disable passive AIR listening.
7. **Characterization interface — NOT STARTED.**
   - [ ] Feed acoustic evidence into the common evidence model without reading target truth into side-owned contact state.
   - [ ] Keep detection, classification, affiliation and positive identification separate.
8. **Advanced acoustic propagation and array behavior — DEFERRED.**
   - [ ] Add thermal layers, depth bands, baffles, convergence zones and bottom bounce behind a sonar-specific propagation interface.
   - [ ] Add towed/flank/variable-depth/dipping/sonobuoy constraints, speed restrictions and array geometry.
   - [ ] Add target motion analysis only after baseline observations and track continuity are stable.
9. **Acceptance — REQUIRED.**
   - [ ] Unit/regression coverage for independent scans, deterministic results, contact creation/refresh, LOB retention, cross-platform fixes, active echoes, AIR, sensor loss and expiry.
   - [ ] Debian/macOS CI pass.
   - [ ] Live two-client acceptance, including side privacy and stable contact designation.
   - [ ] Calibrate only when validated Harpoon V/CMO data is available; document all game placeholders.

## Historical notes

### December 17, 2026 — Tactical plot label cleanup

- User confirmed graphical affiliation presentation is working. Remove redundant map affiliation letters while retaining the contact inspector assessment and context menu.
- Existing selected-unit circles now carry compact category/radius labels in nautical miles; avoid overlapping ring annotations and clip to the visible plot. No change to radius or visibility calculation, protocol, or simulation.
- See [GR-005](../rules/GR-005-contact-presentation.md). Live visual acceptance of the new annotations remains pending.

## December 17, 2026 — #7 EMCON command and display correction

- [GR-008](../rules/GR-008-radar-emcon-control.md) separates requested radar mode from emission. Ordinary orders preserve EMCON; explicit mode changes override the intermittent schedule, and radar damage suppresses all emissions.
- Protocol v5 requires rebuilding server and both clients together. Qt Own Ship and Sensors menus offer Continuous, Silent and Intermittent; friendly inspector reports emission and damage separately. The context menu cannot change another friendly ship accidentally.
- Synthetic regression covers schedule boundaries, unaffected orders, mode transitions, invalid/foreign orders and damage. Two-client visual verification and full build CI remain acceptance gates.
- This corrects the EMCON behavior flagged in the client log below; geographic migration and calibrated physical modeling are not part of this fix. #7 remains open pending acceptance and resolution of its broader model criteria.

## December 17, 2026 — Client presentation / geographic palette follow-up (OPEN)

- GR-006 adds client-local JSON palette loading, open-water color and View > Reload Map Palette. Adopted the project standards hierarchy and JOG-inspired elevation thresholds, plus View > Map Style (Tactical, Topographic, Bathymetric). JSON v2 supports independent base colors and below-sea-level land; v1 remains compatible. Land/coastline and elevation/depth styles are validated configuration pending geographic datasets. Exact GCCS RGB and military compliance remain unverified.
- Client acceptance: verify palette loading/reload and fallback; verify GR-005 active/passive transitions, contact labels, lost tracks, affiliation colors and inspector with screenshots or player observations. Server logs do not certify rendering.
- Latest supplied diagnostic log (020846) confirms moderate scenario rain at startup, intermittent ESM acquisition/loss and connections/disconnections. Repeated manual radar ON/OFF messages followed by emission-window changes (e.g. T+75.7, T+216.2) require investigation of intermittent-mode indication and client control synchronization. Track requested mode separately from current emission state in the display; do not treat this as a map palette or confirmed detection failure.
- Complete geographic map rendering in order: coastline vectors, valid land polygons, then elevation and bathymetry layers with datum metadata, no-data display, legends, contour labels and scale-aware toggles. Verify applicable cartographic standard before claiming compliance; keep map display separate from sensor simulation.

## December 17, 2026 — Contact presentation follow-up (GR-005)

- Selected radar-derived positional tracks suppress supporting ESM bearings and labels. Passive-only tracks retain their evidence; live/held geometry and higher-contrast uncertainty areas are distinguished. Standard affiliation hues correct the previous unknown/neutral palette.
- The inspector reports ESM evidence independently of the primary solution and exposes existing side-owned uncertainty/solution age. Stale radar positions use an unoriented uncertainty area; historical records cannot advertise live LOBs. Selection brackets no longer resemble an uncertainty circle.
- Snapshot protocol v4 adds display-only selected-observation age; rebuild both server and clients together. No detection, classification, fusion, or release rules changed. Local regressions and a two-client visual test are the acceptance gates. See [GR-005](../rules/GR-005-contact-presentation.md).

## December 17, 2026 — #7/#8 scenario-wide weather acceptance setup

- The default North Atlantic scenario now explicitly sets `environment.game_sensor_environment.rain` to `moderate` with no terrain screens for the initial live weather test. Change the rain preset to `none` for a clear-weather comparison. Scenarios omitting this object still use clear conditions.
- Server startup logs the selected rain category and both existing nominal game factors. Added configuration and diagnostics regressions. No regional polygons or physical weather modeling are added in this increment.

## December 17, 2026 — Map data and regional weather follow-up (OPEN)

Add two separate work items following acceptance of the initial GR-004 environment implementation. Do not block the current open-ocean scenario test on them.

| Item | Proposed order | Acceptance |
|---|---|---|
| Coastline vector-data foundation | Next map-data increment | Load standard geographic latitude/longitude polylines; render coastlines and islands in the Qt tactical plot; correct alignment under pan/zoom and map recentering; malformed-data rejection, documented coordinate order/CRS and dataset attribution |
| Static regional weather areas | Next environment increment after global-weather acceptance | Scenario-wide fallback plus optional closed geographic polygons, each with an existing rain category; clearly defined overlap and boundary behavior; outside areas retains fallback; public weather overlay and regression coverage for large maps |

### Coastline and terrain scope

- Use standard vector geographic data (WGS84 latitude/longitude) for coastlines and islands, preferably an attributed/licensed GeoJSON LineString/MultiLineString dataset. Document GeoJSON's longitude-first coordinate order explicitly. Keep the geographic dataset separate from scenario unit, equipment and game-height data.
- Load/clip the map extent, use the same map transform as units, and support pan/zoom without coastline drift. Verify islands and disconnected lines; handle longitude wrapping for wide maps.
- A polyline is a coastline boundary, not a filled land area or terrain elevation model. Do not infer land containment or sensor terrain masking from arbitrary open lines. Land polygons, elevation, surface movement constraints and terrain rules are separate future decisions.
- Existing GR-004 abstract gameplay screens remain independent of real geographic coastline data.

### Weather staging

- Current baseline: retain the scenario-wide rain preset already implemented by GR-004, defaulting to clear. Use the global preset for compact scenarios and controlled tests.
- Proposed next step: add optional stationary geographic polygons with a rain category. For the first regional game rule, select the observer's local polygon category (receiver for ESM), or the global default outside all areas. If multiple areas cover the location, use the strongest category rather than stacking; define polygon edges as included. No physical storm or RF model implied.
- Allow weather overlays to be shown or hidden in the client; the server owns scenario conditions. No live feeds, storm advection, strength evolution or physical propagation calculations in this increment.
- Later: consider time-scheduled or moving weather areas and additional game condition types. Keep weather independent of coastline dataset and game-event scheduler.

## December 17, 2026 — #7/#8 game sensor environment

- [GR-004](../rules/GR-004-sensor-environment.md) adds scenario-defined rain categories and abstract terrain screens for radar and ESM eligibility. Defaults preserve existing behavior. These are fictional game factors, not calibrated physical propagation.
- Weather-adjusted nominal own-platform envelopes remain public; target-path-specific game screen restrictions stay server-side. Contact aging and the phase sequence are unchanged.
- Full physical environment, geographic terrain and aircraft-altitude modeling remain outstanding; live acceptance pending.

## December 17, 2026 — #7 ship class gameplay height tuning

- [GR-003](../rules/GR-003-ship-class-heights.md) selects the previously assessed +10 m synthetic gameplay variant for frigate through aircraft carrier; other class defaults are unchanged. This is not a real-world performance calibration.
- The class-height catalog now lives in `database/game_horizon_classes.json`. Scenario loading validates and resolves it; attached radars still use the owning ship category. Individual sensor records and scenario scale are unchanged.

## December 17, 2026 — #7 representative game height follow-up

- GR-001 category contributions now derive from a single table of representative game heights and a normalized square-root height term. All four previous contributions are retained exactly; this is a data/implementation clarification, not an operational or physical calibration. Scenario scalar, existing ship categories and all detection behavior remain unchanged.
- Regression tests assert the height mapping and all four previous contributions.

## December 17, 2026 — #7 categorical horizon follow-up

- [GR-001](../rules/GR-001-surface-horizon.md) replaces optional numeric game elevations with four original game categories. Existing ship records explicitly use the standard baseline. Scenario category overrides, legacy elevation rejection, and missing-field defaults are tested.
- [GR-002](../rules/GR-002-aircraft-altitude.md) records continuous aircraft altitude and discrete gameplay bands as a design decision only; air behavior remains unchanged.
- The following numeric-elevation entry is historical. Physical and full model acceptance remain outstanding.

## December 17, 2026 — #7 game surface horizon

- Apply a scenario-owned, fictional curved-map surface visibility cap during the existing due radar scan. The cap combines the game elevations of both participants; it can only limit an existing eligible search envelope and cannot create a detection. The surface cap does not alter air eligibility, ESM, classification, weapon logic, or scan timing.
- Configuration: `environment.game_surface_horizon_scale_nm` is a nonnegative game-distance scalar; absent, null, or zero disables the cap for legacy scenarios. The default development scenario enables it with a deliberately provisional value. Each unit may optionally declare a nonnegative dimensionless `game_horizon_elevation` (default 1). These are game tuning values, not measured heights or physical radar parameters.
- The server combines the cap with existing scenario visibility limits; contact aging and identity are unchanged. Own-platform range rings still represent nominal game visibility envelopes, not target-specific horizon contours.
- Synthetic tests cover the boundary, scan cadence, contributions from both participants, composition with existing limits, zero elevation, opt-out, domain isolation, and scenario parsing. No equipment/source data was changed.
- This implements a generic game horizon, not a physically calibrated radar horizon or exact Harpoon V model. Physical height/calibration requirements and live validation remain outstanding.

## December 17, 2026 — #7 contact-processing and presentation milestone accepted

- Build 6a01b62: Debian/macOS CI and all three local regressions passed. Extended server test reached 31 minutes with stable contact designations; no explicit errors/warnings.
- User confirmed all six live client checks: stable contact numbers; live/held/lost labels; panning/zooming visibility; no duplicate mixed-source labels; course/speed beneath name; private client contact identities.
- Live contact expiration notification was not exercised; synthetic regression passed. Full #7 model acceptance remains open; this is not a claim of physical model validation. #13 remains closed.

## December 16, 2026 — #7 mixed-source presentation follow-up

- Keep visible positional symbols independent of the viewport intersection of retained bearings; check each bearing independently. Bearing-only placeholders never become positional symbols.
- Preserve the held-fix label when the latest observation set contains only one bearing. Clear obsolete second-bearing fields from that set, without changing the retained position or game quality.
- Display a conservative unoriented outline for a held fix with no current two-bearing geometry, and label bearing-only history explicitly. Avoid duplicate labels on mixed-source contacts.
- Emit side-private contact expiry even if the backing entity has already been removed.
- Synthetic state/visibility regressions cover these cases. Detection, combat parameters and phase order remain unchanged. Qt live inspection subsequently passed on December 17; full #7 model acceptance remains open.

## December 16, 2026 — #7 observation lifetime follow-up

- The identity, latest evidence and selected solution now have separate timestamps. A fresh bearing keeps the contact identity alive, but does not refresh a held position; after the existing hold interval the same contact falls back to bearing-only.
- Radar-only quality is recorded independently of temporary passive supporting evidence. Loss of that evidence cannot preserve its temporary quality uplift until another radar scan. Existing provisional game quality thresholds are unchanged.
- Stale radar motion is cleared independently of recent passive observations. Rejection diagnostics distinguish solution age, evidence age and track age, and report current bearing count.
- Synthetic regressions cover a long-lived bearing retaining the same handle, held position expiration, contact loss after all evidence stops, and loss of passive supporting evidence between scheduled scans.
- No calibrated sensor, propagation, or combat-effectiveness data/models are added. Height-based horizon/calibration and environment validation remain open in #7.

## December 16, 2026 — #7 radar runtime foundation (partial)

- Runtime schedules one due observation pass per sensor, independent of game-loop frequency; long steps coalesce missed intervals rather than create historical samples. Re-enabling a sensor permits its first scan at the next observation phase.
- Runtime roles are read from explicit catalogue capabilities; surface search/navigation is separate from air search and directed control. Missing roles or missing domain envelopes do not grant acquisition. Air search requires a separate explicit game-only envelope; existing surface tables are not repurposed for air tracks. Conflicting descriptions/capabilities remain unverified.
- Missing intervals use a provisional one-second **game** default. Original test-fixture surface range may be used as a flat game envelope. Existing calculated source-derived surface tables remain provisional and are not recalibrated.
- Optional scenario environment fields `game_radar_visibility_scale` (0–1) and `game_radar_visibility_limit_nm` (nonnegative) are generic game modifiers and are not a physical propagation model. Default values retain the existing eligible surface envelopes.
- Initial observations retain uncertainty. Held observations are not refreshed by a non-due radar. Motion estimates require successive observations from the same reporter; initial acquisition or stale reacquisition does not establish motion. Client acquisition events report measured range; emitter state requires ESM evidence.
- #7 remains open: actual height-based horizon, calibrated signature model, physical clutter/ducting, validated tracking/FCS rules, separate air envelopes and full fusion behavior remain unverified. No real equipment performance values were added and no original Harpoon rule tables were reproduced.

## December 16, 2026 — 2.3 loop sequence update

Issue #4 and #10 are closed; earlier entries below are historical. Issue #13 is narrowed to enforcing the logical order of the existing activities in the real-time update loop. Orders are staged, platform state/movement precedes planned actions and one detection/contact pass, reactions follow, and resolution completes before server publication. Close #13 after the sequence regression and CI pass; leave independent activity changes with their assigned roadmap issues. No sensor or weapon data/model changes are part of this correction.

## December 15, 2026 — live test findings and latest action plan

**Status: #4 VALIDATING (not closed).** The latest server log was captured on commit `9edd0eb` at T+284.7s. Code changes after that log add visual fixes and regression coverage; visual correctness still requires a new client session.

### Evidence confirmed in the supplied BLUE/RED/server logs

- Side-specific ESM ACQUIRED, PASSIVE FIX ESTABLISHED, EMISSION LOST events are delivered reliably with matched simulation timestamps; emitter on/off transitions persist contact numbers.
- Server-only `[TRUE: ...]` identities do not appear in either client's event stream.
- BLUE/R​​ED own launches and RED impact confirmations are present in client streams; no missing events are evident from the supplied excerpt.
- Manual affiliation changes to HOSTILE updated tactical shape/color in live use; changing to NEUTRAL updated the shape but incorrectly retained green (fixed in the Qt palette).
- The log shows Slava fired **nine separately initiated missiles** between T+226.6 and T+229.7, each formatted `LAUNCH:` rather than `LAUNCH [AUTO]:`. These are not proven to be a violation of `OffenseDoctrine::missile_salvo_size`, which controls automatic salvos. Rapid manual-release pacing/cooldown deserves separate validation.
- At T+266.2 SS Natasha stopped emitting and at T+267.0 was sunk. ESM-loss timing is consistent; sinking/terminal seeker behavior is outside #4 and is tracked under #5.
- BLUE's AN/SPS-49(V)4 detects surface contacts and several incoming SS-N-12 missiles at approximately 23.4 nmi. Sensor-role eligibility remains **open in #7**; these detections do not demonstrate radar-rule fidelity.

### Fixes made after the log

- Qt contact colors: NEUTRAL is yellow; UNKNOWN remains green, HOSTILE red and FRIENDLY blue.
- A radar+ESM-fused track now displays `[ESM FIX LIVE]` or `[ESM FIX HELD]` **after the contact name/affiliation on the first line**, independently of whether its strongest solution is RADAR or PASSIVE FIX. Motion/fix details remain below the name.
- A pure presentation-state helper (`shared/contact_presentation.hpp`) and core regression tests cover radar-fused LIVE -> HELD, passive-fix HELD, bearing live/lost and no ESM evidence.
- Standard missiles from the FFG-7 data are displayed in the own-ship inventory as `32/32` with `AA / unavailable`, without exposing unsupported surface-engagement actions (inventory work, not #4; implementation validated by earlier successful CI).

### Startup log observation

The subsequent startup excerpt at 23:06:52 contains two **different** side-owned ACQUIRED records, one for entity **#5 CONTACT-001** and another for **#6 CONTACT-002**, both at T+0.0. These are distinct neutral merchant vessels emitting navigation radar, not a duplicate line. It is expected that each side can independently detect both ships and display a similar pair; contact designators are side-local. Client receipt uses sequence-numbered reliable events and discards retransmissions with the same sequence. If an *identical* contact ID/message appears twice within a **single** client's log, capture that client excerpt and investigate before claiming a deduplication defect. Do not suppress legitimate same-timestamp detections.

### Remaining gates and ownership

1. Run CI for the final branch head and verify macOS/Debian build/test status.
2. Perform one last macOS Qt visual inspection of yellow NEUTRAL and radar+ESM LIVE/HELD, including dual-LOB ellipse and stacked two-line labels.
3. Record #4 acceptance evidence: manual contact affiliation, no hidden truth, positional-only surface release and single-bearing rejection; retain provenance from the passed regression tests.
4. Defer detailed radar functions/scan interval/horizon and turn-based FCS timing to #7 only if its issue explicitly retains them; keep ESM geometry, receiver eligibility and emitter identification under #8. Do not call the Harpoon V rules complete before those are implemented.
5. After all #4-specific checks, update Issue #4 to DONE; then perform the planned v2.3.0 release gate. Do not tag or archive early.

## December 15, 2026 — client event-log entity-ID redaction

The side-facing startup message must be `ACQUIRED CONTACT-001`, **not** `ACQUIRED #5 CONTACT-001`. `#5` and `#6` are authoritative scenario entity IDs and can reveal scenario ordering; `CONTACT-001`/`CONTACT-002` are side-local track designations and are appropriate to show. Separate contacts acquired at the same timestamp remain valid distinct events. Sensor/ESM transitions, launch and missile-impact client messages now omit authoritative entity numbers; target IDs in forwarded rejection diagnostics are replaced with a side-owned contact designation or `unavailable contact`. The authoritative server diagnostic log intentionally retains true IDs. The non-friendly Contact Inspector also hides the raw track ID (commit `80367c6`), while own-ship IDs remain visible. Test commit `1acf423` covers log privacy rules; final live and CI checks remain pending.

**Open protocol-level leak — [Issue #10](https://github.com/snigrott/harpoon-mp/issues/10):** hidden-contact `TrackState.id` and `CommandPacket.target_id` still carry authoritative IDs in the wire format and inspector. A text log fix is **not** equivalent to complete client metadata isolation. Replace these with independent side-scoped opaque contact handles and a validated server-side resolution path before claiming protocol-level fog-of-war privacy.

## 2.2 closeout / 2.3 handoff

2.2 contact/FCS implementation was accepted for closeout on December 15, 2026 after [Debian/macOS CI passed](https://github.com/snigrott/harpoon-mp/actions/runs/49717887935) on source commit `771f8c3` and the user confirmed successful local macOS compilation and launch. Issue #4 is now closed; the 2.2 development branch and history are preserved.

**Deferred to 2.3:** #7 radar scan/function and Harpoon V tracking-turn fidelity; #8 passive ESM physics; #10 opaque contact handles in client network data; #5 missile seekers; #6 countermeasures; #9 point-defense fidelity. Explicitly verify the patched yellow NEUTRAL contact color and ESM FIX LIVE/HELD presentation during the next client visual run (not yet separately confirmed).

## Priority / dependency order

| Priority | Issue | Workstream | Depends on | Status |
|---|---|---|---|---|
| P0 | #4 | Persistent side-owned contact and fire-control solution model | — | DONE (2.2 baseline) |
| P1 / execution 6 | #5 | Missile midcourse and terminal seeker states | #13 phase pipeline; #4 contact/FCS | OPEN |
| P1 / execution 6 | #6 | Seeker/countermeasure soft-kill resolution | #5 and #13 | OPEN |
| P0 / execution 3 | #7 | Radar scan timing, horizon, capability and environmental limits | #10 privacy; #13 phase pipeline; #4 contact/FCS | DONE (game baseline) |
| P1 / execution 4 | #8 | ESM generation, bearing accuracy and emitter-dependent detection | #13 phase pipeline; #4 contact/FCS | IMPLEMENTED / VERIFY |
| P1 / execution 6 | #9 | Point-defense mount/ammunition/debris completion | #13 phase pipeline | OPEN |

## P0 — Contact and fire-control architecture — Issue #4

Implemented / validating:
- Per-side persistent contacts with distinct ESM LOB, passive-fix and active-radar solution states.
- Estimated position, persisted uncertainty, source ESM platform IDs, timestamps and aging.
- Fire-control quality with stale-track degradation.
- Weapon release and manual gunfire based on side-owned contact/FCS range rather than hidden target coordinates.
- Persisted observed emitter state rather than stale snapshots reading current authoritative emitter state.
- Protocol distinguishes friendly/exact, bearing-only, passive-fix and radar-track solutions.
- Tactical plot renders ESM LOBs independently of the primary solution and passive-fix uncertainty ellipses.
- Detection, classification, affiliation assessment, and positive identification are separate side-owned knowledge states.
- New non-friendly detections begin as CONTACT-nnn with UNKNOWN affiliation; authoritative entity side/domain/type is not copied into contact knowledge.
- Contact designators are data-driven and side-local; domain/type designators such as SKUNK, BOGEY, GOBLIN, MISSILE, and VAMPIRE require legitimate classification evidence.
- Manual context-menu affiliation assessment supports UNKNOWN / FRIENDLY / NEUTRAL / HOSTILE without changing authoritative Entity.side, PID, classification, position quality, or FCS quality.
- Radar contacts begin with estimated rather than exact authoritative position and build motion/solution quality through later observations.
- Radar/ESM fusion preserves radar-track continuity across intervening passive observations; a contact is logged as ACQUIRED only on first establishment, not every time the strongest solution source changes.
- Successive radar observations can populate side-owned course/speed independently of classification or affiliation. Sensor evaluation is now limited to one observation pass per simulation timestamp so same-time pre/post-movement samples cannot corrupt motion estimates.
- Live December 15 validation confirms side-owned CONTACT-nnn designators, manual UNKNOWN/NEUTRAL/HOSTILE affiliation changes and reliable side-private sensor events without copying authoritative target affiliation or identity. Sensor-driven domain classification remains a future #7/#8 capability; do not claim automated SKUNK/MISSILE transitions have been validated.

Remaining validation:
- Confirm final Linux/macOS CI and live-client checks on the exact same commit, including the new neutral-yellow and radar-fused ESM LIVE/HELD label.
- Verify on-screen contact color after UNKNOWN -> NEUTRAL (yellow), UNKNOWN -> HOSTILE (red), and FRIENDLY (blue). Prior live test verified HOSTILE updates but found NEUTRAL incorrectly remained green; code fix is committed, not yet visually reverified.
- Verify the ESM suffix appears *after the contact name/affiliation on the first line*, with CRS/SPD or fix details on the second line. The initial UI implementation omitted HELD for radar-fused tracks; corrected and regression-tested.
- Verify 2-LOB uncertainty ellipse and single-LOB drawing in live Qt display, including when radar is simultaneously providing a positional solution.
- Reconcile provisional radar tracking time thresholds (180/360s) with Harpoon V Tactical Turn rules or explicitly defer to #7 with precise limitations. Cross-fix timing, geometry and datalink eligibility remain under #8.
- Inspect manual-launch pacing and any WRA interaction separately; multiple manually selected releases are not automatically constrained by the configured automatic salvo size.

Regression case:
Petrov repeatedly alternated LOST → PASSIVE ESM FIX (2 LOBs) → LOST as its intermittent emitter changed state. A valid established fix must instead persist and degrade.

### Contact knowledge architecture

Contact knowledge is side-owned and must never be inferred merely because the authoritative simulation knows the entity's truth. The normal progression is:

```text
DETECTION
    ↓
CONTACT-001 [UNKNOWN]
    ↓ legitimate domain/type evidence from sensor role,
      geometry/altitude, track behavior and other observations
SKUNK-001 / BOGEY-001 / GOBLIN-001 / MISSILE-001
    ↓ affiliation evidence or operator assessment
[UNKNOWN / FRIENDLY / NEUTRAL / HOSTILE]
    ↓ positive identification evidence
identified platform/class/name
```

These states are independent rather than a mandatory linear sequence. For example, an operator may assess `CONTACT-003 [HOSTILE]` without knowing its domain, while sensors may establish `SKUNK-004 [UNKNOWN]` without knowing affiliation.

Architectural rules:
- `Entity.side` is authoritative world truth and must not be used as the player's unknown-contact assessment.
- UNKNOWN is the default affiliation for every newly detected non-friendly contact.
- NEUTRAL is a positive assessment, not a synonym for unknown.
- Manual affiliation changes are side-owned assessments only and never modify authoritative world state.
- Classification/PID logic may change a contact only from evidence available to that observing side.
- Kinematics are supporting evidence, not identity truth. A slow measured speed by itself must not automatically promote a CONTACT to SKUNK; helicopters, UAVs, hovering/slow aircraft and measurement error can overlap surface-vessel speeds.
- Radar function is classification evidence only to the extent that the modeled radar could legitimately detect that domain. Sensor role and detection geometry must be evaluated before domain promotion.
- Manual affiliation does not grant classification, PID, positional quality, or fire-control quality.

## P0 — Missile guidance and terminal seekers — Issue #5

Status: **Implemented for active-radar anti-ship missiles** under [GR-015](../rules/GR-015-missile-guidance.md). The items below remain for other seeker types.

Current problem:
- Missiles home continuously on authoritative target coordinates.
- Missiles self-destruct immediately when their assigned target is no longer available.
- Missile seekers are currently modeled RF-silent rather than having an explicit activation state.

Required:
- Launch aim point/FCS snapshot.
- Midcourse/inertial phase.
- Terminal seeker activation/search.
- Seeker acquisition/reacquisition/failure.
- Seeker emissions visible to ESM where applicable.
- No use of hidden target coordinates before seeker acquisition.

Regression case:
Harpoons logged `MISSILE SELF-DESTRUCT ... lost target` immediately after the target was removed/lost.

## P0 — Countermeasures and soft kill — Issue #6

Current problem:
- Chaff is a 25-second platform timer.
- Any targeted missile inside 2.5 nmi gets a flat 25% seduction/destruction check.

Required:
- Countermeasure resolution against seeker/guidance characteristics.
- Chaff represented as a decoy/effect.
- Seeker/ECCM generation modifiers.
- Seduction, reacquisition, miss, or continued attack outcomes.
- Remove fixed 2.5 nmi / 25% shortcut.

## P1 — Radar detection — Issue #7

Status: **CLOSED for the radar game baseline. Detailed fidelity targets below are follow-ups.**

Already implemented:
- Initial radar detections use estimated rather than exact authoritative position.
- Radar detection does not reveal authoritative affiliation or platform identity.
- Detection, classification, affiliation and PID are separate.
- Successive radar observations can develop measured course/speed independently of classification/FCS quality.
- Radar-track continuity survives intervening ESM observations.
- Sensor JSON already carries useful CMO-derived capability tags such as `air_search` on AN/SPS-49(V)4 and `surface_search` on AN/SPS-55, but runtime detection does not yet enforce those roles.
- Unknown contacts retain generic designators until classification logic promotes them.

Current problem:
- Detection is effectively `range <= derived_detection_range`.
- Every active radar is currently given a `surface_detection_nm[]` envelope and the runtime selects the best range without enforcing radar function. This makes an air-search set such as AN/SPS-49 behave like a long-range surface-search radar.
- The existing AN/SPS-49(V)4 `derived_attributes.surface_detection_range_nm` calculation is therefore not suitable as an operational surface-search envelope and must not drive detection.
- Detection is still evaluated once per simulation tick rather than on each sensor's scan interval.
- No radar horizon is applied.
- Environmental modifiers are not represented.
- Current automatic CONTACT -> SKUNK/MISSILE classification still contains transitional authoritative-truth shortcuts and is not yet sensor-evidence driven.

### Harpoon V / CMO findings

Harpoon V sections 5.2.1, 5.2.3 and 5.2.4 establish the model we should implement:
- A radar detection initially provides range and bearing. Tracking a contact for one Tactical Turn provides course and speed.
- A radar blip alone does not identify the target; size may sometimes be inferred from detection circumstances, but classification must not be treated as automatic identity.
- Shipboard Surface Search (SS) radar is intended for ships/land. It can detect VLow air contacts only at one-tenth normal range.
- Navigation (Nav) radar is a specialized surface-search set with limited tactical integration.
- Air Search (AS) radar is intended for air contacts in Low altitude and above and suffers additional difficulty against VLow contacts because of surface clutter.
- 3D radar is an air-search function with altitude information.
- Fire-control radars (GFC/MFC) have no independent search capability.
- Radar detection is capped by the appropriate radar horizon; clutter and ducting modify performance where applicable.

Reference-data cross-check:
- The U.S. Navy describes AN/SPS-49 as a long-range two-dimensional air-surveillance radar.
- CMO identifies AN/SPS-49(V)4 as `Air Search, 2D Long-Range`.
- The project's AN/SPS-49(V)4 source data already contains `air_search`.
- AN/SPS-55 is a Surface Search & Navigation radar and the project source data contains `surface_search`.

### Classification recommendation

Do **not** implement `slow speed => SKUNK`.

For software fog-of-war, domain classification should accumulate evidence:
1. **Detection eligibility first.** The radar function determines which domains it can search.
2. **Detection geometry/range.** Example: an SS radar can detect VLow air only at one-tenth range. An SS return well beyond that VLow envelope is strong surface-domain evidence without consulting authoritative target type.
3. **Track information.** After the required tracking interval, measured course/speed can strengthen or contradict a domain hypothesis, but speed alone does not prove surface/air identity.
4. **Special sensor evidence.** 3D altitude, NCTR/ISAR, IFF, ESM emitter correlation, visual/EO, data link, etc. may advance classification/PID when modeled.
5. **No hidden truth.** `Entity.side`, `target.is_missile`, platform class/name or assigned weapon target must not be used merely because the simulation engine knows them.

Practical example: an 18-knot contact tracked by SPS-55 is strongly consistent with a surface vessel, but 18 knots alone is not sufficient. If the contact was detected at a range where SPS-55 could not have detected a VLow air contact under the Harpoon V one-tenth rule, the radar-role/range evidence can legitimately promote the contact to SKUNK. SPS-49 should not create the surface detection in the first place under the normal shipboard AS model.

### Recommended implementation order

1. **Normalize radar function in runtime data.** Extend `RadarSensorRuntime` with explicit function/role flags loaded from sensor data: SS, Nav, AS, 3D, LAS, GFC, MFC (and later special modes such as SS-T/NCTR/ISAR).
2. **Enforce domain eligibility before range.** Do not allow an AS-only SPS-49 to enter the surface-search candidate set. SS/Nav should search surface; SS may search VLow air only under the Harpoon V reduced-range rule. GFC/MFC do not independently search.
3. **Replace the single surface-range array with domain-specific envelopes.** Do not derive a 250 nmi ship-detection envelope from SPS-49's 250 nmi air-search maximum.
4. **Implement per-sensor scan scheduling.** Use `scan_interval_sec`; each physical scan produces at most one observation for that sensor/target at that timestamp.
5. **Implement Harpoon V radar-information progression.** First detection = range/bearing; retained track for one Tactical Turn = course/speed. Keep FCS quality separate.
6. **Make classification evidence driven.** Promote CONTACT -> SKUNK/BOGEY/etc. from eligible sensor role + geometry/altitude + track evidence, not elapsed time or authoritative entity type.
7. **Apply radar horizon.** Use observer antenna/target height and cap the sensor's applicable detection range.
8. **Apply clutter/ducting/environment.** Sea state, land, rain and atmospheric propagation belong in scenario/environment state; radar generation provides clutter resistance.
9. **Implement combat-system reaction for air contacts** where Harpoon V calls for it, rather than treating an air-search hit as immediately actionable.
10. **Recalculate/retire provisional derived ranges.** Preserve CMO/source values verbatim and clearly mark Harpoon-MP model outputs; only calculate a domain range when the radar function supports that domain.

Issue mapping:
- Steps 1-5 and 7-10 are primarily **Issue #7**.
- Step 6 is the **Issue #4/#7 boundary**: #4 owns side-owned knowledge state; #7 supplies legitimate radar evidence.
- ESM-based classification evidence remains **Issue #8**.

Required regression coverage:
- SPS-49 AS-only cannot acquire a normal surface ship through the surface-search path.
- SPS-55 SS acquires eligible surface contacts and does not receive SPS-49's air-search range.
- SS VLow-air eligibility obeys the reduced-range rule.
- GFC/MFC cannot create a new search contact without cueing.
- Two scans of a moving target produce a stable course/speed estimate; duplicate same-timestamp samples cannot create a false zero-speed track.
- Sensor role/range evidence may promote domain without reading authoritative target type.
- Speed alone never promotes CONTACT to SKUNK/BOGEY.

## P1 — ESM/ES detection and passive geolocation — Issue #8

Status: **Game model implemented, live acceptance pending**. See [GR-011](../rules/GR-011-passive-esm.md).

- [x] Receiver generation, radar emission profile, surface horizon, rain and terrain eligibility. Catalog range is an upper bound.
- [x] Time-stamped measured bearings, sharing and capability gates, all-pair selection, independent reach checks and geometry-based ellipse.
- [x] Radar precedence between scans, independent evidence expiry and positional-only passive fixes. Six local test programs passed.
- [x] Correct build 8c5d8d2 passive-fix flapping: retain the last accepted fix for a 6-second geometry debounce while at least two current eligible fusion sources remain; rejected noisy geometry cannot overwrite the held position. Fusion accepts N receivers and evaluates all valid pairs; protocol v6 exposes only the selected pair. 3+/4-receiver alternate-pair regressions added.
- [ ] Re-run both clients through single bearing, stable cross-fix, radar takeover, missed scan, silence and expiry. Confirm the server log no longer alternates `PASSIVE FIX ESTABLISHED` / `FIX NO LONGER VALID` under steady geometry, and check displayed ellipse stability.
- [ ] Review the game factors and assumptions before closing #8. Ducting, link delay and equipment-specific calibration remain unmodeled. Track identification separately under #14.

## P1 — Point defense completion — Issue #9

Already implemented:
- Harpoon-style AA strength field.
- Missile signature/speed/VLow modifiers.
- Sea-skimmer capability modifier.
- 0–4 nmi Point Defense band.
- Autonomous CIWS two attacks per applicable movement increment.
- Perry Mk15 Phalanx and Krivak AK-726 initial Harpoon values.

Still required:
- Individual mounts rather than one abstract best defense weapon.
- Mount engagement capacity.
- Burst/ammunition consumption.
- Saturation handling.
- Three-Second Rule/debris effects.

Regression case:
A single Perry Phalanx successfully serviced a sequence of P-500s with no mount-capacity or ammunition limitation.

## Doctrine / formation-defense TODO

Side and unit doctrine is in place ([GR-029](../rules/GR-029-doctrine.md)). Still to do:

- Add explicit SELF DEFENSE / FORMATION DEFENSE / AREA DEFENSE behavior.
- Formation defense should permit an escort to engage a hostile missile threatening another friendly unit when the missile enters the escort's valid weapon engagement envelope.
- Require a valid side-owned/local or explicitly shared track/FCS; formation membership must never grant hidden authoritative target data.
- Threat priority should favor missiles inbound on self, then protected/high-value formation units, then other formation members, subject to WCS/WRA, weapon readiness, ammunition reserve and engagement capacity.
- Apply the doctrine generically to both sides; do not special-case Petrov or Slava.

## Tactical display enhancements

Implemented / validating:
- Selected-unit sensor/weapon range rings for quick engagement-envelope awareness.
- Selected-contact bearing/range information relative to the controlled friendly platform.
- Range display respects contact quality; a single ESM LOB does not invent target range.
- Passive fixes display uncertainty information and ESM LOB geometry.
- Contact information panels filter non-friendly information by contact knowledge/PID while friendly units retain full status/inventory data.
- Lost-contact presentation uses the current 15-second fade.
- Stable data-driven contact designators persist until legitimate classification/PID changes them.
- Context-menu manual affiliation assessment supports UNKNOWN / FRIENDLY / NEUTRAL / HOSTILE.
- Detection, classification, affiliation assessment, and positive identification remain distinct.

Still planned:
- Selected-weapon engagement envelope/arc display, shown on demand to avoid tactical-plot clutter.
- Interactive range/bearing measurement tool reporting nautical miles and bearing between map points.
- Fuller APP-6/NATO affiliation symbology beyond the current color/shape basics. Neutral yellow now exists; live visual confirmation remains pending.
- Sensor/signature-driven classification progression belongs to the sensor/contact model (#7/#8), not merely the display.

These are presentation aids only. They must not expose authoritative target coordinates or bypass fog-of-war/contact uncertainty.

## Recently corrected behavior

These fixes should remain covered by regression testing:
- Sensor evaluation no longer occurs twice at the same simulation timestamp; duplicate pre/post-movement observations had been corrupting radar course/speed estimates.
- Radar motion becomes available from successive valid observations and is not artificially hidden until the FCS timer reaches 180 seconds.
- Radar continuity is tracked independently of whether the fused contact's latest/strongest observation is ESM or active radar.
- Bearing-only tactical labels use the same compact two-line convention as positional contacts.
- The live server console remains attached to a TTY so the fixed dashboard and ANSI status colors operate normally.
- The server status header displays the Harpoon MP release and embedded Git commit for build identification.

- Surface strike weapon selection distinguishes anti-ship weapons from SAMs; SM-2 must not be automatically used as an anti-ship missile.
- Manual and automatic surface weapon release require a side-owned positional solution; a single ESM LOB is insufficient.
- Passive ESM event logs must not reveal authoritative target range.
- ESM LOST events must not invent a sensor mode/range.
- ESM LOB graphics are separate from hostile-track affiliation coloring.
- Dual-bearing passive fixes display an uncertainty ellipse with explicit major/minor axes.
- Flat generic CIWS kill probability has been replaced by the initial Harpoon AA-strength model.
- ESM LOB geometry persists and renders even when radar simultaneously provides the stronger positional solution.
- A temporary drop from two ESM receivers to one does not overwrite an established passive fix with a weaker instantaneous LOB.
- Stale uncertainty growth uses elapsed aging time rather than repeatedly adding the contact's full age.
- Stale FCS quality degrades before track deletion instead of remaining fire-control quality for the full persistence window.
- Legacy manual gunfire now uses the side-owned contact/FCS range rather than authoritative target range/direct radar truth.
- Do not infer friendly/hostile affiliation from authoritative target side at initial detection; retain UNKNOWN affiliation until supported by modeled evidence or explicit operator assessment.
- Do not infer contact domain/type from authoritative entity data at initial detection; use CONTACT-nnn until sensor/signature evidence supports a more specific designator.
- Manual contact affiliation is side-owned and does not modify Entity.side or grant classification/PID/FCS quality.

## Implementation rule

Do not solve these items by adding ship-specific special cases. Sensor, contact, FCS, seeker, countermeasure, and defense behavior should be data-driven and reusable across platforms.

When a workstream is completed:
1. update its GitHub issue with implementation/validation notes;
2. add or update regression tests;
3. mark the row above DONE;
4. record any remaining simplifications in the issue and this punch list.


## 2.3 ordered real-time processing architecture

The authoritative execution order is maintained in [IMPLEMENTATION_ROADMAP_2.3.md](IMPLEMENTATION_ROADMAP_2.3.md). The detailed scheduler design is in [REALTIME_PROCESSING_ARCHITECTURE_2.3.md](REALTIME_PROCESSING_ARCHITECTURE_2.3.md), and the umbrella is [issue #11](https://github.com/snigrott/harpoon-mp/issues/11).

**Completed design task:** the Harpoon V event-sequence review and its mapping to continuous-time processing are complete and recorded in [closed issue #12](https://github.com/snigrott/harpoon-mp/issues/12). Do not treat #12 as pending work or as a blocker for implementation. Harpoon V's sequence is ordered; the real-time scheduler executes eligible events in that order when due. It does not repeat a complete tabletop turn every second.

### Execution order and issue links

1. **#10 — Protocol privacy (P0):** opaque side-scoped contact handles.
2. **#13 — Phase/event framework (P0):** deterministic scheduler, phase ordering and staged orders.
3. **#7 — Radar (P0):** per-sensor scan scheduling, function/domain eligibility, horizon and track progression.
4. **#8 — ESM (P1):** emitter eligibility, generation, noisy bearings, timing and fix geometry.
5. **#14 — Classification (P1):** evidence-driven domain/type, affiliation and PID; depends on #7 and #8 evidence.
6. **#5, #6, #9 — Weapons/defence (P1):** seeker guidance, countermeasures, point-defense mounts/ammunition/debris; integrate with #13 rather than per-tick shortcuts.
7. **#15 — Asynchronous operations (P1):** durable order queue, decision windows, persistence and side-private notifications.
8. **#16 — Integrated acceptance:** phase ordering, privacy, replay, restart/reconnect and live/async parity.

Issue numbers are immutable identifiers, not execution priority. Follow the execution order above and in the roadmap. #11 is the umbrella; #12 is completed.

The required software sequence separates order intake, platform movement, planned fire, scheduled detection, observation/track fusion, classification/PID, reaction fire, weapon movement/guidance/resolution and side-private publication. Planned fire uses the pre-detection contact picture; reaction fire may use contacts updated during detection. Weapon release is not weapon resolution.

Do not interpret this architecture section as a claim that the work is implemented. Current code still requires the work tracked by #10, #13, #7, #8, #14, #5/#6/#9, #15 and #16.


### December 17, 2026 — #8 ESM horizon and emission-phase correction

- ESM surface reach uses Harpoon V 4.3 receiver-generation multipliers: Basic 1.20, Standard 1.35 and Enhanced 1.50 applied to the existing game surface horizon. The receiver's nominal equipment range remains an independent cap.
- Emitter-profile factors remain separate Harpoon-MP balancing values (standard 1.00, navigation 0.85, reduced 0.50). Receiver generation no longer changes emitter detectability. Active-radar horizon and detection are unchanged.
- Radar damage is resolved in the pre-detection EMCON phase. A damaged transmitter's current emission state is cleared before radar/ESM evaluation; ESM consumes only current emission state and does not independently test damage. Regression coverage checks damage suppression and generation-specific ESM horizon boundaries.
- Atmospheric ducting and physical propagation remain deferred. Core CI and live client/server acceptance are still required; this is not calibrated physical performance.


### December 17, 2026 — #8 per-receiver ESM processing

- Runtime now retains every fitted passive ESM receiver independently, including its own sensor ID, nominal range, generation and bearing error.
- Each detection phase snapshots only currently transmitting radar emitters. Active and currently-on Intermittent transmitters enter the list; Passive, Intermittent-off and damaged transmitters do not.
- Every receiving ESM system evaluates the phase-local emitter list independently. Multiple active radar signals on one emitting platform may affect reach, but one receiver contributes at most one bearing for that platform/target/phase.
- Same-platform receivers remain distinct observations but do not count as independent geolocation baselines; passive-fix fusion still requires distinct observer platforms.
- Regression coverage added for per-receiver range selection and suppression of ESM evidence while an emitter is off. Build/CTest and live client acceptance remain pending.


### December 18, 2026 — parallel two-ship sonar test fixture

- Added [`scenarios/twoship_sonar.json`](../scenarios/twoship_sonar.json) as a separate passive-sonar ASW fixture: BLUE Krivak I (CMO 664) versus RED Victor III (CMO 130), 5 nm apart, both with radar passive and sonar intended passive.
- This is a prepared fixture, not a passing runtime test. Current scenario loading does not apply sonar EMCON, submarine depth is not represented, and the simulation does not yet evaluate sonar detections. Do not use the fixture to claim sonar detection works.
- Keep the existing [`scenarios/twoship.json`](../scenarios/twoship.json) dedicated to radar/ESM. GR-013 proceeds as a parallel sensor workstream, sharing the existing DetectionAndContacts phase and platform/side contact custody rather than creating a separate contact system.
- First executable sonar acceptance should use this fixture after passive sonar search, per-sensor scheduling, acoustic target properties and contact creation/refresh are implemented. Add active-echo/AIR coverage as a separate follow-on case.


### December 18, 2026 — sonar step 1 operating state and EMCON (IMPLEMENTED; TESTS ADDED)

- Added an independent `EmconMode` and active-emission state to each physical sonar runtime. Catalogue active/passive fields remain capabilities, not current state.
- Scenario units now accept `emcon.sonar` values `active`, `passive` or `intermittent`; optional `emcon.sonars` maps physical sensor IDs to per-array overrides. Intermittent timing uses `sonar_period_sec` and `sonar_on_sec` (60/30-second defaults). Invalid modes/timing and unknown sensor overrides reject scenario load.
- Passive-capable arrays continue listening regardless of active sonar mode. Active-only arrays scan only while their active emission window is enabled. Each array retains its own scan cadence and intermittent clock.
- Sonar state is not coupled to radar EMCON. No sonar player-order/UI command was added; scenario control is the current configuration interface.
- Added regression coverage for passive-only, active-only and dual-capability arrays, intermittent transmission windows, scan eligibility and radar/sonar EMCON independence.
- Detection, acoustic target properties, active echo, AIR and contact fusion remain subsequent work; this step does not claim sonar detections are functional.


### December 18, 2026 — sonar step 2 target acoustic properties (IMPLEMENTED; TESTS ADDED)

- Added the ship-catalogue `game_attributes.acoustic_model` schema for passive noise class, active target-strength class, propulsion family, anechoic-coating knowledge and provenance.
- Added matching runtime enums and loading into `Entity`; Harpoon V class-to-modifier mappings are explicit. Unknown data is not silently assigned a signature.
- Populated all nine current ship catalogue records. Initial values are provisional estimates marked `estimated`; unknown anechoic coating is null. Existing CMO `characteristics.signatures` remain unchanged.
- Added runtime ultra-quiet/cavitation state flags, initially false; they are dynamic state and are not inferred from static platform records.
- Added regression coverage using `scenarios/twoship_sonar.json` for Krivak I and Victor III acoustic properties and modifier conversions.
- Sonar detection remains unimplemented. Step 3 must apply target speed/operating-state modifiers and evaluate passive detection; this is not a passing sonar contact test.


### December 18, 2026 — individual radar EMCON (IMPLEMENTED; LIVE CONTROL UI DEFERRED)

- Added per-physical-radar operating mode, current emission state and independent intermittent clock to `RadarSensorRuntime`.
- Platform `emcon.radar` remains the default. Optional `emcon.radars` maps fitted physical radar sensor IDs to `active`, `passive` or `intermittent`. Unknown sensor IDs and invalid modes reject scenario loading.
- Each overridden radar independently gates its scan scheduler and contributes an ESM-visible emission only while actually transmitting. Sensors without overrides inherit the platform mode. Radar damage still suppresses every radar on the platform in this increment.
- Per-radar intermittent clocks use the platform's `radar_period_sec` / `radar_on_sec` timing values (60/30-second defaults); independent timing values per sensor can be added later if needed.
- Added runtime regression coverage for active, passive and intermittent radar overrides while the platform default remains passive. No packet layout or live operator UI changed.


### December 18, 2026 — live per-sensor EMCON UI (IMPLEMENTED; BUILD VERIFICATION PENDING)

- Added a Sensors / EMCON table alongside the existing weapons table for every fitted physical radar, sonar array and ESM receiver on the controlled platform.
- Radar and sonar buttons cycle Active (green ON), Passive (red OFF) and Intermittent (yellow INT). ESM is displayed as read-only PASSIVE.
- Added protocol-v7 sensor inventory snapshot fields and targeted sensor-mode command fields. Server validates the command shape and resolves the physical sensor ID on the controlled friendly platform before applying it.
- Added regression coverage for targeted radar/sonar mode changes and sensor inventory publication.
- Existing platform-wide radar EMCON remains available as a default; changing one table row creates/updates only that sensor's override.


### December 18, 2026 — sonar Step 4: passive multi-platform fix (IMPLEMENTED; BUILD VERIFICATION PENDING)

- Added passive-bearing triangulation from recent sonar observations across distinct observing platforms.
- Multiple sonar arrays on one observer platform are retained as evidence but count as one viewpoint; at most one recent observation per observer enters a candidate pair.
- Pair constraints: 30-second observation freshness, 15-second maximum time skew, at least 15-degree crossing geometry, and forward intersection along both bearings.
- Accepted fixes update the existing side-owned track conservatively and remain distinct from ESM fix/bearing state. Individual platform/sensor custody is preserved.
- Added deterministic unit coverage for valid geometry and rejection cases. CI/live acceptance still required.

#### Tactical client visual acceptance — side picture and overlays

- [ ] In BLUE, RED and NEUTRAL clients, confirm only own exact tracks and the current side's published contacts appear on the plot; lost historical contacts are hidden by default and cannot be clicked until enabled.
- [ ] Confirm all current own-side ships draw enabled available rings, regardless of selection; foreign contacts never draw own-platform rings. Preserve the existing radar mode/damage and missing-data behavior.
- [ ] Confirm the default-visible Sensors / EMCON dock on the left shows the controlled ship's sensor inventory, updates on friendly selection, and clears on disconnect. View → Sensors / EMCON reopens it if closed.

Client-only changes; no simulation or protocol changes.

#### Diagnostic God Mode (G)

- [ ] Run local launcher; press G in each joined client. Confirm all living BLUE, RED and NEUTRAL units and in-flight missiles use authoritative positions, identity and side colors, without ESM history or uncertainty geometry.
- [ ] Confirm debug mode is read-only, has a persistent banner, and a second G restores the exact side-specific picture and command controls. Toggling one client must not change another.
- [ ] Start the server without `--debug-view`; G must be unavailable and no truth stream is sent. Verify a client disconnect clears debug data.

#### Neutral radar EMCON regression

- Fixed 16-bit narrowing of 32-bit catalog sensor IDs in snapshot publication and the client command path. Merchant navigation radar ID 999000019 now round-trips unchanged. Regression exercises neutral radar OFF/ON, independent ship control and foreign-side rejection. No wire-layout or protocol-version change.
- The platform radar selector is labelled Radar default; individual sensor overrides retain precedence. Sensor buttons show commanded mode and their tooltip reports actual emission state.
- [ ] Native acceptance: select each neutral merchant ship, cycle its individual radar OFF / INT / ON, and verify server EMCON events and god-mode position/range presentation.


## 4.5 project-wide carry-forward

The 2.4 stabilization and browser gateway integration are summarized in [Project Status and Handoff](PROJECT_STATUS_2.4.md). The consolidated [Harpoon MP 4.5 development punchlist](PUNCHLIST_4.5.md) carries forward open combat, sensor, contact, asynchronous, deterministic replay, SI/geographic, browser-gateway and optional Windows build work. Existing issue acceptance criteria in this document remain authoritative; the 4.5 punchlist groups them into a project-wide execution sequence.
