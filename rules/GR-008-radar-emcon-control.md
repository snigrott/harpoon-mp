> **Branch policy:** This document is maintained on the `version-2.4` branch only. All code, rules, tests, and documentation changes must target `version-2.4`. Follow [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# GR-008 — Ship EMCON, sensor operating modes and current emission

**Date:** 2026-12-17  
**Status:** Implemented; live client acceptance pending  
**Issue:** [#7](https://github.com/snigrott/harpoon-mp/issues/7)

## Decision

The ship-wide EMCON mode is an operator setting for all fitted radars and active-capable sonars. Current radar
emission is a separate authoritative, time-dependent game state. The platform mode is the default for every fitted radar. An optional
`emcon.radars` map may initialize per-radar overrides from scenario data. Live
individual sensor orders remain independent until the operator issues a new
ship-level EMCON selection. That master selection clears radar overrides and
sets every fitted radar plus every active-capable sonar to the selected mode.
Passive-only sonar and passive ESM receivers are not changed. A later
individual sensor order creates a new independent override. Each individual
sensor retains its own configured scan interval and EMCON timing parameters.

| Mode | Meaning | Current emission behavior |
|---|---|---|
| **Active** | Radar is enabled and capable of transmitting/searching. | Transmitting unless damaged. |
| **Passive** | Radar is not transmitting. | No radar emission. Passive ESM reception remains available. |
| **Intermittent** | Radar alternates between transmitting and not transmitting. | Uses the scenario-defined off/on cycle unless damaged. |

The platform intermittent schedule and each still-overridden radar's independent
intermittent schedule are evaluated in Platform Movement before Detection and
Contacts. Active-capable sonar uses its own configured intermittent cycle. Each physical radar's own emission state gates its scan scheduler and
is included independently in the ESM emitter snapshot. Entering Intermittent
starts a new cycle; reselecting it does not restart the cycle. Existing
scenario timing is retained across mode changes. A ship without explicit
interval settings uses the existing 60-second period and 30-second on-window
defaults. These are game settings, not equipment parameters.

Damage prevents emission irrespective of the requested mode. The friendly
snapshot reports requested mode, current emission and damage independently.
Foreign contacts report only observed emission evidence; they do not receive
the target's commanded mode or damage state.

## Passive ESM

ESM is a passive receiving function and is normally available continuously.
The receiving ship's radar mode does not turn ESM off: a ship in Passive radar
mode can still detect another platform's active radar. Conversely, ESM receives
no new radar-emission evidence from a target whose radar is Passive, damaged,
or currently in the off portion of its Intermittent cycle.

Data-link, communications and other emitter controls are outside this rule's
current scope. ESM remains a passive receiver and is unaffected by either platform or
individual radar EMCON. Per-radar state is configured in scenario data; a live
operator control surface is deferred.

## Client and compatibility

Own Ship, the Sensors menu and the friendly inspector show the commanded mode
separately from current transmission status. The EMCON master selector and context menu change only the
currently controlled ship. The master selector summarizes server-confirmed
applicable sensor modes: Active, Passive, Intermittent, or derived Mixed. Mixed
is display-only and cannot be ordered. ESM and passive-only sonar are excluded
from the summary. Snapshot updates block UI signals, so simulation
transitions are not retransmitted as operator orders.

Protocol v6 enum numeric values are unchanged: Active=0, Passive=1 and
Intermittent=2; Preserve remains the zero command sentinel and the three mode
orders retain their existing numeric positions. This is a source-level
terminology correction, not a packet-layout or wire-value change. Older
scenario spellings Continuous, Silent and off remain accepted as compatibility
aliases; new scenarios should use Active, Passive and Intermittent.

## Acceptance

- Active transmits unless the radar is damaged.
- Passive never transmits, while the ship's ESM receiver remains available.
- Intermittent windows change current emission, not the selected mode.
- Unrelated orders preserve the selected mode.
- Switching into Intermittent starts a fresh cycle; selecting it again does not.
- A damaged radar does not resume emissions.
- A passive ESM receiver detects an emitting target and stops receiving new
  evidence when that target stops transmitting.
- Confirm mode and transmission labels agree with server events and switching
  controlled ships displays the correct mode. Verify with two live Qt clients.

Scenario example:

```json
{
  "emcon": {
    "radar": "passive",
    "radars": { "1201": "active", "1202": "intermittent" },
    "radar_period_sec": 60,
    "radar_on_sec": 15
  }
}
```

The map keys are fitted physical radar sensor IDs. Unknown IDs and invalid
modes reject scenario loading. Per-radar intermittent clocks are independent;
the period/on-window values are shared defaults in this increment. Sensors
without an override inherit the platform mode. The existing platform-level
snapshot field remains a summary/default, while actual ESM detection uses the
current emission of each physical radar.

No detection envelopes, combat values, sensor performance calibration or
geographic rules change. A master EMCON order changes only operating modes and
clears individual radar mode overrides; it does not alter equipment scan
intervals or configured intermittent period/on-window values.


### Client controls and wire representation

Friendly platform snapshots publish the fitted physical radar inventory and each radar's effective EMCON mode. The Sensors / EMCON table sends a targeted command by physical sensor ID; it does not alter other radars or the platform default. The ship-level EMCON command and sensor snapshot structures use protocol version 12.
