# GR-048 — Evading and withdrawing

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 3.5.1, 4.4.5, 6.3.3, 6.5.2 for what evading does. The two settings, and withdrawing as a whole, follow the doctrine window of Command: Modern Operations.

## Is it in the rules?

| | Rulebook | Here |
|---|---|---|
| Evading a torpedo | Yes. Two of three moves make it less likely to hit | Same moves; the size of the effect is ours |
| Aircraft evading a missile | Yes. Hit chances assume that it does; one that is surprised is easier to hit | Same; the size of the effect is ours |
| A ship dodging a missile | No. Its manoeuvres do not matter | No effect. It turns away only to withdraw |
| Withdrawing when damaged | No. It is the player's choice | A setting: *Withdraw below* |

## Who does it

Every unit, on either side and whoever commands it, if its settings say so: *Evade when attacked*
and *Withdraw below* ([GR-029](GR-029-doctrine.md)), its own or those of its mission or side
([GR-044](GR-044-missions-and-inheritance.md)). The two are separate: a unit told not to evade
still withdraws when it is badly damaged.

| Unit | Evades | Withdraws |
|---|---|---|
| Ship | Torpedoes: turns away at full speed | Unless it is told to fight on ([GR-075](GR-075-captains-in-surface-battles.md)): when hit, when a missile comes at it, or below its limit |
| Submarine | Torpedoes: the same, and changes depth | When hit or below its limit; at 10 kt at most, to stay quiet |
| Aircraft | Missiles: turns across their path at full speed | After a missile, away from whoever fired, without afterburner. At close range see [GR-094](GR-094-pilots-at-close-range.md) |
| Drone | The same, once its side sees the missile; gains nothing by it | As aircraft |

A hit always destroys an aircraft here, so *Withdraw below* never applies to one.

## Firing back while withdrawing

A ship that runs shows the enemy its stern, and launchers fixed forward, like the P-500 of a Slava, cannot fire
over it ([GR-036](GR-036-firing-arcs.md)). Under the computer a ship therefore first turns the least needed to fire missiles at a hostile ship
that is in range, plotted well enough and may be fired at. After a salvo it runs until the result is known. A badly
damaged ship only runs, and a player's ship is left to its player.

## Torpedoes

The torpedo compares its target with what it was doing at the launch. Which moves count, and what they are worth, is in [GR-064](GR-064-torpedo-attacks.md). Whoever makes the moves gets this, also a player with *Evade* off.
A unit has to recognise the torpedo first, which takes its sonar three minutes from the first contact.
A target that runs may also leave the torpedo behind; keep it on its wire and at a fitting speed ([GR-040](GR-040-two-speed-torpedoes.md)).

## Missiles against aircraft

- An aircraft that evades is hit as often as the missile's record says.
- That holds for missiles fired by ships. How much evading helps against air-to-air missiles is in [GR-090](GR-090-air-to-air-missiles.md).
- One that does not is hit 10 points more often, up to 95% (provisional). So is a drone, always.
- While it evades, and for up to eight seconds after, it cannot drop or fire anything. It also loses the missiles it is
  guiding, except those with a radar of their own ([GR-017](GR-017-sam-torpedo-asw-employment.md)).
- Its crew notices the radar that guides a missile onto it, or the missile's own, but not one that only follows it
  ([GR-090](GR-090-air-to-air-missiles.md)). A missile that needs no radar comes as a surprise, unless the side has it on the plot, hostile and within 15 nm.

## Corrected here

A torpedo identified by name was no longer recognised as one by the ships it was coming at, because
only its label was looked at. The better a ship heard a torpedo, the less it evaded.

## Effect

Hit rates in 135 to 200 trial shots each, one shot at a target moving at 15 knots (helicopter: 100), with
no updates over the wire and no decoys. *Before* is the version without this rule and with the old Mk 48 figures. *Now* is before [GR-064](GR-064-torpedo-attacks.md) and includes hit chance and homing range by guidance generation ([GR-032](GR-032-estimates.md)).

| Shot | Before | Now, evading | Now, not evading |
|---|---|---|---|
| Mk 48, ship at 5 nm | 81% | 81% | 87% |
| Mk 48, ship at 14 nm | 67% | 36% | 54% |
| Mk 48, submarine at 5 nm | 79% | 46% | 87% |
| Mk 46, submarine at 3 nm | 80% | 48% | 74% |
| Mk 46, submarine at 5.5 nm | 52% | 9% | 56% |
| SM-2ER, helicopter at 12 nm | 68% | 68% | 80% |

## Limitations

- Aircraft lose no height by evading, and always turn 90°. What the turn costs in speed and fuel is in [GR-093](GR-093-turning-and-energy.md).

Code: `shared/doctrine/` (`survive`), `shared/sim/torpedoes.cpp` (`has_evaded`), `shared/sim/missiles.cpp` (`update_sam`),
`shared/game_weapon_employment.hpp`. Tests: `tests/test_core.cpp`, `tests/test_computer.cpp`.
