# GR-127 — Known mines, safe lanes, sweeping and hunting

**Date:** 2027-01-01  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V sections 13.2, 13.4 and 13.8, compared with the pages on January 1, 2027. Owner's decisions of December 31, 2026: whoever hits a mine knows that it was one; the computer does not avoid fields that nobody has found; once one is found, the side learns of it by radio. What is our own is marked so.

Mines themselves are in [GR-113](GR-113-mines.md).

## What a side knows

- **Mines met here:** where a unit strikes, sweeps or finds a mine, its side gets a mark of 1 nm by 1 nm. Our own.
- It is on the map as soon as the unit can report: at once, unless its radio is silent, broken or under water. Until then only the unit itself keeps clear of the place. If it sinks first, nobody learns of it. Neutral ships do not warn each other.
- **Marked by hand:** a player can mark an area as mined, or a lane as safe, and take marks away. They belong to the whole side.

## Keeping clear

Fields of one's own, and marked areas, are avoided by:

- units under the computer, units that follow others, and sides without a player;
- a player's ships **on a route**. They say so once. Steered by hand, a ship goes where she is told, with the warning *mines ahead*.

They go round, or through a safe lane if that is shorter: they line up a mile outside it and keep to its middle. A unit that is to go to a place inside the area goes there.

## Safe passages

A field of a scenario may have `passages`: 2 to 8 points, 500 yards wide unless it says otherwise. No mines lie there, and the field's own side knows it. The rulebook wants at least one bend.

## Sweeping

Gear is in the record of a ship or helicopter (`minesweeping`).

| Gear | Against | Width | Fastest | To stream |
|---|---|---|---|---|
| Wire | Moored mines, whatever their fuze | 500 yd | 15 kt | 60 min |
| Magnetic | Magnetic mines | 200 yd | 12 kt | 30 min |
| Acoustic | Acoustic mines | 250 yd | 7 kt | 30 min |
| Hunting sonar | Every mine | 200 yd (our own) | 4 kt (our own) | – |

- **Streaming** at 5 kt or less; the game stops the ship. Taking it in takes as long (our own). With gear out a ship keeps to its speed, whatever she is ordered.
- **Two fuzes need both sweeps at once.** Only some ships can tow both (`together`).
- **Turning with a wire** costs 24 minutes: 12 to shorten it and 12 to let it out.
- **Helicopters** sweep at 20 kt, with one kind of gear, and mines do not harm them. Two passes count as one. 10 minutes to stream is our own.
- **A pass** is the gear going once from end to end of the lane. Passes of several units in the same lane add up.
- A ship with sweep gear out counts as size C.

**What is left** of the chance of a hit in the lane = (share by pass) to the power of the passes, and never less than 0.25:

| Generation of the mine | 1 | 2 | 3 |
|---|---|---|---|
| Moored, by wire | 0.70 | 0.80 | 0.85 |
| Influence, by its sweeps | 0.74 | 0.85 | 0.90 |

The formula is our own. It follows the tables of 13.8.4 to within 0.03 for moored mines and 0.1 for influence mines. The quarter that is always left is the rulebook's.

No influence sweep works against pressure mines, mines with three fuzes or those of the fourth generation.

When the ordered passes are done, and nobody else is at work in it, the lane **counts as safe**: ships take it. That is a judgement, not a promise.

## Hunting

The hunter goes along the lane once. At each line of a field she finds the mines within the lane and destroys them one by one. Each takes half an hour to three hours, and she lies still. Nothing is left in the lane then. Not in a fight: the time stands still for 30 minutes after she was hit (our own).

Her sonar sees the mines ahead, so those of the lane do not attack her while she hunts (our own; the rulebook does not say).

## Units

| Unit | Gear |
|---|---|
| Avenger (US) | Wire, magnetic and acoustic together, hunting |
| Natya I, Project 266M (Soviet) | Wire, magnetic and acoustic together |
| MH-53E Sea Dragon (US) | Wire, magnetic or acoustic |

## Values

`sweeping` in `config/mines.json`, and the player's own in `player/mines.json`.

## Limitations

- A safe lane is no wider than its gear. For a wider one, sweep two side by side.
- Helicopters do not hunt, and ships that hunt need no divers or vehicles that could be lost.
- The computer does not sweep by itself, and orders for sweeping cannot go into a scenario: stage 3, with the Scenario Editor, controlled, mobile, antenna and torpedo mines.

Code: `shared/game_minesweeping.hpp`, `shared/sim/minesweeping.cpp`. Tests: `tests/test_minesweeping.cpp`. Scenario: `scenarios/tutorial_5_minesweeping.json`.
