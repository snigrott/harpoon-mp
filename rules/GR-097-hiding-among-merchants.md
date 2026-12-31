# GR-097 — Merchants, fishermen, and a warship among them

**Date:** 2026-12-30  
**Status:** Implemented; live acceptance pending  
**Source:** House rule. Uses the chart of [GR-095](GR-095-sea-lanes-and-ranges.md); extends [GR-091](GR-091-shipping-traffic.md) and the computer's commander ([GR-030](GR-030-computer-opponent.md)).

## Merchants and fishermen

They look after themselves while nobody plays NEUTRAL. A ship with a route from the scenario sails that first.

- **A merchant** without a route looks at the chart every half hour. If a lane is within 15 nm and leads within 60 degrees of its course,
  it joins it and follows it for up to 400 nm, on the right-hand side. How far to the right, and how much it strays on a long
  leg, differs from ship to ship. Where the lane ends it waits, as for a berth. Without such a lane it keeps its course.
- **A fishing boat** without a route patrols a small ground, as a warship patrols an area ([GR-038](GR-038-doctrine-and-scenario-tools.md)): 3 to 6 nm in radius,
  at 3 to 4.5 kt, weaving a little. The ground is at least 8 nm clear of every lane, outside ranges, clear of land and in less than
  600 m of water. After six to ten legs the boat moves to another ground a few miles away. One that starts in a lane leaves it.
- They know the chart only, not who else is there. Those lying still have a reason and stay. The same ship always does the same.

So when the recorded ships of GR-091 reach the end of their recorded tracks, after about six hours, they go on along the lanes.

## Hiding in a lane

The computer may take a surface ship through a shipping lane, so that it looks like one of many. **It does so only if the rules
of engagement allow it** (*Computer hides ships among merchants*, `hide_among_merchants`): for a side, a mission or a ship ([GR-044](GR-044-missions-and-inheritance.md)). It is off, except
in the play style Sneaky ([GR-104](GR-104-play-styles.md)). The older `"hides_in_traffic": true` or `false` of a unit is still read and means the same for that ship.

All of this must be true:

| Question | Answer needed |
| --- | --- |
| Has it orders to refer to? | A route (convoy, ferry), or a mission with an area, line or route (patrol, transit). A ship that is just there does not hide |
| Has the shooting started? | No. See below |
| Has it an enemy to go after? | No. Its orders come first |
| Does a lane lead the same way? | For at least 25 nm and 30 % of the leg |
| Is it on the way? | Never more than 25 nm, nor 30 % of the leg, off the plotted course; the whole way at most 20 % longer; no land |

Then it puts the stretch of lane between two points of its route. The points of the route stay, with everything ordered at them. A patrol goes
up and down on the longest stretch of lane inside its area. In the lane it keeps to the right, sails at 10 to 15 kt, switches its radar
off and goes to look at nobody. Ships that follow it come along.

**Once a fight has begun it does not hide any more, for the rest of the game**: when the ship is hit, or was before; when it knows of a missile or torpedo
coming at it; when own missiles are in the air within 60 nm; when a known enemy is within 10 nm. If it was hiding it makes for the next point of its plotted route, with its own speed and radar
rules. A ship judges only by what it knows itself ([GR-082](GR-082-communications.md)): a fight elsewhere that nobody has told it of does not count.

What gives it away: no radar where everybody has one, no AIS unless it may lie ([GR-103](GR-103-transponders.md)), company that keeps formation, a course that does not fit a voyage. It carries no
voyage, and positive identification shows what it is.

## A hunt by chance

**New Game > Random Hunt** makes a scenario, with BLUE as the hunter, and `sim_server --random-hunt` makes one and plays it. `--random-hunt=convoy`, `=ferry` or `=patrol` chooses the RED ship's task, `--seed=NUMBER`
repeats one. It is written to `player/scenarios/random_hunt.json`, so it also appears under My scenarios, until the next one replaces it.

One of nine waters; real lanes with 14 merchants and 5 fishing boats; a RED warship 8 to 16 nm beside a lane, with two cargo ships, on a
ferry run or on patrol; and a BLUE frigate with a Seahawk 50 to 70 nm on the other side. Three times out of four RED may hide. The briefing does not say.

## Where it is

| What | Where |
| --- | --- |
| Which stretch of a lane fits a course | `shared/sea_way.hpp` |
| When a ship hides and when it stops | `shared/doctrine/blend.cpp` |
| Merchants and fishing boats | `shared/civil_skippers.hpp`, `shared/sim/skippers.cpp` |
| The scenario | `shared/scenario_hunt.hpp` |
| Tests | `tests/test_lanes.cpp` |

The numbers are provisional. The form of saved games is now 2: games saved before cannot be loaded, because their merchants would sail differently.
Not done: a player's own ships do not hide by themselves (T6 in the [plan for 2.7](../docs/PLAN_2.7.md)). What makes the computer suspicious is in [GR-106](GR-106-finding-out-who-it-is.md).
