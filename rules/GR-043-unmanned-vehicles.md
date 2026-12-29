# GR-043 — Unmanned vehicles

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Rules:** Harpoon V 2.5. Vehicles: MQ-8B Fire Scout, MQ-4C Triton, Sea Hunter, Orca.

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

Nobody aboard keeps a lookout, so a vehicle sees only with its sensors. Its weapons can be fired only under direct control, and never fire by themselves. A surface or underwater vehicle that nobody steers keeps clear of land by itself.

Without a link, a vehicle on a route goes on along it. One without a route, or under direct control, returns to where its ship was last heard. It is autonomous when the link comes back.

## Under water

A submerged vehicle cannot use radio. There are three ways to talk to it:

| Way | Reach | What it allows |
|---|---|---|
| Acoustic modem | 4 nm from its ship | Orders, and reports of one contact at a time, for 3 minutes each. Nobody else hears it |
| Mast at periscope depth | Line of sight or satellite | Everything, after the mast has been up for 3 minutes |
| **Call up to report** (Orders menu) | 20 nm from its ship | The vehicle comes to periscope depth and raises its mast. It answers after 2D6 × 3 minutes |

The call is loud. Submarines and ships with an intercept receiver can hear the calling ship for a minute, like an active sonar with a 5 nm range.

The rulebook does not say what the vehicle does when nobody calls it. Here it comes up by itself at the end of its route, or an hour after its last contact if it has none. It then waits at periscope depth until it has a link. Losing the link when it dives does not end its route.

## Records

A vehicle notes what it detects while nobody can hear it, and what the modem has no room for. It sends its notes once it has a line-of-sight or satellite link, because a modem cannot carry them (2.5).

- The messages list each contact the side does not already hold: what the vehicle made of it, the last bearing and from where, and from when to when. At most 12, newest first.
- Notes less than three minutes old also go onto the map.
- If the vehicle is lost first, so are its notes.

## Payloads

Sensors and weapons are chosen before launch and cannot be changed later. The record lists them under `loadouts`, and the scenario picks one with `loadout`. In the scenario editor it is the **Payload** field.

| Vehicle | Standard | Choices |
|---|---|---|
| MQ-8B | Camera | Camera and radar (RDR-1700B); camera and seven laser-guided rockets (APKWS) |
| Orca | Passive flank array, forward-looking sonar and mast camera | Radar warning receiver instead of the flank array |

## Jamming

Any unit can carry a jammer (`link_jammer` in the scenario). While it is on, it can cut the line-of-sight links of other sides' vehicles.

The rulebook says that links get jammed, but not when. The game uses the physics. Both signals weaken with the square of the distance, so only the ratio of the distances counts:

> The link is cut when the jammer is nearer to the receiver than `reach_ratio` times the distance of the sender.

Example, with a ratio of 0.5: a vehicle 40 nm from its ship is cut off within 20 nm of the jammer. The jammer can also do it from within 20 nm of the ship, where it drowns the reports. It needs a line of sight to the one it jams. A vehicle that flies back to its ship gets the link back.

- The owner is told that the link is jammed, not by whom.
- Other sides' ESM hears a jammer as it hears a radar, and names it "Noise jammer". Ship EMCON does not switch it off.
- Satellite links are not jammed.
- With `navigation_nm`, it also jams satellite navigation within that range. A vehicle without a link then wanders: it follows no route and takes a random course every 3 minutes.

`tests/scenarios/fire_scout.json` tries out the control, `tests/scenarios/drone_jamming.json` the jamming and the satellite link, `tests/scenarios/orca_patrol.json` the underwater vehicle and the payloads.

## MQ-8B

Speed and ceiling are the U.S. Navy's (85 kt, 12,500 ft). The 110 nm link range is an estimate: the Navy gives coverage out to 110 nm, but not the range of the link. Damage points, climb rate, camera range and signature are estimates too.

## MQ-4C

Size, speed (320 kt), endurance and ceiling (56,000 ft) are from Wikipedia. The Navy gives above 50,000 ft. The radar's 200 nm against a large ship is an estimate, as no range is published. Its cameras and its ESM are not fitted, so it finds ships but cannot identify them.

## Orca and Sea Hunter

Orca is the form with the payload section: 26 m and about 85 short tons. Its speed (8 kt) is published; its depth (3,000 m) is that of its forerunner, the Echo Voyager. It listens with the generic flank array that CMO gives the Echo Voyager (1.5 nm in the LF and LMF bands, an estimate; neither Boeing nor the Navy has published one). The forward-looking sonar for avoiding obstacles is published by Boeing, its 1 nm is an estimate, and it works only when active. Its camera and warning receiver are stand-ins. Sea Hunter's size and speed (27 kt) are from Wikipedia; its radar and camera are stand-ins. Both have a satellite link and an estimated 20 nm line-of-sight link.

The rockets' range (0.6 to 2.7 nm) and speed are published. Their damage, 2 points each, is an estimate.

## Limitations

- The player still sees the position of a vehicle without a link.
- Line of sight counts only in scenarios that set `game_surface_horizon_scale_nm`, as for all sensors.
- Jammers come from the scenario; no ship record has one. The ratio of 0.5 in `drone_jamming.json` is invented.
- Jamming ignores frequencies, directional antennas and transmitter power, except through the ratio. It never hurts the jammer's own side.
- The scenario editor keeps jammers, controllers and satellite limits, but has no fields for them.
- Computer players leave jammers as the scenario sets them, and do not react to a jammed link. They do not call up underwater vehicles, and treat surface and underwater vehicles as ordinary ships and submarines.
- Records older than three minutes are told as text and not drawn on the map.
- A rocket flies to its target by itself; the laser that must stay on it is not modelled.
- Fuel, launching and landing follow [GR-049](GR-049-flight-and-fuel.md) and [GR-050](GR-050-air-operations.md) for flying vehicles.
