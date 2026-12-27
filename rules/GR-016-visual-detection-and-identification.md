# GR-016 — Visual detection and positive identification

> **Changed by [GR-021](GR-021-visual-detection.md):** sighting ranges, chances and recognition now follow Harpoon V 5.8. The Range section below is superseded; the contact steps, lookouts and optics still apply.

**Decision date:** December 25, 2026
**Status:** Implemented (provisional game model); live multiplayer acceptance pending
**Branch:** `version-2.5`
**Issue:** #14

## Decision

A contact progresses in separate steps. Each step needs its own evidence.

| Step | Shown as | Evidence |
|---|---|---|
| Detected | `CONTACT 01` | Any sensor observation |
| Classified | `SKUNK 01`, `BOGEY 01`, `GOBLIN 01` | Two observations from a sensor with one exclusive search role, or one sighting |
| Emitter only | `EMITTER 01` | ESM or acoustic intercept, with no domain evidence |
| Identified | Platform name | A sighting inside recognition range |
| Affiliation | `UNKNOWN`, `NEUTRAL`, `HOSTILE`, `FRIENDLY` | The operator's assessment only |

Identification never sets affiliation. The authoritative side of a platform is never copied into side knowledge. Once established, identification is kept for the life of the contact.

## Who can see

- Every catalogue ship, submarine and aircraft has one lookout, scanning every 10 seconds. Lookouts see nothing from periscope depth or below.
- Fitted `electro_optical` sensors with the `visual_search` capability, such as periscopes, also work at periscope depth. Their catalogued range is an upper limit. Director cameras without that capability need a cue and do not search.
- Submerged platforms and periscopes are not visible.

## Range

| Target size class | Clear-weather sighting range |
|---|---:|
| Large | 12 nm |
| Medium | 10 nm |
| Small | 7 nm |
| Stealthy | 5 nm |
| Very small | 3 nm |

- Recognition needs 40% of the sighting range or less. Missiles are sighted but never identified.
- Rain multiplies the range by 0.7 (light), 0.4 (moderate) or 0.2 (heavy).
- The surface horizon and hard terrain screens also limit sight.
- Per-scan probability uses the common curve: 75% at the edge, rising to 100% at zero range.
- A sighting gives a bearing (one-sigma 1°) and a range estimated by eye (one-sigma 15%). It is a positional measurement for the GR-014 track filter, published as a passive fix.

All values are original provisional game values, not Harpoon V table data. The radar size class stands in for apparent size until the catalogue has a visual one. Night, visibility and size are in [GR-021](GR-021-visual-detection.md). Sun angle, misidentification and IFF are not modelled.

## Console

The server lists one line per contact: `CONTACT 01 > SKUNK 01 > SS Neverskink (NEUTRAL)   [radar, visual]`. A step that has not been reached reads `unclassified` or `not identified`. Each change is also logged as a `[PROGRESS]` event. The log file keeps the full `[LINEAGE]` record with the observer and sensor behind each step.
