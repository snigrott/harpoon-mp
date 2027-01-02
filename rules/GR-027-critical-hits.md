# GR-027 — Critical hits, fire and flooding

**Date:** 2026-12-25  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V sections 8.5 and 14.1–14.5; *Harpoon V Expanded Critical Hit Tables*, 1 March 2026, © Admiralty Trilogy Group; see [SOURCES.md](../SOURCES.md)

## Decision

A hit can wreck equipment, start fires and open the hull. This replaces the
stand-in that knocked out search radar at half damage.

## How many

Damage is compared with the hull points left after it. The bigger the share, the
more critical hits. A hit worth less than 1% of the original points causes none.

- **Missiles** of 10 points or more always start a fire. Their airframes add
  D6/3, D6/2 or D6 critical hits, at 10, 25 and 45 points. Halves round up.
- **Torpedoes** always flood a surface ship.
- **Guns** are counted once for each three minutes of fire. Guns of 65 mm or less
  cannot cause every kind.
- A hit worth three times what is left leaves at most 10% of the hull.

## What they do

| Hit | Effect |
|---|---|
| Weapon | One mount is lost, or its director. One in ten mounts with ammunition explodes; a magazine explosion sinks the ship |
| Sensor | One radar, sonar or ESM receiver, or the decoys, is lost |
| CIC | All sensors but navigation radar, and all weapons but self-directed guns, are lost |
| Engineering | Top speed drops one step (two with a single shaft), a small fire may start, and power may fail for 30 minutes to 3 hours |
| Bridge | No helm orders for 3 to 9 minutes; navigation radar lost; a small fire may start |
| Rudder | Jammed, with three chances to free it, or disabled: a third of top speed |
| Cargo | Merchants only. Crude oil burns |
| Pressure hull | Submarines only. Sinks at once, or half the time above 100 m surfaces and sinks within an hour |

Without power a ship stops and has no weapons or sensors. An underwater hit worth
10% of the hull makes a quiet ship or submarine noisy.

A torpedo ruptures a submarine's pressure hull 70% of the time, or 80% at 533 mm
and above. Rockets do so 15% to 30% of the time against the current submarines.

## Fire and flooding

Each is a percentage of the original hull points. That much is lost in the first
nine minutes and again every 30 minutes until it is out. The rulebook applies it
in steps; the game spreads the same loss evenly over the time. Flooding from an
underwater hit takes its first loss at once.

After nine minutes, then every 30, the crew fights the damage. Light damage
usually shrinks and heavy damage usually grows. Older ships cope less well
(`in_service_year`).

- **Major fire:** worse above 15 knots. A submarine must surface.
- **Major flooding:** 15 knots at most. A submarine must stay above 50 m.
- **Overwhelming fire:** the magazines are flooded and all weapons are lost.
- **Overwhelming flooding:** one chance in four of capsizing each time.

## What each side sees

The owner gets one message per hit and a line in the Unit Status card. The
attacker is told only that the weapon hit.

## Data

- `mounts` on a ship's weapon: how many launchers or guns share the quantity.
  A lost mount takes its share. Counts are from public references.
- `in_service_year`, `single_shaft`, `double_hull` and `cargo` on ships.

## Limitations

- Merchants count as such only if they have `cargo`.
- Armor, aircraft carriers and aircraft aboard are in [GR-061](GR-061-armor-and-flight-decks.md).
- Not modelled: small craft, communications, repairs after battle, help from
  other ships, moving weapon crews to damage control, slow helm after a bridge
  hit, and loss of depth control.
- Missiles sharing one launcher, such as the Perry's Mk 13, are lost separately.
- Tubes and canisters explode with at most four weapons.

## Damage module refinements

Fragments from cluster weapons, anti-radiation bursts and intercepted missiles now share the same runtime. Armor protects internal compartments; exposed sensors remain vulnerable, and fragment hits cannot initiate a weapon magazine explosion or penetrate to aircraft in a hangar. Direct penetrating hits retain the existing behavior.

A bridge casualty leaves a degraded helm after the crew regains control. In this continuous-time implementation a new heading is queued for two minutes, with a later order replacing the pending course. Collision/grounding avoidance and crash stops are exempt. Full repair after the engagement, radio casualties and mutual firefighting assistance remain open.

### Campaign repair (D1)
A quiet surface ship with repairable casualties works on one system at a time. A new hit or active fire/flood interrupts the repair clock. The original real-time campaign interval is two hours scaled by remaining hull integrity. Restore propulsion, bridge, steering, disabled sensor hardware or weapon mounts, without creating ammunition or repairing structural damage. Dockyard-only damage is not repaired at sea. This is a campaign adaptation, not a turn-table transcription.

### Communications and mutual aid (D4)
Radio equipment can suffer a separate communications casualty on a combat sensor hit; it is not counted in the sensor inventory. A disabled radio blocks radio and wire communication, but not local observations or optical signals; a repairable casualty can be restored by the D1 repair queue. CIC destruction is dockyard work. Friendly undamaged ships maintaining a close, slow, compatible approach beside a burning ship establish firefighting assistance after five minutes. Losing station ends the benefit. These are original continuous-time approximations with one helper and a common radio equipment state, not distinct historical radio nets.
