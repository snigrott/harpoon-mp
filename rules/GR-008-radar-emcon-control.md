> **Branch policy:** This document is maintained on the `version-2.4` branch only. All code, rules, tests, and documentation changes must target `version-2.4`. Follow [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# GR-008 — Ship EMCON, sensor operating modes and current emission

**Date:** 2026-12-17  
**Status:** Implemented; live client acceptance pending  
**Issues:** [#7](https://github.com/snigrott/harpoon-mp/issues/7), [#18](https://github.com/snigrott/harpoon-mp/issues/18)

## Decision

The ship-wide EMCON mode is an operator setting for all fitted radars and active-capable sonars. Current radar and active-sonar emissions are separate authoritative, time-dependent game states. The platform mode is the default for every fitted radar. An optional
`emcon.radars` map may initialize per-radar overrides from scenario data. Live
individual sensor orders remain independent until the operator issues a new
ship-level EMCON selection. That master selection clears radar overrides and
sets every fitted radar plus every active-capable sonar to the selected mode.
Passive-only sonar and passive ESM receivers are not changed. A later
individual sensor order creates a new independent override. Each individual
sensor retains its own configured scan interval and EMCON timing parameters.

| Mode | Meaning | Current emission behavior |
|---|---|---|
| **Active** | Applicable transmitting sensors are enabled. | Radar transmits unless damaged; active-capable sonar transmits on its configured scan schedule. |
| **Passive** | Applicable sensors do not transmit. | No radar or active-sonar emission; passive ESM/sonar reception remains available. |
| **Intermittent** | Applicable sensors alternate between transmitting and not transmitting. | Uses each platform/sensor's configured off/on cycle. |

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
current scope. ESM remains a passive receiver and is unaffected by either ship or
individual sensor EMCON. Radar and active-capable sonar state can be changed by
the live Sensors / EMCON controls.

## Client and compatibility

Unit Status, the Sensors menu and the friendly inspector show ship EMCON
separately from current transmission status. The EMCON master selector and context menu change only the
currently controlled ship. The master selector summarizes server-confirmed
applicable sensor modes: Active, Passive, Intermittent, or derived Mixed. Mixed
is display-only and cannot be ordered. ESM and passive-only sonar are excluded
from the summary. Snapshot updates block UI signals, so simulation
transitions are not retransmitted as operator orders.

Protocol v12 preserves the enum numeric values: Active=0, Passive=1 and
Intermittent=2; Preserve remains the zero command sentinel. The command field
now represents ship-level EMCON rather than a radar-only mode. The packet
layout is unchanged, but the protocol version is incremented so older clients
and servers cannot silently disagree about master-command semantics. Older
scenario spellings Continuous, Silent and off remain accepted as compatibility
aliases; new scenarios should use Active, Passive and Intermittent.

## Acceptance

- Active, Passive and Intermittent master selections apply to every fitted radar and active-capable sonar.
- Passive-only sonar and ESM receiver settings remain passive and available.
- Individual sensor orders remain independent until a new master selection clears radar overrides and resets applicable modes.
- Intermittent windows change current emission, not the selected mode; each sensor's configured scan cadence and timing parameters remain intact.
- Unrelated orders preserve the selected mode.
- Switching into Intermittent starts a fresh cycle; selecting it again does not. This applies to ship-level and individual sensor orders. A radar that already inherits Intermittent continues the ship's cycle when it is individually ordered to Intermittent.
- A damaged radar does not resume emissions.
- A passive ESM receiver detects an emitting target and stops receiving new
  evidence when that target stops transmitting.
- Confirm Active, Passive, Intermittent and derived Mixed status from mocked sensor inventories.
- Verify ship-selection isolation and server-confirmed snapshots for BLUE, RED and NEUTRAL.
- Confirm mode and transmission labels agree with server events. Verify with live Qt clients.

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
