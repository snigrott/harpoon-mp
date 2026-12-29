# GR-081 — Decisions

**Date:** 2026-12-28
**Status:** Steps 1 and 2 of 4 implemented; live acceptance pending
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

More than one decision asks these. Each has one answer, in `shared/doctrine/assess.hpp`, for a ship by itself and for the commander alike. The figures are provisional.

| Question | Answer |
|---|---|
| Am I under attack by a missile? | A VAMPIRE within 30 nm, or a hostile contact that flies at 300 kt or more within 30 nm and heads for the unit within 30°, or a hit. A VAMPIRE of which there is only a bearing counts for the ship that hears it |
| By a torpedo? | One within 8 nm, unless it clearly goes away (more than 90° off). Of a bearing only, as above |
| Is the report too old? | By [GR-078](GR-078-lost-contacts.md): nobody fires at a lost contact or takes alarm at it. What a receiver still hears is not lost. While a contact is in the picture, one can go after it |
| Is somebody else too near the target? | Friends and neutrals always count, **also on Free**. Unknown contacts count except on Free. A contact of unknown speed is taken to make 20 kt, any other at least 5 |
| Ship, aircraft or missile? | The contact's type. Without one, 100 kt or more flies. A plotted enemy of unknown kind that does not fly is a ship, even if it has only been heard |
| Is the target still there? | Only what the side knows ([GR-079](GR-079-sunk-ships.md)). A ship may fire at a wreck that nobody saw go down |

Three questions are still answered in more than one place: whom first, how much to fire, and from how far. They are as they were:

| Question | Ship by itself | Commander | Close defense |
|---|---|---|---|
| Whom first? | Known enemies, then the nearest. Missiles: the nearest | The nearest enemy | The missile fired at least, then the first to arrive |
| How much to fire? | The rounds that the rules set, then 20 s | Four rounds, then until they have arrived, and 60 s more | |
| From how far? | The share of the range that the rules set | 70% of it, 40% for a submarine's torpedoes | |

## What a unit knows

A unit decides by what it has seen or been told ([GR-082](GR-082-communications.md)), not by the whole picture of its side. The commander steers each unit by what that unit knows.

Close-in guns with a director fire only at a missile that the ship has seen or been told of; a mount with a radar of its own finds it alone. Torpedo decoys are released only against a torpedo that the ship knows of. A towed one is always out.

One thing is still asked of the real unit: whether the weapon can hit it at all. The game has no result for a ship-to-ship missile that meets a helicopter taken for a ship, so it is not fired.

## Steps

1. The decisions stand in one place, with their reasons. **Done**, without any change to the battles.
2. One answer to each shared question, and nothing that the side does not know. **Done**, except for the three above.
3. Sunk ships and breaking-up noises ([GR-080](GR-080-breaking-up-noises.md)) count in the commander's decisions.
4. New doctrine: when to use radar, which threat comes first, how submarines react.

Going home for fuel ([GR-049](GR-049-flight-and-fuel.md)) is a rule, not a choice, and stays where it is.
