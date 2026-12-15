# Harpoon V Combat Model Punch List

This document tracks the immediate Harpoon V fidelity work identified during the December 2026 sensor, ESM, weapons-release, missile-defense, and saturation testing.

Harpoon V is the rules/model authority. CMO/DB3000 remains a source for platform, sensor, and weapon parameters where appropriate. Source values and Harpoon-MP derived/game values must remain explicitly separated.

## Priority / dependency order

| Priority | Issue | Workstream | Depends on | Status |
|---|---|---|---|---|
| P0 | #4 | Persistent side-owned contact and fire-control solution model | — | VALIDATING |
| P0 | #5 | Missile midcourse and terminal seeker states | #4 | OPEN |
| P0 | #6 | Seeker/countermeasure soft-kill resolution | #5 | OPEN |
| P1 | #7 | Radar scan timing, horizon, capability and environmental limits | #4 | OPEN |
| P1 | #8 | ESM generation, bearing accuracy and emitter-dependent detection | #4 | OPEN |
| P1 | #9 | Point-defense mount/ammunition/debris completion | — | OPEN |

## P0 — Contact and fire-control architecture — Issue #4

Implemented / validating:
- Per-side persistent contacts with distinct ESM LOB, passive-fix and active-radar solution states.
- Estimated position, persisted uncertainty, source ESM platform IDs, timestamps and aging.
- Fire-control quality with stale-track degradation.
- Weapon release and manual gunfire based on side-owned contact/FCS range rather than hidden target coordinates.
- Persisted observed emitter state rather than stale snapshots reading current authoritative emitter state.
- Protocol distinguishes friendly/exact, bearing-only, passive-fix and radar-track solutions.
- Tactical plot renders ESM LOBs independently of the primary solution and passive-fix uncertainty ellipses.

Remaining validation:
- Confirm Linux/macOS CI after the protocol/rendering changes.
- Live-client verification of LOB and ellipse visibility under single-LOB, passive-fix and radar+ESM cases.

Regression case:
Petrov repeatedly alternated LOST → PASSIVE ESM FIX (2 LOBs) → LOST as its intermittent emitter changed state. A valid established fix must instead persist and degrade.

## P0 — Missile guidance and terminal seekers — Issue #5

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

Current problem:
- Detection is effectively `range <= derived_detection_range`.
- It is evaluated continuously rather than on sensor scans.
- No radar horizon is applied.
- Runtime chooses the best active radar without adequate capability filtering.
- Environmental modifiers are not represented.

Required:
- Use sensor scan interval.
- Surface radar horizon.
- Sensor capability filtering.
- Apply the correct Harpoon V target-signature definitions and radar-specific detection procedure; do not assume a CMO maximum-range value is automatically the large-surface-target calibration point.
- Keep the fourth-root RCS relationship only where supported by the Harpoon V radar model, with documented/calibrated reference inputs and model version.
- Calculate the surface radar horizon from observer and target antenna heights; apply it as a detection cap, not as a replacement for the radar detection procedure.
- Filter by explicit sensor role/capability (surface search, air search, fire control, etc.); an air-only radar such as AN/SPS-49 must not become a surface-search sensor merely because it is active.
- Apply the appropriate Harpoon V environmental/clutter conditions, including sea/land/rain clutter and atmospheric ducting where the rules call for them; scenario/environment state belongs outside individual sensor source records.
- Treat scan interval as a scheduling input and ensure contacts are generated only on eligible scans/detection phases.
- Radar detection must initially report only what the radar provides (range/bearing); do not expose exact authoritative coordinates or grant immediate fire-control-quality tracking.
- Implement the Harpoon V tracking progression: an initial detection is not a completed track; tracking over the required Tactical Turn(s) develops approximate course/speed and improved solution quality.
- Keep CMO source parameters separate from Harpoon-MP derived values, and mark any calibration assumptions as derived rather than source facts.

## P1 — ESM/ES detection and passive geolocation — Issue #8

Current problem:
- ESM uses fixed receiver ranges such as 400/500 nmi.
- Bearings are calculated perfectly from true target coordinates.
- Two receivers separated by >0.05 nmi can qualify as a fix regardless of crossing geometry, generation, timing, or data link.
- Current uncertainty ellipse is an approximation.

Required:
- ES/ESM generation.
- Bearing accuracy.
- Emitter-dependent detection.
- Cross-fix timing/data-link eligibility.
- Noisy measured bearings.
- Geometry/covariance-derived uncertainty ellipse.
- Harpoon V generation effects on passive solution quality.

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

Do not implement until the current contact/ESM debugging is complete:

- Add explicit SELF DEFENSE / FORMATION DEFENSE / AREA DEFENSE behavior.
- Formation defense should permit an escort to engage a hostile missile threatening another friendly unit when the missile enters the escort's valid weapon engagement envelope.
- Require a valid side-owned/local or explicitly shared track/FCS; formation membership must never grant hidden authoritative target data.
- Threat priority should favor missiles inbound on self, then protected/high-value formation units, then other formation members, subject to WCS/WRA, weapon readiness, ammunition reserve and engagement capacity.
- Apply the doctrine generically to both sides; do not special-case Petrov or Slava.

## Tactical display enhancements

Planned after the current contact-model stabilization:

- Selected-unit weapon range rings for quick engagement-envelope awareness.
- Selected-weapon engagement envelope/arc display, shown on demand to avoid tactical-plot clutter.
- Interactive range/bearing measurement tool reporting nautical miles and bearing between map points.
- Selected-contact range/bearing readout relative to the selected friendly platform.
- Range displays must respect contact quality: exact/estimated ranges for positional tracks, uncertainty-aware estimates for passive fixes, and no invented range for a single ESM LOB.
- Selected-contact information panels use a common field layout for both sides; hostile fields are filtered by contact knowledge/PID while friendly units retain full status/inventory data.
- Lost-contact presentation fade is configurable; current default is 15 seconds.
- Unknown surface and missile contacts use stable NATO-phonetic track designators until PID. ESM emitter correlation may support future PID but must not reveal database identity merely from detection.
- Detection, classification, and positive identification remain distinct. Sensor detections must not reveal authoritative side, class, name, or database identity unless the contact has legitimately acquired that information.

These are presentation aids only. They must not expose authoritative target coordinates or bypass fog-of-war/contact uncertainty.

## Recently corrected behavior

These fixes should remain covered by regression testing:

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
- Do not infer friendly/hostile affiliation from authoritative target side at initial detection; retain unknown affiliation until supported by classification/identification evidence.

## Implementation rule

Do not solve these items by adding ship-specific special cases. Sensor, contact, FCS, seeker, countermeasure, and defense behavior should be data-driven and reusable across platforms.

When a workstream is completed:
1. update its GitHub issue with implementation/validation notes;
2. add or update regression tests;
3. mark the row above DONE;
4. record any remaining simplifications in the issue and this punch list.
