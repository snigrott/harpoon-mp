# GR-103 — Transponders: IFF and AIS

**Date:** 2026-12-30  
**Status:** Implemented; live acceptance pending  
**Source:** House rule, decided by the owner on December 30, 2026. Harpoon V has no rule for it.

Equipment that tells others by itself who a unit is: for aircraft IFF, or its civil counterpart, and for ships AIS. As with a
question by voice ([GR-102](GR-102-asking-who-it-is.md)), **what it says is a claim**: it never identifies a contact, never changes whether it counts
as friend or enemy, and never permits fire.

## Who sends

| Unit | Sends |
|---|---|
| Neutral | Always, and the truth |
| BLUE or RED, *On* | The truth |
| BLUE or RED, *Off in a fight* (default) | The truth, until it knows of shooting between its side and another |
| BLUE or RED, *Off* | Nothing |

- The setting is **Transponder (IFF, AIS)** (`transponder`: `on`, `off_in_a_fight`, `off`) in the rules of engagement, for a side, a mission or a unit ([GR-044](GR-044-missions-and-inheritance.md)).
- **Military units send what they are and a callsign**, such as "Warship, callsign Buckler 48", never a side or a country. Who that is has to be found out. Asked by voice, they name their country if the scenario gives one; "Red" and "Blue" are not countries and are never said (after the first playtest, December 31, 2026).
- **It tells the same story as the voice.** A unit that is to lie when asked (`answer_calls`: `lie`) sends that lie too: an airliner's flight, or a merchant's name with the voyage of another merchant about. Once it knows of shooting it sends nothing, whatever the setting: nobody lies in a fight.
- **A ship that hides among merchants** ([GR-097](GR-097-hiding-among-merchants.md)) never sends the truth. Unless it may lie it sends nothing, and that is odd in itself.
- A supply ship of BLUE or RED sends its own name, not that it is a warship.
- Without power, abandoned, submerged or on land: nothing.
- When a unit knows of shooting is in GR-102.

## Who receives

- **A signal names a contact, it does not find one.** The side must have it on the plot with a position already, by its own sensors.
- **Aircraft answer a radar.** A unit of the side within 200 nm, not beyond the horizon, must have a radar on the air at that moment. In radio and radar silence nobody asks, and nobody is answered.
- **Ships send by themselves.** Any unit of the side with an aerial above the water, within 40 nm and not beyond the horizon, receives it with its radar off.
- What was received stays with the contact, with its age.
- **Nothing received proves nothing:** switched off, broken, no radar on the air, or too far.

**By the date of the scenario:** aircraft have it from 1955, ships from 2002. A scenario without a date plays today.

## The computer

- A ship that sends that it is a warship is looked at before others.
- On WRA Free, its ships spare an aircraft with a likely civil story by transponder as by voice (GR-102).
- It does not ask by voice who has said so already.
- A RED ship that hides in a hunt by chance sends a merchant's name. Otherwise the one ship without AIS would be it.

## Where it is

| What | Where |
|---|---|
| The setting | `transponder` in `shared/game_doctrine.hpp`, default in `config/doctrines.json` |
| **Whether a unit sends, and the truth** | `shared/doctrine/identification.hpp` |
| Who has one, and who receives it | `shared/sensors/transponder.cpp` |
| Ranges, years and invented names | `config/hailing.json` |
| Tests | `tests/test_hailing.cpp` |

## Limitations

- A transponder is no emission that others can find a unit by. Really AIS gives a ship's position to everybody: here a ship must be seen first.
- No secret military codes: one's own units are always known, so they are not needed.
- The computer does not wonder yet about a ship without AIS, or one whose voyage does not fit (T1). Its ships on WRA Free do not spare merchants for their AIS.
- Wartime IFF before 1955 is left out: nobody but one's own side could read it.
- Ranges and years are our own round figures.
