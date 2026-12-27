> **Branch policy:** This document is maintained on the `version-2.4` branch only. All code, rules, tests, and documentation changes must target `version-2.4`. Follow [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# GR-002 — Aircraft altitude: continuous state, discrete gameplay bands

**Date:** 2026-12-17  
**Status:** Initial scenario altitude and operating-domain state added in GR-014 Stage 1; continuous climb and descent implemented in [GR-018](GR-018-altitude-and-depth.md); gameplay bands for speed and fuel are in [GR-049](GR-049-flight-and-fuel.md).

## Decision

When aircraft simulation is implemented, store a continuous altitude (metres, explicit reference to mean sea level) in authoritative aircraft state and scenario initial conditions. Store terrain clearance separately if terrain is implemented. Do not store a redundant altitude category as mutable flight state.

Derive a discrete altitude band from that state only for rules that require a category. Define original, documented gameplay band boundaries in one place when the aircraft workstream is implemented; test boundary transitions and avoid rounding continuous movement. The gameplay band's identity is not automatically revealed to opponents.

## Rationale

Continuous altitude supports smooth real-time movement, ascent/descent, display and interpolation. A discrete representation for relevant game decisions makes outcomes predictable and regression-testable without requiring full physical sensor simulation. This is consistent with MP's continuous-time engine and its intentionally abstract gameplay model.

The alternative of storing only an altitude category loses information needed for smooth movement; applying continuous altitude to all gameplay rules from the start would couple aircraft movement to unvalidated sensor physics.

## Scope

This is not a full aircraft implementation. GR-014 Stage 1 accepts optional nonnegative `altitude_m` (MSL) for AIR and uses it in the existing abstract game horizon when both profiles are defined. Legacy airborne entities without altitude retain the previous uncapped air envelope. Missiles launched by the engine are not legacy entities: they take `game_attributes.flight_altitude_m` from the weapon record when authored, otherwise the existing `very_low` game profile height, so the radar and ESM horizon applies to them. Altitude band boundaries, physical propagation and acceptance work remain deferred. No real sensor performance values or proprietary rule tables are imported.
