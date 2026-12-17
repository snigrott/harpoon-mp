> **Branch policy:** All current work and updates must use `version-2.4` only. Follow the [Development Workflow](DEVELOPMENT_WORKFLOW.md).

# Harpoon MP 2.4 — SI and geographic architecture roadmap

Baseline: preserve version-2.3 at its existing branch. 2.4 is a development
branch, not an accepted release. The five-event architecture remains unchanged.

## Sensor carryover from 2.3

#4, #10, #13 and the #7 radar baseline are complete. **GR-012 independent radar observations, co-temporal multi-radar fusion, per-sensor continuity, mixed surface/air coverage, and the separation of terrain eligibility from weather-based detection degradation are implemented**; Debian/macOS CI and live multiplayer acceptance remain. Complete [#8 passive ESM](../rules/GR-011-passive-esm.md) verification next, then implement #14 evidence-based classification. Coastline work waits for completion of all remaining sensor and contact work. See the [master punch list](HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md) and [GR-012 rule](../rules/GR-012-independent-radar-observations.md).

| Work package | Status |
|---|---|
| GR-009 unit standard and conversion helpers | Implemented |
| GR-012 independent radar observations, co-temporal fusion and environmental detection checks | Implemented; Debian/macOS CI and live acceptance pending |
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
