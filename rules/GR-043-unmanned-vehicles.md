# GR-043 — Unmanned vehicles

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Branch:** `version-2.5`
**Rules:** Harpoon V 2.5. First vehicle: MQ-8B Fire Scout.

An unmanned vehicle is controlled by one ship of its side. The scenario names the ship (`controller_id`), or it is the nearest one. A ship can mind three vehicles, and its operator can fly one of them at a time.

| State | What it does |
|---|---|
| Direct control | Carries out orders at once |
| Autonomous | Keeps its course or route and reports what it sees. A new route takes effect at once |
| Being taken over | A course, speed or altitude order needs the operator, who takes 3 minutes to switch. The order waits. The vehicle flown before goes on by itself |
| No link | Reports nothing and takes no orders |

The link needs the controlling ship within its listed range and in line of sight, so a higher vehicle can go further. It is lost when the ship sinks, is abandoned, loses all power or submerges.

Without a link, a vehicle on a route flies on along it. One without a route, or under direct control, returns to where its ship was last heard. It is autonomous when the link comes back.

`scenarios/fire_scout.json` tries it out.

## MQ-8B

Speed and ceiling are the U.S. Navy's (85 kt, 12,500 ft). The 110 nm link range is an estimate: the Navy gives coverage out to 110 nm, but not the range of the link. Damage points, climb rate, camera range and signature are estimates too.

## Limitations

- The player still sees the position of a vehicle without a link.
- Line of sight counts only in scenarios that set `game_surface_horizon_scale_nm`, as for all sensors.
- There is no jamming of links, and no limit on satellite use. No vehicle has a satellite link yet.
- Endurance is not counted, as for other aircraft. Vehicles start in the air and cannot land.
- There are no unmanned boats or underwater vehicles yet.
- The rulebook lets one autonomous control system handle three vehicles in addition to the operator's one. Here three is the total.
