# GR-102 — Asking who it is

**Date:** 2026-12-30  
**Status:** Implemented; live acceptance pending  
**Source:** House rule, decided by the owner on December 30, 2026. Harpoon V has no rule for it.

A unit calls an aircraft or a ship by voice and asks who it is. **What it hears is what somebody says, not what is so.** An answer
never identifies a contact, never changes whether it counts as friend or enemy, and never permits fire. It is kept with the
contact as its claim, with its time.

## The call

- Right-click a contact and choose **Ask Who It Is**. It is offered for aircraft, ships, submarines and contacts of unknown kind, a missile included: by what the side knows, never by what it is.
- The unit nearest to the contact speaks. A unit whose radio is on Passive speaks only if it is the one selected.
- Both need a working radio, may be 200 nm apart at most, and neither may be behind the other's horizon. Between two ships that is some 20 to 30 nm.
- **A submarine answers only on the surface.** Submerged it hears no radio; with its mast up it hears, and keeps quiet.
- An answer comes after 8 to 20 seconds. After 30 there will be none.
- **Silence, out of reach and nobody aboard look exactly alike**, and take as long.
- A call is no secret. The side that is called sees it, with the answer its unit gave. Another side with a unit in reach hears the words, but not from where they came.

## The answer

| Called | Before the shooting | Once it knows of shooting between the two sides |
|---|---|---|
| Civilian | The truth: callsign, tail number or ship's name, and where it comes from and goes to | The same |
| Military, *Tell the truth* (default) | "Military aircraft of Norway, callsign Lancer 21"; also "Warship" or "Submarine". Without a country when the scenario names none | Silence; the truth once in 20 |
| Military, *Stay silent* | Silence | Silence |
| Military, *Lie* | Aircraft: a flight between two cities that might pass there, on about its course if there is one. Ship: a merchant's name, with the voyage of another merchant about | Silence; the truth once in 20. **Never a lie** |

The setting is **When asked who they are** (`answer_calls`: `tell_the_truth`, `stay_silent`, `lie`) in the rules of engagement, for a side, a mission
or a unit ([GR-044](GR-044-missions-and-inheritance.md)). Whoever has lied once keeps to the same story, by voice and by transponder ([GR-103](GR-103-transponders.md)). **A ship that hides among
merchants** ([GR-097](GR-097-hiding-among-merchants.md)) never tells the truth: it lies if it may, and otherwise stays silent.

A unit knows of the shooting if it fired or was fired at itself, or has listened to the radio since its side did or was ([GR-082](GR-082-communications.md)).
Missiles, guns and torpedoes count, whether or not they hit.

**Callsigns** are invented. A flight is called by its number: Flight 283 is "Kittiwake 283". A civil aircraft without a number has a tail number. A scenario can give any unit
a `callsign`.

## The computer

- **It asks too:** once per contact in 15 minutes, if nobody knows it and its transponder has said nothing: aircraft up to 80 nm away and slower than 700 kt, ships up to 25 nm. Not submarines. Whoever keeps radio silence asks nobody. Rule of engagement **Computer asks unknown contacts** (`ask_contacts`, on by default; `ask_aircraft` is still read). A player's own units never ask by themselves.
- **It believes a likely story:** ships of the computer on WRA Free do not fire at an unknown aircraft that says it is civil, flies at 560 kt or less and, if its height is known, above 3,000 m. That ends when the ship knows of shooting between the two sides. It adds to [GR-099](GR-099-airways-and-civil-flights.md), which spares those that fly like an airliner.
- **A ship that says it is a warship is looked at before others**, as with AIS. That a ship says it is a merchant changes nothing: anybody can say so.
- A player's own ships do as they are told.
- It answers a player by the same rules. It lies in the play style Sneaky ([GR-104](GR-104-play-styles.md)), or where a scenario says so, such as in a hunt by chance.

## Where it is

| What | Where |
|---|---|
| Words, callsigns, settings | `shared/game_hailing.hpp`, `config/hailing.json` (own values in `player/hailing.json`) |
| Whether a unit answers, and what an answer is worth | `shared/doctrine/hailing.hpp` |
| The call and the answer | `shared/sim/hailing.cpp` |
| When the computer asks | `ComputerCommander::ask_who` in `shared/doctrine/identify.cpp` |
| Tests | `tests/test_hailing.cpp` |

## Limitations

- What the computer makes of silence, and of a voyage that does not fit the course, is in [GR-106](GR-106-finding-out-who-it-is.md).
- Equipment that answers by itself is [GR-103](GR-103-transponders.md).
- Nobody takes a bearing on whoever calls (E4), and nobody can tell a voice from another.
- The times, ranges and chances are our own estimates.
- A drone has nobody aboard and does not answer.
- Asking the same contact again and again costs nothing.
