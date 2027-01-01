# GR-113 — Mines

**Date:** 2026-12-31  
**Status:** Stage 1 of 3 implemented, stage 2 in [GR-127](GR-127-minesweeping.md); live acceptance pending  
**Source:** Harpoon V chapter 13, with 14.1.2 and 14.1.7 for damage; for American mines Annex G of *America's Navy*. Compared with the pages on December 31, 2026; the errata of July 28, 2026 change none of it. The owner's decisions of December 31, 2026: whoever hits a mine knows that it was one, and the computer does not avoid fields that nobody has found.

## A field

Parallel lines of mines between two places. Mines in a line = length / distance + 1. The field is as deep as (lines + 1) × the distance between lines, which is 300 yards unless a scenario says otherwise.

A ship or submarine is attacked once for each stretch of (depth / lines) that it sails in the field, so once by each line that it crosses. The way counts, not the time or the length of a step. The attack is by the line nearest to the middle of the stretch.

## Chance of a hit

A number of yards for the size of the ship, divided by the distance between the mines, times the share of the line that has not gone off yet:

| Size | A | B | C | D | E to G |
|---|---|---|---|---|---|
| Contact | 30 | 24 | 14 | 8 | 5 |
| Influence | 56 | 45 | 26 | 15 | 9 |

- Warships count one size smaller for magnetic mines, as they are degaussed. Civilian ships do not.
- At 15 kt or more, one size larger for acoustic mines.
- Below 5 kt, one size smaller for pressure mines, except F and G.
- A supertanker adds 15%. The rulebook's limit is 160,000 dwt; records have the displacement, so 185,000 t is used. PROVISIONAL.
- With two fuzes both changes count.
- A field dropped by an aircraft is scattered: half the chance. The rulebook halves the number of attacks, which comes to the same on average.

## Depth

| Mine | Surface ships | Submarines |
|---|---|---|
| Contact, down to 25 m | All | At periscope depth |
| Influence, down to 25 m | All | At periscope depth |
| Influence, 25 to 50 m | Sizes A to C, with 30% of the damage | From 25 to 50 m; at periscope depth with 30% of the damage |
| Deeper | None | In the same band of depth |

A bottom mine is as deep as the water, a moored one as deep as it hangs: 5 m, or as the scenario says. Each type has a deepest water in which it works; the depth is that of the map ([GR-046](GR-046-sea-depths.md)), the middle of its band. Where nobody knows the depth, the mine works as in shallow water.

## Damage

Like that of a torpedo ([GR-026](GR-026-damage.md), [GR-027](GR-027-critical-hits.md)). Half of the contact mines that hit strike the bow, which halves the damage. The others strike the side, where a belt of more than 5 cm takes 10 to 50% and the torpedo protection its share. They always cause flooding. Influence mines go off below all that. Of influence mines that hit, 40% do the full damage, 30% do 60%, 20% do 30% and 10% do 15%. 

A hit of 60% or more of the ship's original points breaks her keel with 80%, and she sinks at once. A submarine takes the same damage, and her pressure hull is opened with 50% (sizes A and B) or 80% by an influence mine that does more than the least damage, and by a contact mine with twice the chance of an ahead-thrown weapon; at shallow depth she then comes up with 15%.

Each mine goes off once.

The ship's side is told that it was a mine. The side that laid it is told nothing. Nobody is taken for the attacker, so nobody fires back or goes looking for him.

## The mines

| Mine | Navy | Kind | Laid by | Water | Damage |
|---|---|---|---|---|---|
| Mk 6 | US | Moored, contact | Ships | 914 m | 62 |
| Mk 52 Mod 5 | US | Bottom, magnetic and acoustic | Aircraft | 47 m | 149 |
| M-08 | Russian | Moored, contact | Ships | 110 m | 59 |
| AMD-2-500 | Soviet | Bottom, magnetic and acoustic | Ships, aircraft | 50 m | 132 |
| C-1-1000 | Chinese | Bottom, magnetic and acoustic | All | 60 m | 242 |
| EMC | German | Moored, contact | Ships, submarines | 500 m | 81 |

Damage by our own formula for torpedoes, from the charge, also for submarines. Annex G of *America's Navy* gives the Mk 6 the same 62 points and the Mk 52 147. ([DATABASE_FORMULAS.md](../docs/DATABASE_FORMULAS.md)). Sources and what is estimated are in each record.

## Laying

The scenario says what a unit carries (`mines`). The player chooses the type, the distance between mines and the two ends of the line. The unit sails there and along it, and the line grows behind it. It stops when it has no more, at the end of the line, or with a new course.

| Layer | Mines in three minutes | Fastest | Highest sea state |
|---|---|---|---|
| Minelayer | 20 | 20 kt | 4 |
| Rails (Sovremenny, Udaloy) | 16 | 20 kt | 4 |
| Converted merchant | 12 | 20 kt | 4 |
| Other ship | 8 | 20 kt | 4 |
| Submarine | One for each tube in three turns | 5 kt | 5 |
| Aircraft, up to 300 m high | As it flies | | |

A ship goes only as fast as it can put its mines down: with rails, 15.8 kt at 100 yards. Contact mines lie at least 50 yards apart, influence mines 75. Mines work six minutes after they were laid, nine if they lie deeper than 50 m: the second and the third turn after it. Aircraft drop theirs 100 to 600 yards apart; the rulebook throws a die for that.

Refused, with the reason: none aboard, water too deep or too shallow, land, sea too rough, wrong distance, line too short or too long.

## One's own fields

Mines do not know friend from foe. Units under the computer, units that follow others and sides without a player go round the fields of their own side: they steer for the nearest corner, or through a safe lane. So does a player's ship on a route; steered by hand she gets a warning, *mines ahead*, and goes where she is told. Enemy fields that nobody has found are avoided by nobody ([GR-127](GR-127-minesweeping.md)).

## On the map

The own side's fields: a shaded box with the type and how many are left; dashed until all of them work.

## Values

`config/mines.json` (`player/mines.json`), the records of category `mine`, and `minelaying` in a ship's record. In a scenario: `minefields` of a side, `mines` of a unit.

## Limitations

- Stage 3: the computer lays fields; the Scenario Editor; mines that release a torpedo, mobile, antenna and controlled mines.
- A ship in a fight lays as fast as at other times; the rulebook halves it.
- Mines are aboard besides the usual load. A submarine does not leave torpedoes ashore for them, and their weight does not slow an aircraft.
- One order lays one line, moored mines at 5 m. For several lines, order several.
- Hull deformation, which a submarine suffers when her pressure hull holds, is not modelled for any weapon.
- Aircraft that are made ready again get the mines back with which they started.

Code: `shared/game_mines.hpp`, `shared/mine_settings.hpp`, `shared/sim/mines.cpp`. Tests: `tests/test_mines.cpp`. Scenario: `scenarios/tutorial_4_mines.json`.
