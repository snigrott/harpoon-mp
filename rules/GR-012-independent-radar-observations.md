> **Branch policy:** This rule is maintained on `version-2.4` only. Follow the [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# GR-012 — Independent radar observations and fused contacts

> **Changed by [GR-020](GR-020-radar-and-esm-detection.md):** surface contacts inside radar range are always detected, and rain is clutter instead of a probability factor.

**Decision date:** December 17, 2026  
**Status:** Implemented; Debian/macOS CI, live multiplayer acceptance and model calibration pending  
**Implementation:** `shared/sim_core.hpp`  
**Regression coverage:** `tests/test_core.cpp`

## Decision

Every installed search radar is an independent sensor. During a detection phase, each radar is evaluated against its own scan schedule, search role, target-domain envelope, signature envelope, current platform emission state, and applicable game environment/horizon limits. A successful radar produces its own observation event. Multiple radars may independently observe the same target during one phase.

Each observing platform maintains its **own contact custody record per target**. Its radar observations are retained in that platform's private sensor log. The game engine combines the current observations from all friendly platforms into **one fused side-level contact per target**. The side-level contact is not a substitute for the platform records: one ship's detection must never refresh or fabricate another ship's local custody. For now, the model assumes perfect, instantaneous datalink sharing; actual link availability, delay and failure are deferred.

## Sensor eligibility and detection

- The observing platform must be alive, not a missile, and currently transmitting. Radar damage and EMCON are resolved before the sensor phase.
- Each radar must independently be due according to its own scan interval.
- Surface-search and air-search capabilities are distinct. A surface-only envelope must never be used for an air target, or vice versa. Fire-control-only sensors do not initiate search contacts.
- Eligibility is resolved before detection probability: sensor/domain capability, nominal signature envelope, scenario visibility, path-specific terrain restriction and applicable radar horizon. A zero terrain factor is a hard obstruction; partial terrain factors reduce the effective envelope.
- Weather is a separate degradation check. Its radar factor multiplies the per-sweep probability after eligibility succeeds; it does not shrink the nominal radar envelope. Thus an in-range target may be blocked by an island, or remain eligible but have a reduced chance of detection in rain.
- The deterministic detection roll is keyed by target ID, observer platform ID, sensor ID and scan time. Another radar's presence, success, or iteration order cannot change this sensor's outcome.
- A radar that is not due, not transmitting, damaged, outside its role/domain, or outside its effective envelope creates no radar observation.

## Provisional probability and measurement model

The current provisional gameplay probability curve is:

`P_{base} = 1 - 0.25 (R / R_{max})^2`

for \(0 \le R \le R_{max}\), and zero outside the eligible envelope. The final per-sweep probability is `P_d = P_base × weather_factor`. Thus the clear-weather envelope boundary is 75%; rain degrades the chance of a successful return without silently moving the range boundary. Terrain remains a separate eligibility modifier: zero blocks the path, while a partial terrain factor reduces \(R_{max}\). This is a provisional game-balance model, **not** a Harpoon V probability table or equipment calibration.

Range and bearing measurement errors are independent for every scan, uniform within ±0.20 nmi and ±0.20 degrees, and deterministic per target/platform/sensor/scan to preserve reproducible tests. A constant offset per sensor is not allowed: it would never average out, while the reported uncertainty would say that it had. The one-sigma values used for fusion are the matching 0.12 nmi range and 0.12 degrees bearing. They are provisional model assumptions, not sourced equipment specifications.

## Observation retention and contact fusion

Each successful observation records:
- observer platform and sensor identity;
- observation time and observer position;
- measured range and bearing;
- final per-sweep detection probability and deterministic roll;
- provisional range and bearing uncertainty.

Each platform-owned custody record retains its latest successful observation per physical radar, bounded to 32 observations. The side-level fused contact also retains the latest successful observation per observer/sensor pair for fusion and diagnostics. Replacing one sensor's sample does not delete another sensor's sample or another platform's custody.

Co-temporal observations are converted to the common game coordinate frame and combined using inverse-variance weighted Cartesian position estimates. The reported uncertainty contracts as independent observations contribute. This is a provisional scalar-weighted fusion approximation; correlated platform navigation error, anisotropic covariance propagation and covariance intersection are not implemented.

Observations from different scan times are **not** silently treated as simultaneous. A scan that occurs alone updates the contact from that measurement alone; older sensor records remain evidence/history but do not pull a moving target's current position toward a stale measurement.

## Sensor-specific continuity and loss

Each platform's local radar log retains its own observations. The fused side contact retains motion continuity and track-start time separately for each observer/sensor pair. The selected primary observation is the successful observation with the highest detection probability (stable ID tie-break). Track continuity still requires a second observation from one sensor within the 60-second window.

Position and motion are estimated once per side track, by the filter described in GR-014 Block 3C. Raw co-temporal radar plots are its input; they are not smoothed per sensor first.

Loss, removal or temporary ineligibility of one radar does not delete the contact or erase another radar's observation/continuity. Old per-sensor motion state expires after 60 seconds. The side contact continues to age under the existing contact persistence rules.

## Privacy and classification boundary

Platform custody records, fused radar observation records and authoritative target IDs remain server-side. Clients receive side-scoped contact handles and side-private observation event text; no authoritative target ID, true position, affiliation or platform classification is added to the radar event. Sensor role/domain eligibility may use authoritative target domain internally; the eligibility decision itself is never copied into side knowledge. An observing platform may classify domain (surface, air or subsurface) from two or more observations by a physical sensor with one exclusive search role. Dual-role and fire-control-only sensors, and conflicting roles, leave the contact unclassified. This is domain evidence only: it never establishes affiliation, missile status or PID. Because detection is domain-gated, exclusive-role classification is currently error-free; misclassification is not modelled.

## Acceptance

Automated regression coverage includes:
- independent detections from two radars on one platform, retained as two observations but one contact;
- deterministic per-sensor rolls, sensor-failure independence, iteration-order invariance, weather probability degradation and a 50,000-sample base-probability sanity check;
- hard terrain obstruction and partial terrain-envelope reduction, independently of weather degradation;
- co-temporal multi-radar position/uncertainty fusion;
- staggered scan schedules, sensor removal and continuity through the remaining radar;
- mixed surface/air search fits with no cross-domain range borrowing.

The Debian and macOS CI matrix builds the server, client and test targets and runs the registered CTest suite. Live multiplayer acceptance remains required for two surface radars, mixed search roles, staggered scans, EMCON/damage transitions, sensor loss, target movement and side-private event presentation.

## Deferred model work

Do not mark these as calibrated or implemented by GR-012:
- Harpoon V/equipment-specific probability tables and measurement accuracy;
- correlated navigation uncertainty and full covariance fusion;
- asynchronous multi-sensor fusion with motion compensation;
- statistical false-alarm/clutter modelling and scan/dwell physics;
- physical propagation, ducting and equipment-specific radar horizon validation.
