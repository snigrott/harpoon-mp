# GR-082 — Communications

**Date:** 2026-12-28
**Status:** Implemented; live acceptance pending
**Source:** Harpoon V 6.3.9 and 6.3.10 (data links), the flashing light table, 3.2.1 (masts). The times, the added doubt and the lamp's use for contacts are project decisions.

A unit acts on what **it** knows: what it sees itself, and what it has been told. The map still shows the player everything that anybody on the side knows. A contact that some of the side's units have not heard of is marked `(not shared)`.

## Radio

**Radio** is a doctrine setting beside Radar and Sonar. It is set for a side, a mission or a unit, by the player or the scenario.

| Setting | The unit |
|---|---|
| Active | reports all the time |
| **Intermittent** (default) | reports every so many minutes: **Radio reports every**, 3 by default |
| Passive | reports nothing |

- Whatever the setting, a unit **hears** reports and takes orders. Listening gives nobody away.
- **Report an attack at once** (default on): for a minute after it was fired at, an Intermittent unit reports as an Active one. Passive always stays silent.
- A report holds what the unit, and those who read its lamp, noticed in the last 30 seconds.
- A unit needs power and an aerial above the water. **A submerged submarine neither sends nor hears until its mast is up.** Then it catches up with the reports. Deeper, it can hear with a wire antenna (below).

In a scenario, with the other rules of engagement: `"rules_of_engagement": { "radio": "passive", "radio_interval": 5, "urgent_reports": false }`.

## Links

Every ship and aircraft has voice and teletype. A data link comes on top (`data_link` in its record). Two units use it with each other only if both links are of the same **family**, and then the slower one decides. Otherwise they talk.

| Link | Examples | Active reports | The receiver adds to the doubt |
|---|---|---|---|
| Voice, teletype | Everybody, all of the Second World War | every 60 s | 2 nm |
| Slow | Link 14 | every 30 s | 2 nm |
| Near-real-time | Links 4A and 11 | at once | 0.5 nm |
| Real-time | Link 16, Hawklink, Mineral | at once | nothing |

A report gets older until the next one, and its position less certain. Without news it is no longer good enough to aim by.

Drones keep their control link ([GR-043](GR-043-unmanned-vehicles.md)). What one sees, its ship sees.

## Wire antennas

A submarine can stream a wire that floats up while the boat stays below periscope depth (`wire_antenna` in its record; **Stream wire antenna** in Unit Status). With it the boat hears what others report, in the quality of teletype. **It cannot send**, so its own contacts stay `(not shared)`.

- It takes 3 minutes to stream. A boat that starts slow and not too deep has it out.
- Too deep, the boat hears nothing until it comes up again. Too fast, the wire is reeled in.
- The computer streams it when its boat is slow enough.

| Boat | Up to | Down to |
|---|---|---|
| Improved Los Angeles | 8 kt | 120 m |
| Victor III | 8 kt | 100 m |
| Kilo | 5 kt | 60 m |

America's Navy says of the Los Angeles class only that it has buoyant cable communications. Published sources agree that such wires only receive and that speed and depth limit them severely, without figures for these boats, so **the limits are estimates**, and so is that both Soviet classes have one. Orca has none; Harpoon calls it by sonar ([GR-043](GR-043-unmanned-vehicles.md)).

## Lamps

Units of a side that see each other's lamps always know the same, also in radio silence and through others in between. It counts as voice. Harpoon gives the ranges, but allows no contact reports by lamp; that is a house rule.

| Visibility | 100% | 70% | 40% | 20% | 10% | 5% | 2% |
|---|---|---|---|---|---|---|---|
| By day, thousand yards | 16 | 11.2 | 6.4 | 3.2 | 1.6 | 0.8 | 0.3 |
| By night | 20 | 20 | 20 | 20 | 10 | 5 | 2 |

## What follows

- A ship's own guns, missiles and decoys answer only to what it knows. So does the computer commander, for each unit.
- An order to fire at a contact that the ship has had no report of is refused: `NOT FIRED: ... has had no report of this contact`.
- A unit that is cut off keeps its orders and its doctrine.
- What a unit has once heard it remembers, as long as the side has the contact.
- A contact that no unit ever reported was in the orders. Everybody knows it. Bases are on the chart.

## The records

Harpoon's annexes name a data link for few ships. `basis` says where each comes from: `published` if the rulebook or the unit's reference record names it, else `estimated`, from its navy, year and combat system.

| Family | Published | Estimated |
|---|---|---|
| NATO | Iowa 1990 (Link 11), Perry short hull (Link 14), SH-60B (Hawklink) | Burke (Link 16); Biddle, Nimitz, Doyle, Improved Los Angeles, P-3C (Link 11); F-14A (Link 4A) |
| Soviet | Sovremenny (Mineral) | Kiev, Kirov, Slava, Krivak, Udaloy, Nanuchka, MiG-31, Su-27 |
| China | Types 052D and 054A (Mineral-ME) | |

All others have voice only.

## What the player sees

**Unit Status** has a line for each own unit, with a colored dot:

| Dot | Meaning | Example |
|---|---|---|
| Green | Reports all the time | `Link 16, reporting all the time` |
| Blue | Reports at intervals | `Link 11, next report in 1 min 40 s` |
| Yellow | Hears, does not report | `Radio silence`, `Wire antenna` |
| Red | Neither | `No contact, last heard 12 min ago` |

- A contact's details say who sees it, and how and when the others were told: `Seen by USS Doyle, reported by data link 20 s ago`.
- On the map a red dot marks an own unit that is cut off.
- **Map > Links** draws thin pale lines, as CMO does. *Drones and Weapons of the Selected Unit* (default): from each drone, wire-guided torpedo and missile guided by the ship to the unit that controls it, dashed when a drone's link is broken. *All* adds a line from each ship to the nearest one it is in contact with. *Off* draws none.

## Settings

All values are read from files when a game is loaded; the code holds only the logic. To change some, put only those in the player's file, which updates leave alone.

| What | Supplied in | The player's |
|---|---|---|
| Report times, added doubt, lamp ranges, time to stream a wire | `config/communications.json` | `player/communications.json` |
| Rules of engagement of a side whose scenario sets none, with Radio and its interval | `defaults` in `config/doctrines.json` | `defaults` in `player/doctrines.json` |
| Data link and wire antenna of a class | its record in `database/` | a copy of the record, made in the Database Editor |

Example of `player/communications.json`: `{ "links": { "voice": { "active_report_sec": 90 } } }`. A file that cannot be used is left out, and the server's log says why. In a network game the server's files count.

## Where it is

| Question | Answered in |
|---|---|
| What there is | `shared/game_comms.hpp`, read by `shared/comms_settings.hpp` |
| Who has heard what, and how well | `shared/sim/comms.cpp` |
| What the player is shown | `shared/link_presentation.hpp` |
| What the ship and the commander do with it | `shared/doctrine/` ([GR-081](GR-081-decisions.md)) |

## Limits

- The player sees the position of every unit, also of one that is cut off. Orders reach it too, unless the scenario says that they wait ([GR-124](GR-124-radio-war.md)).
- Who hears a transmission, and jammed radios: see [GR-124](GR-124-radio-war.md).
- Hawklink reaches every ship of the family, not only the helicopter's own.
- Neutral units share everything.
- Nobody sees or hears a wire antenna, and turning does not disturb it.

Test: `tests/test_comms.cpp`.
