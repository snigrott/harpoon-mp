# Harpoon Classic theme: what it covers, and what would need game logic

Date: 2026-12-29. Sources: the Harpoon Classic 97 operations manual (chapters 1 to 3) and its online help,
and the screenshots on the game's Steam page and LaunchBox. Screenshots are not kept here.

## The theme changes nothing in the game

**Game > UI Theme > Harpoon Classic** only touches `client/v2/`, `config/map_palette.json` and
`shared/map_palette.hpp`, which neither the server nor `sim_core` includes. It sends no packets of its own: its buttons call
the functions the menus use. Box selection and group orders send the ordinary order once for each unit.

| Harpoon Classic | Here |
|---|---|
| Cyan sea, flat grey land; textured land later | Same; **Map Terrain > Topographic** for relief |
| Strategic map: black land, green box, arrow pad | Strategic window |
| Group map with boxes 1x to 128x | The main map, with those boxes |
| Unit map with boxes 1x to 8x | Unit window; it follows the selection and takes the same clicks and orders |
| Report window with Display and Full Report | Report window; the buttons open Contact Report and Unit Status |
| Command bar: Slow, time, + Fast, Attack, Speed, Course, Formation, Ready Air, Land Air, Sensors | Same order, with a button for each speed of time |
| Blue friends, red enemies | Same, but unknown contacts are brown and neutrals green, because the game keeps *unknown* apart from *hostile* |
| Small ship and aircraft icons | Silhouettes drawn for this game; MIL-STD-2525 can be chosen instead |
| MS Sans Serif | Used where the system has it, otherwise the nearest relative; no font is shipped |
| Officer in staff messages, photographs, logo | Left out: that artwork is not ours |

## What needs game logic

| # | Wanted | Today | Change | Size |
|---|---|---|---|---|
| L1 | Formation editor: keep a place on a bearing from the guide | Follow kept a distance, on whatever side the unit is | **Built** as [GR-089](../rules/GR-089-formations.md), on its own branch: bearing in `CommandPacket`, `TrackState` and `Entity`; steer for that point; new protocol number | Small |
| L2 | Groups the server knows: saved, seen by other players of the side, used by the computer | Group numbers, join, leave and split orders | **Built** ([GR-098](../rules/GR-098-groups.md)); the computer does not use them | Medium |
| L3 | The group goes at the speed of its slowest ship, also after damage | The client limits the order once | **Built** for units with a station ([GR-089](../rules/GR-089-formations.md)), with another guide when it is lost | Small |
| L4 | Screens by role: main body, air defense, anti-submarine, picket | **Form a Screen** in the Formation Editor | **Built** for players ([GR-089](../rules/GR-089-formations.md)); the computer does not use it yet, C5 on the [handoff page](../HANDOFF.md) | Medium, after L1 |
| L5 | Air patrol over a sector of the formation | Aircraft follow, or fly a repeated route | **Built** at a point, not a sector: several aircraft take turns ([GR-092](../rules/GR-092-air-patrols.md)) | Medium, after L1 |
| L6 | One attack order for the group, weapons spread by the staff | Engage works for one ship at a time | Allocation over several shooters and their arrival times | Medium |
| L7 | "We are out of range. Close and attack?" | The order is refused with a reason | An order that closes to range, then fires | Medium |
| L8 | Formations in scenarios | `follow` has units and a distance | **Built**: the file takes a bearing (GR-089), and the scenario editor opens the Formation Editor | Small, after L1 |

## Proposal: Simple and Advanced

**Done:** the setting, the menus, the start window, the unit panel, the attack dialog and the right-click menus. New players start with
Simple, and tutorials always do ([RUNNING.md](RUNNING.md)). Different from the table: submarines keep the mast, the snorkel and the wire
antenna, because nothing in the game raises them or charges the battery by itself. **Open:** range rings and contact detail on the map.

One setting on the start window and in the menus, kept by each client. **Simple hides controls; it never changes a rule**, so both kinds
of player can meet in one game. Whatever is hidden keeps its default or is decided by the doctrine.

| Subject | Harpoon Classic | Simple | Advanced (today) | Needs logic? |
|---|---|---|---|---|
| Who gets orders | Groups | Groups; a click takes all of it | Single units or groups | No (L2 keeps them) |
| Menus | File, Orders, Settings, Reports, Misc, Windows, Help | Game, Orders, Settings, Reports, Help | All nine | No |
| Course | Legs clicked on the map | Draw route, set course | Also orders at each waypoint, repeats, edits | No |
| Speed and depth | Presets: Stop, Creep, Cruise; Periscope | Presets only | Exact values, helm, throttles, press on | No |
| Sensors | Radar and sonar, active or passive, for the group | One EMCON choice for the group | Each set, intermittent, radio, jammers | No |
| Attack | Choose target, allocate, execute | Target, weapon, number | Also weapon paths, seekers, pop-up, torpedo speed | No (L6, L7 later) |
| Rules of engagement | Hardly any | Hold, Tight, Free for the side | Every setting, by unit, mission and side | No |
| Missions, doctrine | Done by the computer for its own side | Hidden; units keep the scenario's | Missions, own doctrines | No |
| Submarines | Depth presets | Presets, crash dive | Battery, snorkel, masts, wire antenna | No |
| Aircraft | Ready, launch, land | Same three | Also Bingo override, tankers, throttles | No |
| Damage control, links, sea state | Hardly shown | Warnings only | All values | No |
| Range rings | Choose by type | Radar and best weapon | All | No |
| Contact detail | Side's color until exact, an area around it | Symbol and area | Bearings, error lines, classification steps | No |
| Tools | None in the game | Editors hidden | Scenario, doctrine and database editors | No |

Suggested order: Simple mode, which is client work only; then L6 and L7.
