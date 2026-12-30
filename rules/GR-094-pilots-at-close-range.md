# GR-094 — What pilots do at close range

**Date:** 2026-12-29  
**Status:** Implemented; live acceptance pending  
**Source:** Our own flight physics ([GR-093](GR-093-turning-and-energy.md)). Harpoon V 9.4 settles a dogfight with a circle and a die roll for position; here the aircraft really fly for it.

When a hostile aircraft comes close, the pilot leaves his orders for a while and flies by himself. It holds for every aircraft, whoever commands it. Afterwards he goes back to his ordered course, speed, height, route or station.

## What he does

In this order:

| Decision | When | How |
|---|---|---|
| Throws off a missile | One is coming ([GR-048](GR-048-evading-and-withdrawing.md)) | Before anything else |
| **Breaks** | Somebody within 3 nm is behind him with the nose on him | The hardest turn, towards the other |
| **Leaves** | He is short of fuel, has no missiles left, or there are twice as many of them as fighters on his side | Straight away until 25 nm clear. Afterburner only while they are within 8 nm, and not when short of fuel |
| **Attacks** | Somebody comes within 10 nm; the fight goes on out to 15 nm | Meets him, turns in behind his tail, matches his height, and stays there without racing past |

- **Who attacks:** fighters with air-to-air missiles left and a maneuver rating of at least 3. A MiG-31 or a bomber does not look for a turning fight, but it breaks.
- **Who leaves:** aircraft with air-to-air missiles in their record that are not on their way home already.
- **Settings:** *Weapons, air* on Hold: he does not attack. *Evade when attacked* off: he neither breaks nor leaves. On Free he also fights aircraft that nobody has identified, by the same rule as for firing.
- **The player comes first.** A new course, height or unit to follow is obeyed for a minute, whoever is near. Only a missile is still evaded.

## What he knows

Only what he has seen or been told ([GR-082](GR-082-communications.md)). In a turn his radar looks elsewhere, so he flies on for up to 45 seconds to where the other should be. In daylight he sees a fighter at up to about 4 nm.

**Corrected here:** for a minute after a radar had lost a contact, a sighting could not change its position. For an aircraft it does now: two fighters less than 2 nm apart no longer lose each other.

## Fuel

An aircraft that has thrown off a missile goes away at full military power instead of afterburner. Fighters used to flee until their tanks were empty.

## Effect

One against one, starting 9 nm apart and nose to nose, no weapons fired, 20 fights of 400 seconds. *Behind*: within 3 nm, the nose within 30° of the other and in the rear 60° of him on either side.

| Fight | Behind the other, seconds a fight |
|---|---|
| F-15C / MiG-29 | 0 / 212 |
| F-15C / Su-27 | 21 / 0 |
| F/A-18E / J-11B | 178 / 0 |
| F-14A / Su-27 | 230 / 0 |

An aircraft that stays in the air at a lower speed turns in a smaller circle, and that decides it. The table is therefore as good as the slowest speeds in the records.

With weapons, 20 fights each, average losses, first side / second side:

| Fight | Before | After |
|---|---|---|
| F-14A / MiG-29, 2 against 2 from 60 nm | 0.0 / 1.95 | 0.0 / 0.1 |
| F-15C / J-11B, the same | 0.9 / 0.15 | 0.95 / 0.2 |
| F-15C / Su-35S, the same | 1.3 / 0.05 | 1.75 / 0.0 |
| F/A-18E / J-11B, the same | 0.35 / 1.3 | 0.35 / 1.3 |

The MiG-29s of the first row had run out of fuel; now they get away.

## Values

In `config/dogfight.json`; `player/dogfight.json` changes them. All PROVISIONAL.

## Limitations

- **Being behind somebody is not worth anything yet.** Heat seekers can still be fired in any direction, and there are no guns. That is the next step (A1, A9).
- Fights are level: nobody climbs or dives to win speed.
- Each pilot decides for himself. Wingmen do not split up or cover each other.
- Aircraft do not run into each other.
- Helicopters and drones do not take part.

Code: `shared/doctrine/dogfight.cpp`, `shared/sim/dogfight.cpp`, `shared/game_dogfight.hpp`. Tests: `tests/test_dogfight.cpp`.
