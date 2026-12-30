# GR-096 — Guns, dogfight missiles and surprise

**Date:** 2026-12-29  
**Status:** Implemented; live acceptance pending  
**Source:** Geometry and ballistics. Replaces the position throw, the gun attack table and the surprise throw of Harpoon V 9.4: position comes from flying ([GR-093](GR-093-turning-and-energy.md), [GR-094](GR-094-pilots-at-close-range.md)), hits from where the shells go, and surprise from what a pilot can see.

## Heat seekers need the nose

The seeker has to see the target before the missile leaves. `off_nose_deg` in the weapon record says how far to the side of the nose that can be:

| Missile | Degrees | Basis |
|---|---|---|
| AIM-9X | 90 | Forum figure |
| R-73 | 45 | Forum figure |
| PL-8B | 30 | Estimate |
| AIM-9M | 28 | Estimate |
| R-60M | 20 | Forum figure |

Radar missiles have the arc of the fighter's radar, as before ([GR-017](GR-017-sam-torpedo-asw-employment.md)). Before this rule a heat seeker could be fired backwards.

## Guns

A pilot fires by himself while he attacks ([GR-094](GR-094-pilots-at-close-range.md)): at 150 to 900 m, with the nose within 5° of the lead for a second, and the other in sight. *Weapons, air* on Hold stops him. A burst is one second, with two seconds between bursts.

How many shells hit:

1. **Spread:** gun and pilot together scatter by 8 thousandths of the range.
2. **Turning target:** while the shells fly, it moves off its path by ½ × acceleration × time². The pilot foresees 70 per cent of that; the rest is added to the spread.
3. **Size:** what the target shows, from its length, span and height: 6 to 7 m² from behind for a fighter, over 30 m² from the side.
4. **Hits:** the share of a round spread that falls on that size, times the shells fired. One throw decides between more and fewer.

A shell of 100 g does 1.5 damage points, heavier ones more. An aircraft is lost once that adds up to its damage points; until then it flies on.

| Aircraft | Gun | Shells | Bursts | Shell |
|---|---|---|---|---|
| F-14A | M61A1, 6,000 a minute | 675 | 6 | 100 g |
| F-15C | M61A1 | 940 | 9 | 100 g |
| F/A-18E | M61A2, 6,000 a minute | 412 | 4 | 100 g |
| Su-27, MiG-29, J-11B, J-15, Su-35S | GSh-30-1, 1,500 a minute | 150 | 6 | 390 g |
| Ar 196 | 2 MG FF/M, 1,080 a minute | 180 | 10 | 115 g |
| Hudson | 2 Browning .303, 2,300 a minute | 1,000 | 26 | 11 g |
| MiG-31 | GSh-6-23, 8,000 a minute | 260 | 2 | 175 g |

**Aircraft that never carry missiles**, as those of 1941, attack too, if their maneuver rating is at least 1 (`least_rating_with_gun_only`).

**With only the gun left** a pilot attacks somebody within 3 nm. Farther away he leaves: the other may still have missiles. While he has missiles he stays about 0.9 nm behind the other, with only the gun 300 m.

Shells are filled up like missiles when the aircraft is made ready again.

## Surprise

- **Nobody sees straight behind him.** In a fighter, 30° to each side of the tail is hidden from the pilot's own eyes. A radar warning receiver, or somebody else of his side, can still tell him.
- **In sight:** somebody he has seen himself within 3 nm he keeps his eyes on, until it is behind him or farther away. He then knows exactly where it flies.
- Who does not know of an attacker does not evade and does not turn. Missiles and shells hit him far more often. There is no extra throw for it.
- An aircraft that turns with 3 g or more for another reason is harder to hit: half its maneuver rating counts, without its jammers and flares counting in full ([GR-090](GR-090-air-to-air-missiles.md)).

## Effect

20 fights each, average losses, first side / second side:

| Fight | Before | After |
|---|---|---|
| F-15C behind an Su-27, 2 nm | 0.5 / 0.8 | 0.0 / 1.0 |
| Two F-15C / one Su-27, from 9 nm | 0.2 / 0.9 | 0.0 / 1.0 |
| F-15C / Su-27, nose to nose from 9 nm | 0.5 / 0.6 | 0.4 / 0.3 |
| F-15C / MiG-29, the same | 0.45 / 0.55 | 0.1 / 0.5 |
| F/A-18E / J-11B, the same | 0.2 / 0.6 | 0.05 / 0.6 |
| F/A-18E / J-11B, 2 against 2 from 60 nm | 0.35 / 1.3 | 0.35 / 1.3 |

With the gun alone, the F-15C behind the Su-27 won all 20 fights, with about three bursts.

## Values

Gun and sight: `config/dogfight.json` (`player/dogfight.json`). Turning targets: `config/air_combat.json` (`player/air_combat.json`). All PROVISIONAL.

## Limitations

- A damaged aircraft flies as well as before, and does not go home for it.
- No tail guns or turrets, as on the Tu-22M3, Sunderland and Hudson, and no gun pods. **So the big aircraft of 1941 are easier prey than they were:** in 20 fights an Ar 196 close behind a Sunderland shot it down 19 times. The nimble Walrus got away every time.
- Guns are not used against ships, helicopters that hover, or missiles, except that a pilot also fires at a helicopter he is behind.
- No missile in the catalogue needs the tail of its target. Older ones would (A9).
- The height difference counts for the range but not for the aim.
- The player does not see the shells left on the unit's page, only in the messages.

Code: `shared/game_air_gun.hpp`, `shared/sim/air_combat.cpp`, `shared/sim/launch.cpp`. Tests: `tests/test_dogfight.cpp`.
