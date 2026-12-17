> **Branch policy:** This document is maintained on the `version-2.4` branch only. All code, rules, tests, and documentation changes must target `version-2.4`. Follow [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# GR-002 — Aircraft altitude: continuous state, discrete gameplay bands

**Date:** 2026-12-17  
**Status:** Design decision; not implemented

## Decision

When aircraft simulation is implemented, store a continuous altitude (metres, explicit reference to mean sea level) in authoritative aircraft state and scenario initial conditions. Store terrain clearance separately if terrain is implemented. Do not store a redundant altitude category as mutable flight state.

Derive a discrete altitude band from that state only for rules that require a category. Define original, documented gameplay band boundaries in one place when the aircraft workstream is implemented; test boundary transitions and avoid rounding continuous movement. The gameplay band's identity is not automatically revealed to opponents.

## Rationale

Continuous altitude supports smooth real-time movement, ascent/descent, display and interpolation. A discrete representation for relevant game decisions makes outcomes predictable and regression-testable without requiring full physical sensor simulation. This is consistent with MP's continuous-time engine and its intentionally abstract gameplay model.

The alternative of storing only an altitude category loses information needed for smooth movement; applying continuous altitude to all gameplay rules from the start would couple aircraft movement to unvalidated sensor physics.

## Scope

This is a design reference, not an aircraft implementation. The current surface horizon update neither adds aircraft state nor modifies air-search or weapon behavior. No altitude band boundaries, real sensor performance values, or original proprietary rule tables are imported. Air horizon and flight behavior require their own implementation and acceptance work.
