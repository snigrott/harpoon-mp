> **Branch policy:** This document is maintained on the `version-2.4` branch only. All code, rules, tests, and documentation changes must target `version-2.4`. Follow [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# GR-001 — Categorical surface visibility horizon

**Date:** 2026-12-17  
**Status:** Implemented; live acceptance pending  
**Issue:** [#7](https://github.com/snigrott/harpoon-mp/issues/7)

## GR-014 Stage 1 update

The surface-specific runtime calculation is replaced by a domain-driven environmental path shared by radar and ESM. This rule's surface profile catalog and legacy scalar remain as compatibility inputs, not a separate surface horizon subsystem. The new `very_low` entry is an original provisional game height of 4 game metres; it is not a measured mast height. SUBMERGED has no electromagnetic path, and PERISCOPE uses Very Low only when a mast is exposed. See [GR-014](GR-014-general-sensor-contact-workflow.md) for the current workflow. The historical surface behavior below remains applicable to two surface platforms.

## Decision

Use platform-level, explicitly authored game horizon categories instead of individual measured antenna installation heights. Class-level categories approximate vessel profiles for gameplay; they remain independent of radar signature. Both surface participants contribute to a target-specific game visibility cap during eligible radar scans. The existing envelope, visibility modifiers and capability gates still apply. The horizon does not grant detection by itself.

The four legacy game categories remain available for backwards compatibility. All class defaults are stored in [database/game_horizon_classes.json](../database/game_horizon_classes.json) and loaded by [game_horizon.hpp](../shared/game_horizon.hpp) and documented in [GR-003](GR-003-ship-class-heights.md).

| Category | Representative game height (m) | Normalized contribution |
|---|---:|---:|
| waterline | 0 | 0.00 |
| low | 9 | 0.75 |
| standard | 16 | 1.00 |
| high | 25 | 1.25 |

Each contribution is now calculated as the square root of its representative height divided by the 16 m reference height (inside the square root). The existing scenario game-distance scalar and combination of both participants are unchanged. The four legacy representative heights were selected to reproduce the previous contributions exactly, not to model physical Earth propagation or the mounting height of any real ship. This provides one height table for tuning without duplicating hard-coded multipliers. No CMO attributes or proprietary radar line-of-sight table are imported.

## Data ownership and compatibility

- Ship JSON: `game_attributes.game_horizon_category`. Existing six records now explicitly select their class-level game category (GR-003); the designer may override these for game balance.
- Scenario unit override: `game_horizon_category`. An explicit override wins over ship data; absent ship data defaults to `standard`. Invalid categories are rejected. The previous optional numeric `game_horizon_elevation` is retired; scenarios using it must select an explicit category before loading. This avoids silently changing custom values.
- Scenario environment retains `game_surface_horizon_scale_nm` as a game-distance tuning scalar. Zero, null, or omission disables this optional cap. The bundled scenarios use 8.8, the physical 4/3-earth radar horizon (previously 10); see [GR-018](GR-018-altitude-and-depth.md).
- Sensor source records remain unchanged. Every attached radar reads the owning platform’s effective category at evaluation time; no per-sensor height is stored or copied. Own-platform display rings remain nominal game envelopes.

## Rationale and references

The tabletop Harpoon V section 4.2.2.2 uses a categorical line-of-sight abstraction; CMO v1.06 supports per-sensor mast-height information. They are design background, not implemented rule tables or evidence of calibrated MP behavior.

- [Harpoon V section 4.2.2.2 (rules reference)](https://www.rulespal.com/harpoon-v/rulebook)
- [CMO official update history](https://command.matrixgames.com/?page_id=6041)

Individual measured heights are not required for this original gameplay abstraction. It keeps the scope manageable and avoids conflating source data with game tuning. Exact physical and proprietary rule model validation is not claimed.

## Geographic migration follow-up (design pending)

[GR-007](GR-007-geographic-coordinate-model.md) adopts WGS 84 geographic coordinates and a shared spherical Earth approximation. Preserve the existing abstract horizon behavior during that migration, then reconcile the fictional curvature rule with the new geometry as a separate acceptance step. Do not double-count curvature or change scheduled observation order. The current code retains the documented game scalar; no real propagation calculation or radar tuning change was made.

## Acceptance

[Core tests](../tests/test_core.cpp) cover parsing, default and override precedence, invalid/retired inputs, representative height mapping, exact backward-compatible contributions, ordering of categories, scheduled scan boundary, both participants, existing visibility limit, opt-out and domain separation. Live verification remains outstanding. Air altitude behavior is explicitly deferred to [GR-002](GR-002-aircraft-altitude.md).
