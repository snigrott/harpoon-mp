# Scenario tools: what other games offer

2026-12-26. Decides what belongs in the scenario loader, the scenario editor and the
doctrine and rules of engagement windows now, and what can wait. The rules are in
[GR-038](../rules/GR-038-doctrine-and-scenario-tools.md).

## Sources

- **CMO:** [manual](https://ftp.matrixgames.com/pub/CommandModernOperations/CMO%20manual%20EBOOK.pdf), load window, sides, doctrine and ROE, patrol and strike missions, scenario editor.
- **Harpoon:** [Harpoon Classic 97 scenario editor help](https://discmaster.textfiles.com/file/22568/GAMBLERCD29B.BIN/DATA.Z/WSCENEDT.HLP/WSCENEDT.pdf).
- **Dangerous Waters:** its Mission Editor manual could not be reached. Used instead: a [forum tutorial](https://www.subsim.com/radioroom/showthread.php?p=2434946) on random starting positions. Check this column against the manual on the game's CD.

No screenshots of the three editors were compared.

## How they divide strategy and rules

| | What to do | How to fight |
|---|---|---|
| CMO | Missions (patrol, strike, support), each with an area | Doctrine and ROE, inherited from side to mission to unit |
| Harpoon Classic | Orders and paths for each group | A few group settings |
| Dangerous Waters | A tactic for each platform, such as a random box or waypoints | Not covered by the source used |
| Harpoon MP | **Doctrine**, one for each side, with an area | **Rules of engagement**, side and unit |

CMO's word "doctrine" covers what is called rules of engagement here.

## Decisions

| Function | CMO | Harpoon | DW | Decision |
|---|---|---|---|---|
| Scenario list with title and description | Yes | Yes | | **Now** |
| Choose a side when starting | Yes | Yes | | **Now** |
| Separate list of own scenarios; supplied ones never overwritten | Yes | Yes | | **Now** |
| Add, move, copy, delete, rename units on the map | Yes | Yes | Yes | **Now** |
| Course, speed, depth or altitude, sensors | Yes | Yes | | **Now** |
| Path for a unit | Yes | Yes | Yes | **Now**, up to 8 points |
| Briefing for each side | Yes | Yes | | **Now** |
| How sides regard each other | Yes | | | **Now**: hostile, neutral, friendly, unknown |
| Weather, sea, time of day | Yes | | | **Now** |
| A task and area the computer follows | Yes | Yes | Yes | **Now**: supplied doctrines, and the player's own |
| Weapon control, return fire, evasion, ranges, salvos | Yes | | | **Now**: had been there; presets added |
| Exceptions for a unit | Yes | | | **Now** |
| Check for mistakes | | Yes | | **Now** |
| Undo | | | | **Now** |
| Victory conditions, scoring, time limit | Yes | Yes | | Next: the game has no winner yet |
| Random starting positions, chance to appear | | Yes | Yes | Next: makes a scenario worth replaying |
| Saved game | Yes | | | Next |
| Several missions for a side | Yes | Yes | | Done: [GR-044](../rules/GR-044-missions-and-inheritance.md) |
| Groups and formations | Yes | Yes | | Later: needs escorts that keep station |
| Loadouts | Yes | Yes | | Later: only default loadouts exist |
| Sides beyond BLUE, RED and NEUTRAL | Yes | | | Later |
| Events, triggers, scripts | Yes | Staff notes | | Later |
| Crew skill | Yes | | | Later, with difficulty levels |
| Air tasking, refueling, mines, nuclear release | Yes | Nuclear | | Not planned: nothing in the game uses them |
