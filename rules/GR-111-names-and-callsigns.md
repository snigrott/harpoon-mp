# GR-111 — Names and callsigns

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** The American conventions below; the words and everything else are project decisions.

One module, `shared/naming.hpp`, makes up every name in the game: for groups ([GR-098](GR-098-groups.md)), missions ([GR-044](GR-044-missions-and-inheritance.md)) and tactical callsigns. It is only a suggestion everywhere: a player may write something else, and a name in use on the side is not suggested again.

## Optional scenario unit names

`unit_names` in `config/names.json` lists optional scenario names by country and unit type. The Scenario Editor offers these beside the editable name field when the selected unit matches. Names already used by another unit of its side are not offered; typing another name remains possible. USS Napier is an invented US submarine name, not a class or hull record. A player's `player/names.json` can override or extend the lists.

## Tactical callsigns

Each unit of BLUE and RED has a callsign on the nets of its own side, such as EAGLE-3. **Only that side sees it.** What a unit says to others, by radio or transponder, is a different callsign ([GR-102](GR-102-asking-who-it-is.md)), so that nobody learns from "TUNA-2" that it is a frigate.

**The rules** say who is called what, by side, country, tradition, type and class. The first that fits counts:

1. the player's `player/callsigns.json` (that of the computer that runs the game),
2. `callsigns` of the side in the scenario,
3. the game's `config/callsigns.json`: American fighters EAGLE-[num], British fighters PENCE-[num], NATO frigates TUNA-[num],
4. for all others a word of the list in `config/names.json`, drawn for each game, country and type.

```json
{ "rules": [
  { "country": "United States", "type": "fighter", "callsign": "EAGLE-[num]" },
  { "side": "RED", "type": "submarine", "callsign": "SHCHUKA-[nn]" },
  { "class": "F-14", "callsign": "TOMCAT-[flight]" }
] }
```

`[num]` counts 1, 2, 3; `[nn]` 01, 02, 03; `[flight]` 11 to 14, then 21 to 24, for flights of four; `[word]` is a drawn word. Types: fighter, attack, bomber, maritime_patrol, tanker, transport, helicopter, drone, carrier, battleship, cruiser, destroyer, frigate, corvette, submarine, ship, merchant, base, and aircraft or warship for all of them. An aircraft's type is `role` in its record.

**In the game:**

- **Orders > Tactical Callsign**, also on right-click, changes that of the unit or of all selected units: PIKE-[num] makes PIKE-1, PIKE-2. **By the Rules** goes back.
- **Orders > Load Callsign Rules** takes a player's own file for the units that no other player commands. So two players on a side can tell their units apart.
- **Map > Own Units By** shows the name, the callsign or both. The unit list and the Unit Status show the callsign in any case.
- In a scenario: `callsigns` for a side, `tactical_callsign` for one unit.

## Missions

A new mission gets a name at once, and **Suggest Another** is beside the field, also in the Scenario Editor: Silent Trident for NATO, Saturn for Russia, Lijian San for China.

## What the conventions are

- **Aircraft callsigns, United States Air Force:** a spoken word of 4 to 6 letters with a number of one or two digits, 01 to 99; for operations they are to change from time to time ([AFI 33-217](https://irp.fas.org/doddir/usaf/33-217.htm), 1995). Hence our word lengths, and a new word for each game.
- **Ships:** voice callsigns are in books, JANAP 119 and ACP 113 ([Navy training manual](https://informationtechniciantraining.tpub.com/14226/css/Radiotelephone-Call-Signs-50.htm)). We do not copy them: a list of real ones for each ship is not what is wanted here.
- **Operations, United States:** a nickname is two separate words; the first begins with letters that are assigned to the command, the second is free ([CJCSM 3150.29E](https://www.esd.whs.mil/Portals/54/Documents/FOID/Reading%20Room/Joint_Staff/17-FR-1608_CJCSM_3150.29E.pdf)). We use two words, without the letters.
- **Russia and China:** we found no published standard for either. Words and forms are our own.

## Limitations

- Messages and the server's log call units by name.
- Neutral and civil units have no tactical callsign.
- Files are written by hand: there is no window for the rules yet.

Code: `shared/naming.hpp`, `shared/sim/orders.cpp` (`callsign_for`, `mission_name`), `client/v2/MainWindow.cpp` (`nameCallsign`, `loadCallsigns`). Tests: `tests/test_naming.cpp`, `tests/test_computer.cpp`.
