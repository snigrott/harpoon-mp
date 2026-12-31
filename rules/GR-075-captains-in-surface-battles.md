# GR-075 — Captains in surface battles

**Date:** 2026-12-27  
**Status:** Implemented; live acceptance pending  
**Source:** House rule. The setting follows the doctrine window of Command: Modern Operations.

## Decision

A new doctrine setting, **Aggressiveness**, for a side, a mission or a single ship ([GR-044](GR-044-missions-and-inheritance.md)). It works the same for every side, and also for the ships of a player where the computer acts for them.

| | Cautious (default) | Normal | Press the attack |
|---|---|---|---|
| Fights with guns from | Keeps 40 nm away | 60% of its longest gun's range | 40% |
| Torpedo run, with guns that reach less than 12 nm | No | To 3.6 nm | To 3 nm, at full speed |
| When hit | Runs for 5 minutes, if *Evade* is on | Fights on | Fights on |
| When a missile comes | Turns away, if *Evade* is on | The same | Ignores it |
| Withdraws | Below *Withdraw below* | The same | The same |
| Fired at by somebody it cannot see | Leaves the search to aircraft | Goes where the missiles came from, at 25 kt, once it no longer turns away | The same, at once |

**Cautious is how every ship behaved before, so all other scenarios play as they did.** All distances are PROVISIONAL.

## How a ship fights

- **Far off** it heads for where it will meet the enemy.
- **In gun range** it closes 40° off that line, so that the guns aft bear too.
- **At its distance** it turns broadside, on whichever side it is already. Closer than 70% of the distance it opens a little.
- **Light ships** go straight in while torpedoes are loaded, and back to gun distance while they reload. Automatic fire launches the spreads ([GR-072](GR-072-unguided-torpedoes.md)).
- It never fights from farther than the rules allow (`range_surface`), and only on Tight or Free.

This applies to ships **without anti-ship missiles, or with none left**. Ships with missiles use only the last four rows, and fight from missile range as before ([GR-030](GR-030-computer-opponent.md)). A distance set by the side's doctrine style comes first.

**A ship whose missiles do not reach the enemy** stays within 4 nm of the nearest ship of her group whose missiles reach farther, and goes where that one goes. Petrov, with 22 nm, no longer closes for half an hour under fire from Harpoons, but keeps her defences beside Slava. Of her group is who shares her group number ([GR-098](GR-098-groups.md)) or is within 15 nm. She attacks as before once the enemy is in her own reach, has stopped, or nobody beside her reaches farther. This holds for every captain (the owner's decision, December 30, 2026).

## In the scenarios

Denmark Strait and both nights off Guadalcanal: *Normal* for both sides, and *Withdraw below* 25% instead of 40%.

Norwegian Sea (`default.json`): *Press the attack* for RED since December 30, 2026. RED is there to attack, but had no setting of its own, so Slava
and Petrov were cautious and ran from the first missile.

## Limits

- No battle lines, shared targets or screens. Each ship picks the nearest enemy.
- Ships of one side still collide now and then ([GR-035](GR-035-submarine-limits-and-collisions.md)).
- Submarines and aircraft do not use the setting.

Network protocol 70. Code: `shared/game_surface_tactics.hpp`, `fight` and `survive` in `shared/doctrine/`. Tests: `tests/test_surface_tactics.cpp`.
