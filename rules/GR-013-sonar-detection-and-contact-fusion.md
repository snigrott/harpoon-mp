> **Branch policy:** This rule is maintained on `version-2.4` only. Follow the [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# GR-013 — Sonar observations, acoustic detection and contact fusion

**Decision date:** December 17, 2026  
**Status:** Steps 1–6 implemented (provisional game model); presence-only presentation and advanced propagation pending; live acceptance pending  
**Implementation branch:** `version-2.4`

> **Superseded in part by [GR-022](GR-022-sonar-detection.md):** detection chances and ranges in Steps 3 and 5, and the intercept range in Step 6. Custody, scheduling, EMCON and fusion below still apply.

## Purpose and architectural decision

Sonar is a sensor family in the existing detection-and-contact phase, not a separate contact system. Each fitted physical sonar is represented independently at runtime. Successful observations are retained in the detecting platform's private custody record, then contribute to the same side-level fused contact used by radar and ESM. A target detected by several sonars or platforms still produces one side-owned contact.

**A successful sonar observation is contact evidence even when it provides only presence or a line of bearing. A position fix is an improvement to a contact, not a prerequisite for the contact to exist.** Presence-only evidence must not fabricate a bearing, range or position. Bearing-only evidence must be retained as a LOB. Independent observations from separated platforms may support a fix when their geometry and freshness permit.

## Distinct acoustic observation families

1. **Passive search sonar:** detects radiated acoustic energy from a target. Baseline output is bearing-only; a system with an explicitly declared ranging capability may additionally report range. Passive detection does not require the target to transmit.
2. **Active search sonar:** transmits an acoustic pulse and evaluates the returned echo. A successful echo may provide bearing and range, and the active transmission is detectable by opposing acoustic-intercept receivers.
3. **Acoustic intercept receiver (AIR):** passively detects an enemy active-sonar transmission. This is an emission observation, analogous in broad architecture to ESM detecting an active radar emitter. It is not a passive-sonar echo and must not be confused with the emitting platform's radiated-noise signature.

These evidence types remain distinct in the observation record and downstream characterization. Detection does not itself establish platform type, affiliation or identity.

## Sensor ownership and runtime

Each installed sonar has an independent runtime record containing sensor ID/name, active and passive capability, scan interval, independent scheduling state, active/passive nominal game ranges, array type, bearing measurement error and explicit passive-ranging capability. Initial array types are hull, towed, flank, variable-depth, dipping and sonobuoy; unknown catalog detail remains Unknown rather than guessed.

The source catalogue's `game_attributes.active` and `game_attributes.passive` are capability flags, not the current operating mode. Each physical sonar runtime now carries its own `operating_mode`, active-emission state and intermittent timing. Scenario `emcon.sonar` applies the platform default independently of radar EMCON; optional `emcon.sonars` entries keyed by physical sensor ID override that default for individual arrays. `sonar_period_sec` and `sonar_on_sec` configure each intermittent array's cycle (defaults: 60 seconds and 30 seconds). The accepted values are `active`, `passive` and `intermittent`. An override referencing a sensor not fitted to the unit is rejected. Per-array clocks are independent.

Passive-capable arrays continue listening in all three modes. Active-capable arrays transmit continuously in active mode, remain silent in passive mode, and transmit only during their own intermittent window in intermittent mode. A passive-only array never transmits, even if the platform setting is active. The per-sensor scan scheduler runs passive listeners continuously on their individual cadence and active-only arrays only while active emission is enabled. Pings use a separate cadence: one when a transmission window opens, then one per scan interval while transmitting, and never sooner than one interval after the previous ping. A transmitting array therefore always gets an echo opportunity in a window that opens at least one interval after its last ping. Radar EMCON does not alter sonar state. AIR remains a passive listener and is not gated by the receiving platform's sonar or radar mode.

## Acoustic model and staged assumptions

Target radiated-noise signature and active-sonar target strength are separate target properties. Target speed and acoustic-producing activity may modify radiated noise later; neither is to be inferred from radar cross-section. Detection eligibility, probability and measurement are sonar-family-specific even though scheduling, observation retention, custody and side-level contact fusion are shared.

The first detection increment uses open-water paths only. It must expose a propagation boundary so thermal layers, depth bands, baffles, convergence zones, bottom bounce and other acoustic effects can be added without rewriting contact custody. No physical propagation fidelity or equipment calibration is implied by provisional game ranges/probabilities.

## Contact custody and fusion

- Every successful sonar observation is stored in the observing platform's `PlatformContactRecord`, independently of another platform's detections.
- Sonar observations are bounded and replaced only according to the same physical sensor's observation history; another sonar's record is not overwritten.
- Any successful sonar evidence refreshes the side-level contact's evidence time, including presence-only and bearing-only evidence.
- Presence-only evidence can create/refresh a contact but contributes no geometry.
- One bearing creates/refreshes a bearing-level contact; it does not create a position fix, and it does not replace a position already held from any sensor family. The held position ages until a new positional observation or the stale timeout.
- A retained-bearing intersection corrects the track only when one of its bearings is new in this phase.
- Multiple fresh, geometrically suitable bearings from distinct observer platforms may support a passive fix. Multiple receivers on one platform do not create independent baselines.
- Active echo bearing/range is a positional observation, subject to its own provisional measurement uncertainty.
- AIR bearings describe the location of an active acoustic emitter and remain separately attributable from passive target-noise observations.
- Sensor-specific evidence is retained even when radar or another sonar currently provides a better contact solution.
- No observation copies authoritative target type, affiliation or identity into side-owned knowledge.

For now, platform-to-side sharing remains perfect and instantaneous, matching the radar/ESM model. Datalink delay, range, outage, routing and capacity are deferred.

## Detection phase

Sonar evaluation runs within the existing `DetectionAndContacts` phase after movement and planned actions. Do not introduce a second outer turn sequence. Each sonar independently evaluates eligible targets when its own scan is due. Active sonar transmission snapshots are made available to AIR receivers in the same phase. Passive sonar and AIR receivers are listeners and do not depend on the observer's radar state.

## Implementation sequence

See the sonar section in the [Harpoon V Combat Model Punch List](../docs/HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md). The implementation is deliberately staged: runtime/catalog loading; acoustic target signatures; passive search and presence/LOB custody; passive multi-platform fix; active sonar and echo observations; AIR interception; characterization evidence; advanced propagation and array-specific behavior.

## Verification requirements

Automated tests must prove independent sonar runtime loading, passive-only and active/passive capability mapping, independent scan scheduling, target-noise eligibility, presence-only contact creation, bearing-only contact creation without a position, independent platform custody, multiple-platform fix eligibility, active echo range/bearing, AIR emission detection, and separation of sonar evidence from ESM/radar. Include silence/expiry, sensor removal, target movement, scan staggering and deterministic iteration-order tests. Live multiplayer acceptance must confirm one stable contact designation, side-private event presentation and no authoritative truth leakage.

## Current limitations

Steps 1–3 establish independent sonar operation, target acoustic properties and passive target-noise detections. Step 4 adds multi-platform passive-bearing fusion. Step 5 adds independent active transmissions, a phase-local snapshot of actual emissions, active-echo detection and bearing/range positional observations. Target-strength probability factors and measurement errors are provisional gameplay values, not calibrated acoustic equations. The thermal layer, array depth and cavitation are implemented in [GR-018](GR-018-altitude-and-depth.md). Presence-only presentation, sea-state calibration and other array-specific constraints remain deferred.


## Step 2 implementation — target acoustic properties (December 18, 2026)

- Added optional `game_attributes.acoustic_model` to the ship schema: passive noise class, active target-strength class, propulsion family, anechoic-coating knowledge and data quality.
- Added matching runtime enums and Harpoon V modifier mappings: passive classes map to -6/-3/0/+3/+6; active target-strength classes map to -1/+1/+2/+3. Unknown remains explicit and is not promoted to a known signature.
- Scenario loading transfers these values into `Entity`; malformed values reject scenario loading. Missing fields remain Unknown.
- Added runtime ultra-quiet and cavitation flags. They start false and are dynamic state, not inferred from static catalogue values.
- Populated all current ship records with initial estimates, explicitly marked `estimated`. Unknown anechoic-coating fit is null. CMO `characteristics.signatures` are preserved and are not reinterpreted as target-noise modifiers.
- Added regression assertions using `twoship_sonar.json` for Krivak I and Victor III runtime values and modifier mappings.

This step does not implement detection probability, speed/cavitation adjustments, active echoes or contact generation. Replace estimates when authoritative acoustic data is established.


## Step 3 implementation — passive sonar search (December 18, 2026)

- Each due physical passive-capable sonar independently evaluates each opposing target. The sensor must declare the matching surface/submarine search capability; submarine-domain eligibility is derived internally from the platform record and is not copied into side-owned contact knowledge.
- Passive detection uses the target's Step 2 radiated-noise class plus runtime speed, ultra-quiet and cavitation state. Unknown noise signatures do not receive a fabricated default. The combined noise factor scales the effective envelope: 75% per scan at `nominal range x factor`, rising to 100% at zero range, and zero beyond the smaller of that distance and the catalogue maximum. Loud targets are easier to hear inside the catalogue maximum but never extend it.
- A successful scan creates a deterministic sensor-specific bearing observation. Passive range is included only when the sensor fit explicitly declares passive-ranging capability.
- Each observation is retained in the detecting platform's private custody and in the single fused side-level contact. Multiple arrays do not create multiple contacts and are not misfiled as ESM.
- A sonar-only detection creates a bearing-level contact with no inferred range, position fix, motion, classification, affiliation or PID. The plot anchor is a display-only point along the LOB, not a range estimate.
- The current probability curve and noise/speed/operating-state multipliers are provisional Harpoon-MP gameplay values, not calibrated Harpoon V or physical acoustic propagation. Sea-state/depth/thermal-layer/bottom effects, passive multi-platform triangulation, presence-only presentation, active echo and AIR remain later steps.
- Regression coverage checks independent arrays, per-array scan cadence, target noise classes, speed/operating-state modifiers, deterministic outcomes, unknown-signature suppression, platform custody and bearing-only contact creation. CI and live acceptance remain required.


### Client controls

Each fitted physical sonar appears in the Sensors / EMCON table. Its button changes only that array's active-emission mode; passive-capable arrays continue listening while active transmission is off. Intermittent mode uses that array's independent cycle. ESM receivers are displayed as read-only PASSIVE because their listening state is not controlled by radar/sonar EMCON.


## Step 4 implementation — passive multi-platform bearing fusion

- Retained sonar observations are evaluated together for a passive fix. A fix requires two forward-intersecting bearings from distinct observing platform IDs; multiple arrays on one platform are never treated as independent viewpoints.
- Candidate observations must be sharing-eligible, no older than 30 seconds, and within 15 seconds of one another. Geometry with less than 15 degrees of crossing angle is rejected; rays must intersect ahead of both observers.
- The best-conditioned valid pair is selected. The intersection is treated as a noisy positional measurement with provisional uncertainty derived from bearing error and crossing geometry. Existing positional tracks are corrected conservatively rather than replaced by raw triangulation jitter.
- Sonar-derived position is represented as a passive positional solution, distinct internally from the single-bearing SonarBearing state. It does not populate ESM-specific bearing fields, classification, affiliation, PID or motion.
- The existing side-owned contact remains singular; individual platform and physical-array sonar observations remain in their existing custody records.
- Regression coverage checks distinct-platform requirement, same-platform multi-array rejection, valid orthogonal geometry, stale evidence, poor crossing geometry and backward ray rejection.

Timing windows, angular threshold and uncertainty calculation are provisional gameplay values, not calibrated acoustic propagation or full covariance estimation. CI and live scenario verification remain pending.


## Step 5 implementation — active sonar echoes (December 18, 2026)

- Actual active transmissions are snapshotted per physical sonar for the detection phase, including emitter platform, sensor ID, range, search domains and timestamp. Step 6 AIR receivers can consume this snapshot; radar EMCON does not control it.
- Each due active-capable, transmitting array independently evaluates eligible surface/submarine targets within its own active range. Echo probability uses the target's separate active target-strength class; unknown strength does not receive an invented default.
- Active echoes use deterministic rolls salted separately from passive detections and retain measured bearing/range plus provisional uncertainty.
- Active echoes have separate platform custody and side-contact history. They are not inserted into passive bearing fusion or ESM records.
- A current echo can create/refresh the common side contact with a positional estimate, without copying target truth for motion, classification, affiliation or identity.
- The contact protocol distinguishes active-sonar echo solutions; protocol version is now 8.
- Automated regression covers emission snapshots, bearing/range echoes, custody separation, unknown target-strength suppression and the hard active-range limit. Calibration and live multiplayer acceptance remain open.

## Step 6 implementation — acoustic intercept (December 25, 2026)

- A passive sonar record with the `acoustic_intercept` capability is an intercept receiver. It needs no search role, and its own platform's EMCON does not affect it.
- On each due scan it is tested against the sonars that are actually transmitting. It hears a ping out to twice the transmitting sonar's active range, limited by its own catalogued range, because the ping travels one way to it and there and back to its sender. The factor of two is a provisional gameplay value.
- A detection is an `AcousticIntercept` bearing. It is kept with the passive sonar samples but marked by kind, never counts as domain evidence, and on its own classifies the contact as an emitter.
- Bearings from two platforms may form a fix under the Step 4 rules.
