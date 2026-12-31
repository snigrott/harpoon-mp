# GR-125 — The computer attacks bases

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** the owner's request; house rule. All numbers are our own and PROVISIONAL.  
**Extends:** [GR-030](GR-030-computer-opponent.md), [GR-086](GR-086-computer-air-strikes.md). Uses [GR-117](GR-117-strikes-on-bases.md) and [GR-118](GR-118-bombs.md).

A side played by the computer bombs, shells and fires missiles at hostile bases. It gives the same orders as a player.

## Who may

A new rule of engagement, **Computer attacks bases** (`attack_bases`), for a side, a mission or a unit. WRA against ships on Hold forbids it as well.

| Choice | What it does | Play style |
|---|---|---|
| Never (`never`) | Nothing. This is also what a side without a style gets | |
| From afar (`from_afar`) | Only missiles, from at least 30 nm | Sneaky, Conservative |
| With care (`with_care`) | Also bombs and shells. If the base shoots, first its batteries | **Normal** |
| Press home (`press_home`) | The same, but other bombers do not wait for that, and ships go farther out of their way to shell | Bold |

- **A scenario forbids it** with `"rules_of_engagement": { "attack_bases": "never" }`.
- Orders that are about ships, submarines or aircraft only are not about bases. Ships with an area attack only bases in it. Aircraft of a land base go as far as they reach.
- The rule is for units under the computer. A player's units attack a base only by order, as before.
- **The computer never fires a nuclear weapon** (`nuclear` in a weapon record: the SS-N-21a).

## What it knows

Where the bases are is on everybody's chart. The state of an enemy base is not known. The computer goes by what its own side has done and seen:

- what it has sent at each part. Only weapons that have left the ship or aircraft count;
- hostile aircraft seen within 25 nm of the base in the last hour: they fly from it;
- own aircraft within 40 nm that were lost or had a missile guided onto them from there, or a missile seen over the base: it shoots.

## Which part

1. The **air defences**, if the base shoots and bombers would have to fly over it.
2. A **runway**, if aircraft are seen there.
3. Otherwise in turn the radar, the shelters, the buildings, the runway. Free-falling bombs go for the large ones: runway, shelters, buildings. Rockets, cluster bombs and retarded bombs ([GR-122](GR-122-low-attacks.md)) make no hole in a runway: they go for the shelters, then the buildings.

Each part gets a number of weapons, from 2 at the radar to 12 at the buildings. Four free-falling bombs count as one, because most of them miss. Then comes the next part. Nobody fires again until the last salvo has come down and 10 minutes have passed.
If the base still shoots, or aircraft still fly from it, that part is attacked again. A runway is attacked again after three hours, when its crews have filled the cuts. When all parts have had enough, other bases come first.

## Aircraft

Up to four aircraft of one base or carrier leave together, if they are armed with bombs or missiles for land and the base lies within 40% of their range, or farther with a tanker. Fighters go with them ([GR-126](GR-126-escorts-patrols-tankers.md)). The first wait in the air for the last, at most 15 minutes. Each has its own part to attack.
They fly there at 7,000 m, because low down a jet burns twice the fuel, and come down 50 nm before the base. They bomb from 1,500 m, with guided bombs from 6,000 m, with light weapons from 1,000 m or lower, and fly home when the bombs are gone. If they are fired at on the way, all but those with free-falling bombs turn to the batteries first.
The scenario chooses the load, as before. An aircraft with missiles for ships does not attack bases.

## Ships and submarines

- **Missiles** for land (Tomahawk TLAM-C, Kalibr) are fired by order from anywhere in reach, up to 8 at a time. The rules *Range against ships* and *Weapons kept back* count. A submarine does not fire while an enemy ship is known within 40 nm, unless it is told to press home.
- **Guns.** A ship fires at a base in reach every 30 seconds, unless an enemy ship is in reach of her guns, or nearly so. Half of the shells are kept for ships.
- A ship with nothing else to do goes up to 15 nm out of her way for that (40 nm on *Press home*), but not with an enemy ship known within 40 nm. She keeps 2 nm off the shore, and leaves alone a base that lies behind land. Carriers and ships in formation never go.

## Measured

Four A-6E, two with 12 Mk 82 and two with 4 GBU-12, against Kinloss 200 nm away. Three hours, 20 games each with other unit numbers. The base has 300 damage points.

| Base | Before | Normal | Sneaky |
|---|---|---|---|
| Without batteries: points left | 300 | 13 | 300 |
| With I-HAWK: points left | 300 | 107, no more flying in 18 of 20 | 300 |
| With I-HAWK: aircraft lost | 0 | 2.0 of 4 | 0 |

*Bold* gives the same numbers here as *Normal*: all four are on their way before the base has fired.

## Scenarios

Only *Norwegian Sea* has bases. No aircraft there carries bombs. The mission of USS Iowa is now also about bases, so she shells Andoya when the computer commands BLUE, until New Jersey is near. In one game Andoya was destroyed within the hour. With a player as BLUE nothing changes. New Jersey keeps to ships.

## Limitations

- Anti-radiation missiles are not used against the radar of a base.
- It does not know the weather over the target. Laser bombs that cannot be dropped twice are brought home.
- An aircraft lost near a base for another reason counts as shot down by it.
- It does not weigh which base matters most: the one that flies or shoots comes first, then the nearest. Bombers told to take care go to one that does not shoot, if there is one in reach.
- Bombers do not fly low to stay out of sight.

Values: `config/air_war.json`, changed by `player/air_war.json`. Code: `shared/doctrine/bases.cpp`, `shared/doctrine/air.cpp`, `shared/air_war_settings.hpp`. Tests: `tests/test_air_war.cpp`.
