# GR-043 — Unmanned vehicles

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Branch:** `version-2.5`
**Rules:** Harpoon V 2.5. Vehicles: MQ-8B Fire Scout, MQ-4C Triton.

An unmanned vehicle is controlled by one ship of its side. The scenario names the ship (`controller_id`), or it is the nearest one with room. A ship can control four vehicles: the one its operator flies, and three that fly by themselves. While the operator changes over, all of them fly by themselves.

A vehicle with a `shore_station` is flown from ashore by satellite. It has a crew of its own, so it never waits for another vehicle's operator.

| State | What it does |
|---|---|
| Direct control | Carries out orders at once |
| Autonomous | Keeps its course or route and reports what it sees. A new route takes effect at once, with the orders at its points |
| Being taken over | A course, speed or altitude order needs the operator, who takes 3 minutes to switch. The order waits. The vehicle flown before goes on by itself |
| No link | Reports nothing and takes no orders |

## Links

A vehicle uses one link at a time: line of sight if it can, otherwise a satellite if it is fitted for one (`control_link` in its record).

- **Line of sight** needs the ship within the listed range and above the horizon, so a higher vehicle can go further.
- **Satellite** has no range. A scenario can limit how many vehicles of a side use one at a time (`satellite_links`). A vehicle keeps its channel until it no longer needs it.

A ship's links are lost when it sinks, is abandoned, loses all power or submerges.

Without a link, a vehicle on a route flies on along it. One without a route, or under direct control, returns to where its ship was last heard. It is autonomous when the link comes back.

## Jamming

Any unit can carry a jammer (`link_jammer` in the scenario). While it is on, it can cut the line-of-sight links of other sides' vehicles.

The rulebook says that links get jammed, but not when. The game uses the physics. Both signals weaken with the square of the distance, so only the ratio of the distances counts:

> The link is cut when the jammer is nearer to the receiver than `reach_ratio` times the distance of the sender.

Example, with a ratio of 0.5: a vehicle 40 nm from its ship is cut off within 20 nm of the jammer. The jammer can also do it from within 20 nm of the ship, where it drowns the reports. It needs a line of sight to the one it jams. A vehicle that flies back to its ship gets the link back.

- The owner is told that the link is jammed, not by whom.
- Other sides' ESM hears a jammer as it hears a radar, and names it "Noise jammer". Ship EMCON does not switch it off.
- Satellite links are not jammed.
- With `navigation_nm`, it also jams satellite navigation within that range. A vehicle without a link then wanders: it follows no route and takes a random course every 3 minutes.

`scenarios/fire_scout.json` tries out the control, `scenarios/drone_jamming.json` the jamming and the satellite link.

## MQ-8B

Speed and ceiling are the U.S. Navy's (85 kt, 12,500 ft). The 110 nm link range is an estimate: the Navy gives coverage out to 110 nm, but not the range of the link. Damage points, climb rate, camera range and signature are estimates too.

## MQ-4C

Size, speed (320 kt), endurance and ceiling (56,000 ft) are from Wikipedia. The Navy gives above 50,000 ft. The radar's 200 nm against a large ship is an estimate, as no range is published. Its cameras and its ESM are not fitted, so it finds ships but cannot identify them.

## Limitations

- The player still sees the position of a vehicle without a link.
- Line of sight counts only in scenarios that set `game_surface_horizon_scale_nm`, as for all sensors.
- Jammers come from the scenario; no ship record has one. The ratio of 0.5 in `drone_jamming.json` is invented.
- Jamming ignores frequencies, directional antennas and transmitter power, except through the ratio. It never hurts the jammer's own side.
- The scenario editor keeps jammers, controllers and satellite limits, but has no fields for them.
- Computer players leave jammers as the scenario sets them, and do not react to a jammed link.
- Payloads cannot be chosen yet.
- Endurance is not counted, as for other aircraft. Vehicles start in the air and cannot land.
- There are no unmanned boats or underwater vehicles yet.
