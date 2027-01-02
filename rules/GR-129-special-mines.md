# GR-129 — Special mines, controlled fields, and mines for the computer

**Date:** 2027-01-02  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V chapter 13, compared with the pages on January 2, 2027. What is our own is marked so. Mines themselves are in [GR-113](GR-113-mines.md), sweeping in [GR-127](GR-127-minesweeping.md).

## Special mines

What is special about a mine is in its record (`mine`).

| Kind | Record | What it does |
|---|---|---|
| Antenna | `antenna` | A contact mine with a wire above it. The wire reaches boats at any shallower depth below periscope depth, and the surface if the mine hangs no deeper than 50 m |
| Rocket | `rocket` | Rises at a target at any depth |
| Torpedo | `torpedo_reach_nm`, `payload` | Hears a target so far away and releases a homing torpedo |
| Mobile | `mobile_nm`, `mobile_kts` | Leaves a submarine's torpedo tube and swims to its place |

`target_domains` says whether a mine works against ships, submarines or both.

- **Antenna:** what the wire sets off does 30% of the damage to a ship and 60% to a submarine. The mine itself does all of it.
- **Rocket:** full damage in 57 of 100 cases, otherwise 60%.
- **Torpedo:** the chance that one of a line hears the target is twice its reach over the distance between mines. From there on the torpedo is like any other: it can miss or be shaken off. Such mines may lie up to 10,000 yards apart.
- **Rising mines cannot be swept,** only hunted.
- **Mobile mines:** a salvo is as many as there are tubes, then two turns to load. The boat has to be within reach of the whole line, with no land in between, and need not go there. They arm after their run, in the usual time. They lie scattered: a victim meets half as many attacks as it would in a laid line.

| Record | Kind |
|---|---|
| Mk 60 CAPTOR (999000310) | Torpedo, against submarines |
| Mk 67 SLMM (999000311) | Mobile, on the bottom |
| PMR-2 (999000312) | Rocket, against submarines |
| Mk 6 (999000301) | Antenna |

Estimates are named in the records.

## Controlled fields

A field with `controlled` is switched on and off from the shore: **Mines on the Map > Switch Off** or **On**. Switched off it harms nobody. With `controlled_from` a unit does it, a base for example; if that is destroyed, the field is dead.

## Mines for the computer

All of this is our own.

- **Work from the scenario:** `mine_work` of a unit is a list of lines to lay and lanes to sweep, done one after another. Then the unit takes up its route again. An order of its player ends it. The computer comes back to it after a fight, and goes on behind the last mine laid. With `computer_only` a player's unit leaves it alone.
- A submarine with mobile mines waits with them until its route has brought it near enough.
- **Sweepers go ahead:** if a marked area lies across the route of one of its ships, the nearest free sweeper within 40 nm clears a lane there: by hunting if it can, otherwise with the wire and then with the influence sweeps, four passes each.
- **Controlled fields** are on, unless one of its own ships or boats is within 1.5 nm, or a ship that is not known to be hostile while no enemy is within 6 nm.
- An armed unit leaves its work for an enemy within 20 nm; a submerged boat only within 3 nm.

## No way round

Where land closes both sides of a mined place, ships on a route and ships of the computer stop about 1.5 nm short of it, and outside a lane that is being swept. They go on by themselves as soon as a lane is safe. A player is told. Our own.

Ships no longer avoid fields of their own side that work only against submarines, and the other way round.

## In the Scenario Editor

**Sides > Minefields:** choose **New** and click both ends. Type, lines, distances, depth and control are set below. Safe passages and `mine_work` still go into the file by hand ([reference](../docs/SCENARIO_JSON_REFERENCE.md)).

## Values

`special` in `config/mines.json`, and the player's own in `player/mines.json`.

## Limitations

- The computer does not decide by itself where to lay mines: a scenario tells it.
- A controlled field is switched as a whole, not mine by mine.
- Mines do not tell friend from foe, CAPTOR included.

Code: `shared/sim/special_mines.cpp`, `shared/doctrine/mines.cpp`, `shared/game_mines.hpp`. Tests: `tests/test_special_mines.cpp`. Scenario: `scenarios/mines_off_kildin_1989.json`.
