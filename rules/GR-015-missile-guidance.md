# GR-015 — Missile launch solution, seeker search and bearing-only launch

**Date:** 2026-12-24
**Status:** Implemented for active-radar anti-ship missiles; live acceptance pending
**Issue:** [#5](https://github.com/snigrott/harpoon-mp/issues/5)
**Implementation:** [game_missile_guidance.hpp](../shared/game_missile_guidance.hpp), [sim/launch.cpp](../shared/sim/launch.cpp), [sim/missiles.cpp](../shared/sim/missiles.cpp)

## Decision

A missile with a modelled active-radar seeker flies on the launch solution and then on its own seeker returns. It never reads the assigned target's true position. Terminal homing starts only after the seeker detects a ship through the same radar detection path that platform radars use.

| State | Steering | Seeker |
|---|---|---|
| Midcourse | To the frozen aim point, or along the launch bearing | Silent |
| Search | Same course | Radiating, no lock |
| Terminal | On the seeker's measured bearing | Radiating, locked |

This applies to weapons whose `seeker_emission` declares `active_radar` with a known activation phase. Other missiles are steered by their launcher.

## Command and laser guidance

SS-N-14, AS-7 and APKWS have no radar seeker. The launcher steers them to where its side's track says the target is, led by the track's own motion (Harpoon V 7.4.1, 9.6.8). They never use the true position.

- Guidance needs the launcher, with power, the target within its radar horizon (7.4.1; otherwise the launch is refused), and a track whose position is at most 30 s old (PROVISIONAL).
- Without either, the missile flies on to the last place it was sent to, then straight ahead until its fuel ends. It takes commands again if the track returns.
- An infrared seeker (SS-N-14 against ships) finds the target by itself within 2 nm and 45° of its nose (PROVISIONAL).

## Launch

- **Positional:** the aim point is the side's own track, led by the track's own measured motion. It is frozen at release.
- **Bearing-only:** allowed when the contact is bearing-only quality, `fire_control.bearing_only_launch` is `true`, `director_required` is not `true`, and the seeker is modelled. A null permission is unverified and is refused.
- A positional launch is refused inside the weapon's catalogued `min_range_nm`.
- A bearing-only launch uses the firing platform's own newest ESM, sonar or first-plot radar bearing, at most 30 seconds old (or the ESM sample's validity under GR-011). Another platform's bearing starts elsewhere and cannot be used.
- Refusals use only the side's classification, never the target's true domain or range.
- Bearing-only launch is a manual order. Automatic doctrine still requires a positional solution.

## Seeker activation

A player can choose another moment for one shot ([GR-047](GR-047-weapon-paths.md)).

The catalogue's `rf_emission_activation_phase` decides when the seeker radiates. Once on, it stays on.

- `launch`: at release.
- `midcourse`: after half the weapon's maximum range, or at the terminal distance if that comes first.
- `terminal_acquisition`: a quarter of maximum range (at least 2 nm) from the aim point. This is the existing convention, now measured to the aim point and not to the true target.
- A bearing-only launch has no range, so terminal activation occurs once the missile passes the weapon's minimum range (at least 2 nm). The whole line is searched, at the cost of an earlier ESM warning.

Emissions enter the normal ESM path (GR-011).

A weapon with a `terminal_profile` cruises at `speed_kts` and `flight_altitude_m`, then changes to its terminal speed and altitude when the seeker activates. A bearing-only launch therefore flies low for almost the whole line. The change is instantaneous; climb and descent are not modelled.

## Seeker detection

Each one-second scan evaluates ships with the shared radar rules: signature envelope, scenario visibility, game horizon from the missile's altitude (GR-001, GR-002), the GR-012 probability curve, GR-020 clutter and a deterministic roll. Terrain screens still do not apply to airborne paths (GR-004).

- With a `seeker_generation` and no authored range, reach follows the published table by generation and target size. Sea, rain and land clutter then shorten it as for a radar two generations older (GR-025). A seeker without a generation counts as generation 3 for clutter.
- Otherwise reach against a Large signature is `seeker_emission.seeker_range_nm`, or the terminal activation distance when it is not authored. Smaller signatures use the catalogue's existing envelope scaling.
- The field of view is 45 degrees either side of the heading.
- Only surfaced targets are eligible.
- A return must fall inside the search gate: 3 sigma of launch uncertainty (at least 3 nm) around the aim point or either side of the bearing line, plus 35 kt of possible target movement since launch.
- **The seeker has no identification.** It may lock a neutral or friendly ship inside the gate. A positional shot takes the return nearest the aim point; a bearing-only shot takes the nearest return along the line. The launching ship is excluded.
- Three consecutive missed scans, or the target's destruction, end the lock. The missile searches again on its current heading until it runs out of fuel. It does not self-destruct because its target disappeared.

## Arrival

Whether a missile that reaches its target hits it depends on its seeker and on the ship's jammer and decoys ([GR-059](GR-059-countermeasures.md)). A missile that misses searches on.

## Knowledge boundaries

The firing side receives the launch and impact reports. Since 2026-12-29 it also sees on the map when its weapon starts to search and when it locks on (see *On the map*), but not what it has locked. The other side sees nothing of this; it can hear the seeker by ESM. The published time to impact is measured to the aim point until lock, and is unavailable for a bearing-only launch until lock. Point defence and chaff still act against the ship the missile has locked.

## On the map

An own missile or torpedo whose seeker is on has a small wedge in front of it: yellow and dashed while it searches, red once it has locked on. Its direction and its width are the true ones, 45 degrees to each side for a missile and 60 for a torpedo. Its length is not: it stays between 24 and 44 pixels, so that a salvo does not cover the ships it flies at. Point at the weapon or select it to see the wedge to scale. The reach shown is that against a large ship; a small one is found later.

*Map → Contact Display → Show Seekers of Own Weapons* switches the wedges off. The debug view shows those of every side. Missiles that a ship steers, unguided torpedoes and anti-air missiles have none.

## Provisional values and limits

The field of view, scan interval, gate, assumed target speed and default seeker reach are original game values, not equipment data or a Harpoon V table. Search patterns, passive/home-on-jam modes and datalink updates are not implemented. Jammers and decoys are in [GR-059](GR-059-countermeasures.md).

## Acceptance

[Core tests](../tests/test_core.cpp) cover activation, gates, lead, own-bearing selection, catalogue permission, end-to-end bearing-only and positional engagements, bystanders, a target that leaves the area, lock loss, detection-rule reuse and event privacy. Live multiplayer acceptance remains.
