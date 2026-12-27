# GR-033 — Ship handling

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Branch:** `version-2.5`

## Decision

Ships and submarines take time to turn and to change speed. Harpoon V (3.1.1 to 3.1.6) gives steps for a three-minute turn. The game uses the same figures as rates, so a change takes as long as in the rulebook but happens smoothly. The code is in [game_ship_handling.hpp](../shared/game_ship_handling.hpp).

| Rule | In real time |
|---|---|
| Acceleration and deceleration by size class | The three-minute figure divided by 180, in knots per second. Slower above 75% of top speed; half while turning; half when gathering way astern |
| Advance before each 45° of turn | The ship sails an arc on which one advance turns it 45°. A size C ship at 32 knots turns at about 2.7° a second |
| Speed lost for each 45° | Lost evenly through the turn. The figure applies at top speed and shrinks with speed, so a ship that keeps circling settles near half speed instead of stopping |
| Astern | Surface ships only, up to half of top speed |
| Sea state | Limits speed by size class. A surfaced submarine counts one class larger; a submerged one is not affected. "Heave to" is 4 knots |
| No power | The ship coasts, at half the normal deceleration |

Size comes from displacement ([GR-024](GR-024-ship-size-classes.md)). Ships with `cargo` use the merchant tables. `characteristics.propulsion.controllable_pitch` selects the faster column; when it is missing the slower one is used. No other data is needed. The derived values equal the published ones for all four ships whose data sheets are in the catalogue.

## Orders

An order gives a course, a speed (negative is astern) and optionally how to carry it out. It stays in effect: a ship slowed by a turn, by damage or by the sea returns to the ordered speed when it can. Before its first order a unit keeps its course and speed. The clients offer speeds only up to the top speed in the database; damage, sea and depth can hold a unit below its order.

- **Standard rudder** is the default. A submerged submarine then changes speed at half the rate, which keeps it quiet.
- **Hard rudder** turns tighter and loses more speed. Each turn has a 5% chance of jamming the rudder. The ship then circles; every three minutes there is a 25% chance of freeing it. A submerged submarine also uses full power and cavitates while it speeds up.
- **Evasive steering** needs 20 knots, size B or smaller, and a working bridge and rudder. The ship covers 75% of the distance. Guns above 65 mm hit it less often, and its own do too. It cannot fire torpedoes.
- **Crash stop** doubles the deceleration, cavitates, and has a 5% chance of an engineering hit. It ends when the ship has stopped.

A ship going astern may lose its towed or variable-depth sonar (50% every three minutes) and foul its propeller (10%).

A rudder jammed by a hit stays where it was: a turning ship circles, others go straight. With disabled steering a ship turns at a third of the normal rate.

The owner sees the ordered course and speed beside the present ones, and any limit set by the sea. Nothing about orders is sent to other sides.

## Heavy seas

A ship slows down for the sea by itself. **Press on in heavy seas** (Orders panel) keeps up the ordered speed. Every three minutes there is then a chance of damage: the part of top speed by which the ship is too fast. A frigate at 32 knots where 16 are allowed has 50%.

| D6 | Damage |
|---|---|
| 1–2 | A hull sonar is lost; if there is none, hull plates |
| 3–4 | Rudder critical hit |
| 5–6 | Hull plates buckle: flooding |

Where the table says heave to, a ship above 5 knots is lost after three minutes, as in the rulebook. It gets a warning first. Computer players never press on. The rulebook names these kinds of damage (3.1.5) but gives no chances, so the chance and the table are provisional.

## Waterjets

`characteristics.propulsion.waterjet` makes a ship turn as one size class smaller and 60° in each advance, change speed as with controllable pitch, and never cavitate. No ship in the catalogue has waterjets yet.

## Limitations

- A hull whose size is unknown turns and changes speed at once. Aircraft are in [GR-049](GR-049-flight-and-fuel.md).
- Controllable pitch is recorded only where published. Elsewhere the slower column may be wrong.
- Not modelled: passenger liners as fast merchants, and wind.
- Evasive steering changes the game's own gunfire chance by the rulebook's steps: 5% each to half of the gun's range, 3% beyond. The other gunnery modifiers are not used yet.
- Collisions are in [GR-035](GR-035-submarine-limits-and-collisions.md).
