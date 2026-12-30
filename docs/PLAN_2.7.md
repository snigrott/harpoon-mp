# Plan for version 2.7

**Written:** December 30, 2026, on `version-2.6` after #202. **For:** whoever starts work on 2.7, person or agent.

The owner is about to move to release 2.7. The work below **starts there, not on `version-2.6`**. Until he has opened the 2.7 line, `version-2.6` stays the only branch to work on ([AGENTS.md](../AGENTS.md)). Everything else that is open is in the [punch list](PUNCHLIST_4.5.md); tick things off there, and delete this file when all parts are done.

| Part | State |
|---|---|
| 1. Opening the 2.7 line | Waits for the owner's word |
| 2. Turrets and tail guns (A19) | Not started. Nobody has it yet: write your branch here when you take it |
| 3. Interface, left from the readability work (#197): U1 to U7 | Not started. U2, U3 and U4 need the owner's decision first |
| 4. Latitude and longitude for distances and movement (G1) | Not started. Touches much of the game: agree on a moment with whoever else is working |
| 5. Merchant traffic, lanes and hiding (GR-091, GR-095, GR-097): T1 to T9 | Not started. T1 first; T4 and T5 need the owner's decision |
| 6. Answering an attack from out of sight: K1 to K3 | Not started |

## 1. Opening the 2.7 line

**First thing after the branch exists: `.github/workflows/build.yml`.** It checks only pushes and pull requests into `version-2.6`. Until that is changed, a pull request into `version-2.7` is **not tested at all**, and nothing says so.

"2.6" is written into these files:

| File | What |
|---|---|
| `.github/workflows/build.yml` | Name, `branches:` twice, `concurrency.group` |
| `.github/workflows/windows-installer.yml` | Branch that may publish, release `R2.6` (three commands), name of the installer |
| `CMakeLists.txt` | `project(... VERSION 2.6)`: what client and server show |
| `packaging/windows/harpoon-mp.iss` | `AppVersion`, `OutputBaseFilename` |
| `build_and_run.sh`, `build_and_run.ps1` | They refuse every other branch |
| `AGENTS.md`, `CONTRIBUTING.md`, `docs/DEVELOPMENT_WORKFLOW.md`, rule 8 of the punch list | Branch policy; put 2.6 with the historical branches |
| `README.md`, `docs/WINDOWS.md`, `docs/BUILDING.md` | Download links to `R2.6`. **Change them only when an R2.7 release exists**, or the links lead nowhere |
| `docs/BUILDING.md`, `docs/RUNNING.md`, `docs/WINDOWS.md` | Titles and commands |

Find them again with `git grep -nE "version-2\.6|\b2\.6\b|R2\.6"`. In `tests/test_network_state.cpp`, `docs/DATABASE_FORMULAS.md`, `tools/harpoon_estimates.py`, `tools/make_sounds.py` and the rule pages it is something else: leave those.

Also ask the owner:
- whether 2.6 needs a last installer for the testers before the switch: the one in the release is of December 29 (`4452139`, protocol 85) and cannot join a server built from today's code. The text of the release page still describes the first 2.6;
- to merge or move the open pull requests, so that none is left behind on 2.6;
- whether the default branch on GitHub changes (it is `version-2.6` now).

## 2. Turrets and tail guns (A19)

**Why.** Since [GR-096](../rules/GR-096-guns-and-dogfight-missiles.md) and [GR-100](../rules/GR-100-propellers-and-rotors.md) the Ar 196 and the Hudson shoot with their fixed guns. Nothing shoots back from a turret, so big aircraft are too easy to shoot down. In 20 fights each, the attacker starting close behind:

| Attacker and target | Shot down | Attacker lost |
|---|---|---|
| Ar 196 and Sunderland | 19 | 0 |
| Ar 196 and Hudson | 20 | 0 |
| Hudson and Ar 196 | 4 | 16 |
| Ar 196 and Walrus | 0, it turns inside | 0 |

It matters in `scenarios/denmark_strait_1941.json`, and for the Tu-22M3 in `scenarios/default.json`.

### What we know about the guns

From the Wikipedia pages in the records. **Rounds, rates of fire and arcs were not found**: look them up, or mark them `estimated`.

| Aircraft | Guns that can be aimed | Fixed, in the game already |
|---|---|---|
| Sunderland I | Nose turret 2 × .303, tail turret 4 × .303, on the Mk I hand-held guns in hatches at the sides (later marks: a turret with 2 on the back) | None; some had fixed nose guns |
| Hudson | Turret on the back, 2 × .303 | 2 × .303 in the nose |
| Walrus | 2 × .303 Vickers K by hand, one in the nose, one behind the wings | None |
| Ar 196 | 1 × 7.92 mm MG 81Z by hand, to the rear | 2 × 20 mm. Its fixed 7.92 mm gun is left out |
| Tu-22M3 | Tail gun with radar. **Not looked up yet** | None |

The figures used for the fixed .303 Brownings, themselves estimates: 1,150 rounds a minute each, 740 m/s, 11.3 g.

### Suggested way

1. **Data:** a list `turrets` beside `gun` in the record and in `database/schemas/aircraft.schema.json`: name, rounds, rate, muzzle velocity, shell weight, middle of the arc and its width, `estimated`. Make it a list; the Sunderland has several.
2. **State:** `game_dogfight::State` has one gun, its rounds and its aiming time. A turret needs its own rounds, aiming time and next burst. `restock` in `shared/sim/setup.cpp` must fill them up too.
3. **Firing:** `mind_gun` in `shared/sim/air_combat.cpp` does the fixed gun: it aims with the nose and fires only while the pilot attacks. Take out what both share (lead, share of hits, damage, messages) and add a function for turrets. It must run for **every** aircraft with turrets, not only one whose pilot fights: today `handle_aircraft` calls `mind_gun` only `if (fights)`.
4. **Physics that differs from the nose gun:** a shell fired backwards leaves with muzzle velocity **less** the speed of the aircraft, and the target flies towards it. A gunner aims by hand or by motor from a moving mount: give him his own scatter, turning rate and reach in `config/dogfight.json`, not the pilot's 8 thousandths.
5. **Who is fired at:** decide it in `shared/doctrine/`, never in `sim/`. Hostile aircraft in the arc that somebody aboard sees, nearest first. *Weapons, air* on Hold silences the gunners, except perhaps in self-defense: ask the owner.
6. **The attacker's side:** a pilot might choose where to come from, or break off when hit. First see how it plays without.

### Traps

- **What a crew knows, not the truth.** Use `keeps_eyes_on` and `opponents_of`, as the pilot does.
- `behind_his_back` counts only for aircraft with air-to-air missiles (`is_fighter`). So patrol aircraft already see astern, and gunners can too. The Ar 196 also sees astern: it has an observer.
- Use the seeded rolls (`weapon_roll`), with a purpose number of their own, or saved games no longer replay. `mind_gun` uses 60.
- Damage goes into `dogfight.shell_damage` and counts only when it reaches the damage points. An aircraft that is hit flies on as before; that is open too (A2).
- Rifle bullets do little: 0.3 damage points each. Four guns at 1,150 a minute make some 75 bullets a second, so hits still add up. Check that a Sunderland is a hard target, not a fortress.
- `tests/test_dogfight.cpp` has the 1941 fights (`of_1941`). It expects an Ar 196 to shoot down a Sunderland. **That check has to change with this work.**
- Run each fight at the game's step of 0.25 s. At 1 s steps the results differ.
- Balance: what share an attacker should lose is the owner's call. Show him the table above, before and after.

### Done when

Rule page GR-096 (or a new one) says how it works, records and schema have the data with `estimated`, tests cover arc, Hold, running out of rounds and a fight, `python3 tools/sources.py --write` was run, A19 is ticked, and the table above is filled in anew.

## 3. Interface, left from #197

#197 made map labels and entry fields readable, let the Map menu be torn off and gave Hold, Tight and Free the name WRA. Left:

- **U1. Try it on real computers.** Seen only on Ubuntu 24.04 with a plain window manager, not on Linux Mint's own desktop. On a Mac nobody has tried **Map > Open in a Window**; the dashed line does not exist in its menu bar. The Night theme has passed only the contrast test (`tests/test_theme.cpp`).
- **U2. Words for missile defense (owner).** Its steps are Hold, Defensive and Free. Two of them are also WRA steps and mean something else. Other words on screen would end that. The scenario key `self_defense` and its values are in files, so they must still be read ([GR-029](../rules/GR-029-doctrine.md)).
- **U3. Tell a choice from a default (owner).** `StartWindow::save` writes every setting, also those nobody touched. Because a saved setting counts more than a default, a new default reaches only new players: whoever started a game before #197 still has "Players on other computers can join" off. Suggested: write only what the player changed. Files that exist already cannot tell the difference, so they stay as they are.
- **U4. The name WRA (owner, testers).** In Command: Modern Operations it means rounds and ranges, here Hold, Tight and Free. Ask testers who know that game whether it confuses them.
- **U5. Themes as data.** The map colors of a theme are in `config/map_palette.json`, but those of panels, letters and units are in `client/v2/Theme.hpp`. Moved to a JSON file, a player could change a theme or make one. `test_theme` must then check the file.
- **U6. Old words.** A few pages still say "weapons Tight" or "Weapons free" instead of WRA: `git grep -nE "[Ww]eapons (Hold|Tight|[Ff]ree)" docs rules`. The state of torn-off menus is not remembered between sessions; decide whether it should be.
- **U7. The handbook in the game.** `docs/gameplay/` is installed with the game, but nothing opens it: add **Help > Player's Handbook**. The files are Markdown, so show them in a `QTextBrowser` or make HTML of them.

Games are open to other computers by default since #197. That makes **P1, passwords for sides**, in the punch list more urgent.

## 4. Latitude and longitude for distances and movement (G1)

**Asked for by the owner on December 30, 2026:** calculate distances, movement and the like from projected latitude and longitude. The design was adopted on December 17 ([GR-007](../rules/GR-007-geographic-coordinate-model.md)) but never built.

**Why.** A position is `x_nm`, `y_nm` on a flat map around the middle of the scenario. East and west are right only at the latitude of that middle: north of it everything is too long, south of it too short. In `scenarios/default.json` (middle 61.3° N):

| From, to | Real | In the game | Error |
|---|---|---|---|
| Andoya, Severomorsk | 368 nm | 498 nm | +35% |
| Andoya, Olenya | 382 nm | 504 nm | +32% |
| Bergen, Shetland | 194 nm | 188 nm | −3% |

So flights take too long, fuel runs out too early, and ranges and bearings are wrong far from the middle.

**How big.** `x_nm` is on about 400 lines in 67 files, and distances are worked out by hand with `std::hypot` in 50 files (`shared`, `server`, `client`), besides some 30 tests.

### Suggested way

Each step is a pull request of its own that leaves the game playable.

1. **One place for the math, results unchanged.** Functions for distance, bearing, "so far on this course" and closest approach, and all code calls them instead of `std::hypot` and `std::atan2`. They still calculate flat, so repeatable games must come out exactly the same. This is most of the work and little of the risk.
2. **Then calculate on the globe** inside those functions. `namespace globe` in `shared/airways.hpp` has distance, bearing and great circles already; move it to a file of its own.
3. **Positions become latitude and longitude** in `Entity`, routes, contacts, scenarios, saved games and `shared/protocol.hpp`. That needs a new protocol number and ends old saved games.
4. **The map** draws with a projection that does not change any distance: range rings, uncertainty ellipses, routes and the scale.

A **local projection** around the fight itself is right for dogfights, torpedoes, gunnery and position tracking: within some 50 nm it is as good as the globe, faster, and that code can stay as it is. What must go is one projection for the whole map.

### Ask the owner

- GR-007 says: calculate on the globe, use a projection only for drawing and close by. He said "projected": is that what he means? No single projection keeps all distances right.
- Do units hold a compass course (as now) or follow the great circle on long routes?

### Traps

- `heading_deg` stays a compass course. On a great circle it changes under way.
- Longitude jumps at 180°: use `wrapped`. Near the poles nothing may divide by the cosine of the latitude.
- Old scenarios give `x_nm`, `y_nm` or latitude and longitude. Convert the first with the old formula, or units move.
- Several places have the flat formula of their own: `scenario_document.hpp`, `scenario_shipping.hpp`, `air_use.hpp`, `sea_way.hpp`, `sim/skippers.cpp`, `sim/flight.cpp`, `sim/unmanned.cpp`, `sim/setup.cpp`, `doctrine/blend.cpp`. Find them with `git grep -nE "center_lat|nm_per_deg|lon_nm"`.
- **Balance changes:** the Kola bases come much closer to Norway. Play the default scenario before and after.
- Measure the time for each step of a large battle: sines and cosines cost more than `hypot`.

### Done when

The three distances above are right to 1%, the tests that GR-007 lists pass, an aircraft flies the real distance in the right time, old scenarios start with every unit where it was in latitude and longitude, and GR-007, GR-091 and G1 are updated.

## 5. Merchant traffic, lanes and hiding

2.6 has merchants with voyages, lanes and ranges on the map, traffic that keeps to the lanes, and a computer that may hide a ship among it ([GR-091](../rules/GR-091-shipping-traffic.md), [GR-095](../rules/GR-095-sea-lanes-and-ranges.md), [GR-097](../rules/GR-097-hiding-among-merchants.md)). Left:

- **T1. The computer becomes suspicious of a ship that does not behave like a merchant.** Asked for by the owner. Today only players can catch a ship that hides; with this RED catches a player's too. Game logic only, nothing under `client/`.
  - *What counts:* far from any lane without fishing; lying in open water where there is no field; a course that does not fit the voyage, once the contact is identified; a change of course when somebody comes near. No radar and keeping company count already.
  - *Where:* `note` and `interest` in `shared/doctrine/identify.cpp`. The chart is there: `waters_`, `on_globe`, `SeaUse::nearest`.
  - *Traps:* It decides only **whom to look at first**. The contact stays UNKNOWN until it is identified; suspicion alone never permits fire. Use the contact as the side sees it, never the ship itself. Without a chart nothing may change. Fishing boats and supply ships are off the lanes for good reasons, and many places have no lane on the chart: count it as weak evidence. One merchant's radar heard makes a contact unsuspicious for good (`civil_since`); a warship that switches on a navigation radar would get through.
  - *Done when:* `tests/test_lanes.cpp` shows a hidden ship looked at earlier than without it and ordinary merchants not looked at more often, and `test_computer` still passes. More visits to merchants slow RED down in the default scenario, as #187 showed.
- **T2. A switch for hiding in the Scenario Editor.** `hides_in_traffic` can be set only in the file.
- **T3. "Random hunt" in the start window.** `--random-hunt` exists only on the command line of `sim_server`.
- **T4. Hailing (owner).** Ask a contact for its name and voyage. A merchant answers; a warship is silent or lies. Needs a false voyage for ships that hide, and a button.
- **T5. Pirate hunt (owner).** A mother ship that poses as a fishing boat until it closes on a merchant. Only merchants' behavior can be copied today, not a fishing boat's. Needs a scenario in the Gulf of Aden.
- **T6. Player's own ships hide by an order**, as the computer's do. Today **Course and Speed > Sail the Shipping Lane** gives the route, but not the speed or the silent radar, and does not end when a fight begins.
- **T7. Gaps in the chart.** No ranges for the United Kingdom (not free to use), China, Japan and most of Russia; no lanes in the Danish straits; the lanes in the Persian Gulf and the Black Sea are our estimates. NGA's closed areas are a snapshot of December 29, 2026 and mostly short-lived: load them again with `tools/map_import/generate_sea_use.py` when NGA's site works, or leave them out.
- **T8. Lanes of today in old wars.** The chart is that of 2026 whatever the date of the scenario, so neutral ships of 1941 would follow it too. Decide by year, or by a key in the scenario.
- **T9. Traffic outside Norway from recorded data.** `tools/ais/shipping_traffic.py` reads only the Norwegian service. NOAA has data for the United States, 90 to 120 days old.

## 6. Answering an attack from out of sight

Since #207 the computer looks for whoever fired at it and fires back ([GR-030](../rules/GR-030-computer-opponent.md), [GR-075](../rules/GR-075-captains-in-surface-battles.md)). Known limits:

- **K1. A ship whose missiles do not reach.** Petrov's SS-N-14 reaches 22 nm at the usual 85%, the Harpoon she is fired at with much farther. She has to
  close for half an hour under fire. Decide whether she should do that alone, stay with Slava, or screen her.
- **K2. No aircraft in the air.** Then only ships search. `launch_aircraft` in `shared/doctrine/air.cpp` sends aircraft up only against an
  enemy that is on the plot. It should also launch one to search after an attack.
- **K3. Waypoints.** Harpoons sent round by waypoints lead the search the wrong way. That is fair, but a searcher that finds nothing could
  widen its search instead of flying the same line again.

## Worth knowing from the last weeks

- **Air-to-air combat is one module, civil air traffic another, ships in the lanes a third.** AGENTS.md says which files. Do not mix them.
- **Rule numbers collide** when several sessions work at once; it happened three times. Before you take one, look at all branches: `for b in $(git branch -r | grep -v HEAD); do git ls-tree --name-only $b rules/; done | sort -u | tail`. GR-100 was the last one used when this was written.
- **Estimates to replace** when a source turns up: load limits of nearly all aircraft, fuel weight of the Il-38, SH-3H, MQ-8B, Walrus, Ar 196 and Hudson, wing area of the MQ-4C ([list](AIRCRAFT_DATA_GAPS.md)).
- **Data that ages:** closed sea areas in `maps/regional/sea_use.json` are those of December 29, 2026; the airways are of 2013 ([SOURCES.md](../SOURCES.md)).
- The whole test suite takes 6 to 8 minutes; `computer` alone nearly 4, since the default scenario has 36 more merchants.
