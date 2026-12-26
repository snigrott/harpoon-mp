# GR-044 — Missions, and where a unit's rules come from

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** House rule, after the way Command: Modern Operations passes doctrine and ROE down.

## Decision

A side can do several things at once. Each is a **mission**: a name, a doctrine with its
area ([GR-038](GR-038-doctrine-and-scenario-tools.md)), rules of engagement
([GR-029](GR-029-doctrine.md)) and the units that carry it out. A side has up to 16.
A unit is on one mission or none. Units without one carry out the side's own doctrine.

**Each setting is looked up on its own: in the unit, then in its mission, then in its
side.** The first that has the setting decides. Set the usual case for the side, and
only the differences below it.

**This holds for every unit alike:** ships, submarines, aircraft, drones and merchants, whoever
commands them. All settings are included: weapon control, rounds and range (WRA), defense, EMCON and
withdrawal. Only a player or the scenario can make an exception, also for later at a point of a route
([GR-034](GR-034-time-and-routes.md)), and the client shows it as *Own*.
The computer makes none.

- The settings are the rules of engagement, and now also **radar**, **active sonar**
  (EMCON) and the damage at which a ship **withdraws**.
- For units without a mission, rules that come with the side's own doctrine count as those of a mission.
- The client shows where each value comes from: *Own*, *from mission: Radar picket*, *from side*.
- Setting a value again to what it would be anyway still makes it the unit's own. Take
  the tick away to follow again.

## EMCON

- **Submarines follow too.** With active sonar on for the side, its submarines transmit and give
  themselves away. Give them a mission of their own, such as Submarine ambush, or a setting of their
  own. A radar does nothing while the submarine is submerged without its mast up.
- A change to a mission or side switches the sensors of the units that follow it. Sensors
  set one by one keep their mode. Setting a radar back to what its unit does makes it follow again.
- Radars switched on because the ship is under attack go back to this five quiet minutes later.
- Ordering EMCON for a unit from the map or its card makes it the unit's own. So does an
  order at a point of its route, where *Follow* hands it back to its mission ([GR-034](GR-034-time-and-routes.md)).
- `emcon` in a scenario says how a unit **starts**. Where that is what its mission or side
  says anyway, the unit goes on following them; otherwise it is the unit's own. To pin it
  in either case, put `radar` or `sonar` in the unit's `rules_of_engagement`. The scenarios that come
  with the game set EMCON for each side, and for units only where they differ.

## Withdrawal

`withdraw_below` is the percentage of hull points left at which a ship withdraws from an
enemy within 40 nm, in steps of 5. The default is 40; 0 is never. It applies wherever a
ship saves itself ([GR-029](GR-029-doctrine.md), Evade).

## The computer

It commands each mission by itself: ships share the area only with others on the mission,
a mission waits for its own aircraft to take a look, and new orders for one leave the
others alone. Aircraft whose mission has no ships search its area.

Ships go after submarines only when their doctrine's `targets` is `submarines`. They close
in on one they have a position for, and cut across the bearing of one they can only hear.
Where weapons against submarines are Free, one that nobody has identified is hunted as well.
A unit that is not to look at strangers still follows up the bearing of a known enemy.

## Doctrines that bring rules

A doctrine can carry rules of engagement. A mission starts with them and they can be
changed. Changing the doctrine takes its rules along and leaves those somebody has changed.

| Doctrine | Rules |
|---|---|
| Anti-submarine patrol | Weapons against submarines Free, active sonar on |
| Sea control patrol | Weapons against submarines Free |
| Air defense patrol | Radar on |
| Submarine ambush | Radar and active sonar off |
| Observe an area | Radar off, withdraw below 70% |

Free against submarines on these two patrols is CMO's usual setting. Active sonar is not:
without it our ships heard the submarine in trial games but never found it.

The preset **CMO standard** is CMO's usual start, as far as its settings exist here:
weapons Tight, and no withdrawal. Our own default stays Hold and 40%.

## In scenarios

```json
"sides": [{ "id": "BLUE",
  "rules_of_engagement": { "weapons_surface": "tight", "radar": "passive" },
  "missions": [{ "name": "Radar picket", "strategy": "air_defense",
                 "point": { "x_nm": 20, "y_nm": 12 }, "radius_nm": 6,
                 "rules_of_engagement": { "radar": "active", "weapons_surface": "hold" } }] }],
"units": [{ "ship_id": 1769, "mission": "Radar picket", "rules_of_engagement": { "evade": false } }]
```

A mission is written like a side's `doctrine`, with a name that no other mission of the
side has. Without `rules_of_engagement` it has those of its doctrine; with it, exactly those
given. Scenarios without missions work as before. `scenarios/three_missions.json` is an example.

## Limitations

- Aircraft and drones in the air have the settings *Evade when attacked* and *Withdraw below* but do not act on them.
- No groups yet. They belong between unit and mission. Escorts do not keep station.
- No strikes on a list of targets, no patrol of an area by turns, and no times at which a
  mission starts.
- In CMO a mission can be locked for the player; not here.
- The browser client shows a unit's rules in effect, but not its mission or where they come from.

Code: `shared/game_doctrine.hpp` (`level_of`, `inherit`), `shared/sim_core.hpp`
(`follow_orders`, `order_strategy`), `shared/computer_commander.hpp`. Tests: `tests/test_scenario_tools.cpp`.
