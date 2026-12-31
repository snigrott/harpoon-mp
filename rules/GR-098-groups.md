# GR-098 — Groups

**Date:** 2026-12-30  
**Status:** Implemented; live acceptance pending  
**Source:** House rule, after the groups of Harpoon Classic. Formations are [GR-089](GR-089-formations.md), missions [GR-044](GR-044-missions-and-inheritance.md).

A group is a list of own units that players order together. The server keeps it, so it is there after a new connection, in a saved
game, and for every player of the side. The other side is told nothing of it.

## For the player

- Select units (Shift and drag, or Shift-click) and choose **Join Group** (F7). They get the lowest free number.
- **The name:** after joining, a field opens with a suggestion in the way of the side. Take it, write another, or press **Suggest Another**; later with right-click > **Group > Name Group**. While nobody has named the group, the suggestion follows what is in it.
- A click on one of them takes command of all. The unit list shows the name, and right-click > **Group** lists every group.
- **Leave Group** takes out the unit under command. **Split Group** (F8) ends the group for everybody. Esc only lets go: the group stays.
- A unit is in one group at most. One unit alone is none.
- Joining is staff work: it reaches units without a link, takes effect at once also while time stands still, and changes no other order.
- Aircraft stay in their group while on deck and are ordered with it again when they fly. Bases cannot join.

An order for a group is still one ordinary order for each unit, sent by the client. Its limits are those of single orders.

## Names

`shared/game_group_names.hpp` suggests a name in the way of the group's navy. The words and patterns are in `config/group_names.json` (`player/group_names.json`). No two groups of a side get the same name, and hardly ever the same word while others are left.

**Whose way:** that of most of the units' countries. A side without known countries follows NATO as BLUE and the Soviet Union as RED. Germany, Italy and Japan before 1949, and countries not on the lists, get plain words.

| | Ships | Submarine hunters | Submarines | Aircraft | Mixed |
|---|---|---|---|---|---|
| NATO | TG 61.3, TU 24.1.2, SAG Saber | SAU Kestrel | TU 74.2.1 | Falcon 21 | TG 20.4 |
| Soviet, Russian | KUG Granit | KPUG Almaz | Gruppa Kedr | Berkut 34, Zveno 412 | Otryad Baikal |
| Chinese | Shandong Biandui, Biandui 171 | the same | Kunlun Biandui | Changfeng 23, Biandui 318 | Haiyan Biandui |
| Others | Group Amber | the same | the same | Comet 14 | Group Reef |

**From sources:**

- [Task forces](https://en.wikipedia.org/wiki/Naval_task_force) have two digits, task groups a decimal more and task units another: TF 11, TG 11.2, TU 11.2.1. The first digit is the fleet; ours is random.
- [American call signs](https://en.wikipedia.org/wiki/Military_call_sign) of aircraft are a name with a number of two or three digits.
- KUG (korabelnaya udarnaya gruppa) is a ship strike group, KPUG (korabelnaya poiskovo-udarnaya gruppa) a ship search and strike group against submarines: a [Russian dictionary](https://kartaslov.ru/карта-знаний/Корабельная+ударная+группа), and as "ship strike groups" and "ship search-strike groups" in the [Soviet Navy's combat regulations](https://www.cia.gov/readingroom/node/2062242).
- Russian radio names are a word and a number, such as Agat-01, or for pilots the last three digits of a number: a [forum](https://forum.dcs.world/topic/38611-russian-radio-callsigns), so with care.
- The Chinese press speaks of the [formation of a ship](https://www.globalsecurity.org/wmd/library/news/china/2025/06/china-250610-globaltimes03.htm), such as Liaoning or Shandong. *Biandui* is the word for formation.

**Without a source here:** SAG and SAU (surface action group, search attack unit) are common Western terms that we did not look up. **Our own:** all words except Agat; which word goes with which kind; Gruppa, Otryad (detachment), Dozor (patrol) and Zveno (flight) as names; numbers and words for Chinese groups, of which we found no real system; everything under "Others".

## Along a shipping lane

Right-click a ship > **Course and Speed > Sail the Shipping Lane** gives it a route along the nearest lane within 100 nm, either way, as the Scenario Editor
does ([GR-095](GR-095-sea-lanes-and-ranges.md)). The others of its group sail beside it. In narrow waters use a formation instead and order the guide.

## In a scenario

`"group": 1` on two or more units of a side, and `"group_name": "TG 60.1"` on at least one of them for a name. In the Scenario Editor: **Group** on the page of the unit.

## Limitations

- The computer does not use groups. One attack by several ships is still ordered ship by ship.

Code: `shared/sim/orders.cpp` (`order_group`), `client/v2/GroupOrders.hpp`, `client/v2/LaneMenu.hpp`. Tests: `tests/test_computer.cpp`, `tests/test_group_orders.cpp`.
