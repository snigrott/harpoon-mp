# GR-081 — Decisions

**Date:** 2026-12-28
**Status:** Step 1 of 4 implemented
**Source:** Project decision.

Everything a unit decides by itself is decided in one place, `shared/doctrine/`, for the computer's units and for a player's. Movement, sensors, plotting and weapons tell it what is so and carry out what it orders. They decide nothing.

## Order

What stands higher comes first.

| Stage | Question | File |
|---|---|---|
| SURVIVE | Is the unit itself in danger? | `survive.cpp` |
| RULES | What do the rules of engagement allow ([GR-029](GR-029-doctrine.md))? | `captain.cpp`, `fight.cpp` |
| FIGHT | Whom to fight, with what, from where? | `captain.cpp`, `fight.cpp` |
| IDENTIFY | Who is that? | `identify.cpp` |
| MISSION | Where to be otherwise? | `mission.cpp` |

`commander.cpp` commands a side or a unit handed over ([GR-030](GR-030-computer-opponent.md)). It sees the picture of its side and gives orders like a player. `captain.cpp` is what every ship does by itself, whoever commands it: it answers an attack, defends itself, and fires as its rules allow. It sees the ship only through `OwnShip` (`captain.hpp`), which the game fills in (`shared/sim/tactics.cpp`).

Two exceptions, as before: an aircraft identifies unknown contacts before it follows a known enemy, and a unit that has chased an enemy far enough goes back before it fights on.

## Reasons

Each unit's reason is written to the server's log when it changes, for its course and for its fire. Players never see it.

```
DECISION: USS Smitty IDENTIFY: waits for an aircraft to look at SKUNK-001 [BLUE]
DECISION: [RED] Udaloy FIGHT: SKUNK-004 out of range
```

## Shared questions

These are answered in more than one place, and not alike. Step 2 gives each one answer. Until then nothing about them has changed.

| Question | Ship by itself | Commander | Elsewhere |
|---|---|---|---|
| Am I under attack by a missile? | A VAMPIRE within 30 nm, or a hit | A hostile contact faster than 300 kt within 30 nm that heads for the ship within 30° | |
| By a torpedo? | Within 8 nm, reported in the last 30 s | Within 8 nm, in the last 60 s, heading for the ship within 60° | |
| Is somebody else too near the target? | Not asked on Free. A contact of unknown speed is taken to make 20 kt | Always asked. A slow one is taken to make at least 5 kt | Torpedo spreads look along their lane: `lane_blocked` |
| Is this report too old to act on? | 10 s against missiles, 30 s for an attack | 30 s, 60 s, 2 min or 15 min | GR-078 says when a contact is lost. Neither asks it |
| Whom first? | Known enemies, then the nearest. Missiles: the nearest | The nearest enemy | Close defense: the missile fired at least, then the first to arrive |
| Ship, aircraft or missile? | The contact's type, and in part the real unit | Speed above 60 kt, and the contact's domain | GR-078: 80 kt |
| How much to fire? | The rounds that the rules set, then 20 s | Four rounds, then until they have arrived, and 60 s more | |
| From how far? | The share of the range that the rules set | 70% of it, 40% for a submarine's torpedoes | |
| Is the target still there? | **The real unit is asked** | Its side's picture | Close defense and torpedo decoys also ask the real unit |

What the ship still takes from the real unit instead of from its side's contact all goes through `OwnShip::truth`.

## Steps

1. The decisions stand in one place, with their reasons. **Done.** The battles are the same: 17 scenarios with two seeds, four hours each, compared before and after.
2. One answer to each shared question, and no more `truth`.
3. Lost contacts ([GR-078](GR-078-lost-contacts.md)), sunk ships ([GR-079](GR-079-sunk-ships.md)) and breaking-up noises ([GR-080](GR-080-breaking-up-noises.md)) count in decisions.
4. New doctrine: when to use radar, which threat comes first, how submarines react.

Still outside, for step 2: which missile the close-in weapons take (`shared/sim/close_defence.cpp`), and whether a spread may be fired and decoys released (`shared/sim/torpedoes.cpp`). Going home for fuel ([GR-049](GR-049-flight-and-fuel.md)) is a rule, not a choice, and stays where it is.
