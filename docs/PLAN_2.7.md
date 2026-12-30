# Plan for version 2.7

**Written:** December 30, 2026, on `version-2.6` after #202. **For:** whoever starts work on 2.7, person or agent.

The owner is about to move to release 2.7. The work below **starts there, not on `version-2.6`**. Until he has opened the 2.7 line, `version-2.6` stays the only branch to work on ([AGENTS.md](../AGENTS.md)). Everything else that is open is in the [punch list](PUNCHLIST_4.5.md); tick things off there, and delete this file when all parts are done.

| Part | State |
|---|---|
| 1. Opening the 2.7 line | Waits for the owner's word. On December 30, 2026 he said: only when the sessions now at work are done. Until then everything goes into `version-2.6` |
| 2. Turrets and tail guns (A19) | Not started. Nobody has it yet: write your branch here when you take it |
| 3. Interface, left from the readability work (#197): U1 to U7 | Not started. U2, U3 and U4 need the owner's decision first |
| 4. Latitude and longitude for distances and movement (G1) | Not started. Touches much of the game: agree on a moment with whoever else is working |
| 5. Merchant traffic, lanes and hiding (GR-091, GR-095, GR-097): T1 to T9 | Not started. T1 first; T4 comes after V3; T5 needs the owner's decision |
| 6. Aircraft, air combat and airliners: A20 to A25, V1 to V9 | Not started. A20 after part 2; V1 to V3 and V9 are decided, V2 and V3 can start |
| 7. The rest of the agreed order: MAD, sonobuoys, infrared, chapters 7 and 9 | Not started |
| 8. Answering an attack from out of sight: K1 to K3 | Not started |
| 9. Loose ends: C10, C11, U8, U9, G5, G6, O4 | Not started. Small, each on its own |
| 10. Play styles and default rules for each side: C12 | Not started, decided. A pull request of its own. False answers by the computer (V3, T4) need it |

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

Decided by the owner on December 30, 2026: all open pull requests are merged into 2.6 before the switch, so that none is left behind.

Also ask him:
- whether 2.6 needs a last installer for the testers before the switch: the one in the release is of December 29 (`4452139`, protocol 85) and cannot join a server built from today's code. The text of the release page still describes the first 2.6;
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

### Decided by the owner on December 30, 2026

- **Calculate on the globe.** A flat projection only for drawing the map and for fights at close range, as GR-007 says.
- **A unit that is given a course keeps that course.** Routes between two places follow from the math of latitude and longitude, so they become great circles, for ships, aircraft and on land. That is not automatic: a steady course is not a great circle, so a unit on its way to a waypoint must steer for it anew as it goes.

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
- **T4. Hailing ships and submarines.** The second step of V3, in the same module: read that first. A merchant answers with its name and voyage; a warship by its doctrine, and it may lie as V3 says. Needs a false voyage for ships that hide. A submerged submarine cannot be called: it hears no radio (owner, December 30, 2026).
- **T5. Pirate hunt (owner).** A mother ship that poses as a fishing boat until it closes on a merchant. Only merchants' behavior can be copied today, not a fishing boat's. Needs a scenario in the Gulf of Aden.
- **T6. Player's own ships hide by an order**, as the computer's do. Today **Course and Speed > Sail the Shipping Lane** gives the route, but not the speed or the silent radar, and does not end when a fight begins.
- **T7. Gaps in the chart.** No ranges for the United Kingdom (not free to use), China, Japan and most of Russia; no lanes in the Danish straits; the lanes in the Persian Gulf and the Black Sea are our estimates. NGA's closed areas are a snapshot of December 29, 2026 and mostly short-lived: load them again with `tools/map_import/generate_sea_use.py` when NGA's site works, or leave them out.
- **T8. Lanes of today in old wars.** The chart is that of 2026 whatever the date of the scenario, so neutral ships of 1941 would follow it too. Decide by year, or by a key in the scenario.
- **T9. Traffic outside Norway from recorded data.** `tools/ais/shipping_traffic.py` reads only the Norwegian service. NOAA has data for the United States, 90 to 120 days old.

## 6. Aircraft, air combat and airliners

2.6 has air-to-air missiles, turning by physics, pilots who decide for themselves, guns, surprise, and airliners on real airways ([GR-090](../rules/GR-090-air-to-air-missiles.md), [GR-093](../rules/GR-093-turning-and-energy.md), [GR-094](../rules/GR-094-pilots-at-close-range.md), [GR-096](../rules/GR-096-guns-and-dogfight-missiles.md), [GR-099](../rules/GR-099-airways-and-civil-flights.md), [GR-100](../rules/GR-100-propellers-and-rotors.md)). Nobody has yet tried any of it in play: all six are "live acceptance pending" (L1). What was left out:

### Air combat

- **A20. A damaged aircraft feels it.** One that is hit flies, turns and fights on as before until it is lost. It should slow down, turn worse and go home. Goes with A2 and with the turrets, whose hits otherwise mean nothing until the last one. Damage is in `dogfight.shell_damage`; what missiles do is in `shared/sim/damage.cpp`.
- **A21. Up and down in a dogfight.** Fights are level: nobody dives for speed or climbs to get rid of it, and the aim of a gun ignores a difference in height. `turn_hard` in `shared/sim/flight.cpp` would need the climb in its energy; `game_flight_performance.hpp` has thrust and drag already.
- **A22. Wingmen.** Each pilot decides for himself; two do not split up or cover each other. Decision in `shared/doctrine/dogfight.cpp`, which today sees only the number of friends.
- **A23. Shells left on the unit's page.** Today only in the messages. Needs a field in `TrackState`, so a new protocol number: do it together with another change that needs one.
- **A24. Gun pods.** The Yak-38 carried them; its record leaves them out. Look up type and rounds first. As a loadout: `gun` is one fixed block of the record today.
- **A25. What the turning model leaves out.** Fired weapons do not make an aircraft lighter, drop tanks have no drag, swing wings count as spread, movable nozzles (Su-35S) do nothing, the gearbox of a helicopter does not limit it, and all jets share one drag. **To check first:** no published turn rates were found for anything but the F-14. A source for another fighter would show whether the shared drag holds.

### Airliners

- **V1. Airliners in the scenarios: allowed, none needed now.** Decided by the owner on December 30, 2026. Our own scenarios may include airliners; do not add any for the time being. The Scenario Editor can add them already. Whoever does it later: each contact costs time and distracts, so try some 6 to 10 flights and compare `test_computer`, which takes nearly 4 minutes already.
- **V2. Airliners turn away from a fight.** Decided by the owner on December 30, 2026: yes. Now they fly on through it.
  - *Where:* the decision in `shared/doctrine/`, carried out by `shared/sim/civil_flights.cpp`. Write it for any civilian unit, so that merchants can use it later; aircraft first.
  - *To settle when building:* what a crew can know of a fight (what it sees, or is told by radio; never the world itself), how far it keeps away, and that it goes back to its airway and on to its airport afterwards.
  - *Trap:* off its airway it no longer passes for an airliner (`flies_like_an_airliner`), so ships of the computer on weapons free could fire at the very aircraft that is getting out of the way.
- **V3. Calling an aircraft and asking who it is.** Decided by the owner on December 30, 2026: wanted.
  - *Playing:* right-click a contact and ask it to identify itself.
  - *Who answers what:*

    | Called | Answer |
    |---|---|
    | Civilian aircraft | Its callsign or tail number, whichever fits |
    | Military aircraft | As its doctrine says |
    | A hostile in combat | Hardly ever anything |
    | A submerged submarine | Nothing: it cannot be called |

  - *Lying (owner):* a military unit may give a false answer, but only while there is no fighting: nobody has fired yet between the two sides. After that it tells the truth or is silent. Whether it lies depends on its doctrine and on the play style of the computer (C12).
  - *The computer calls too (owner):* it asks a player's units, by the same rules, and its doctrine decides when. A player's unit answers by its own doctrine, just as the computer's do. What the computer hears is a claim to it as well.

  - *Where (owner):* in a game logic module of its own, not in the aircraft code or the client, because ships, submarines and others will use it too (T4). Aircraft come first. Proposed: the rules in a new `shared/game_hailing.hpp`, whether a unit answers in `shared/doctrine/`, the call and the answer in a new `shared/sim/hailing.cpp`. The client only asks and shows.
  - *Doctrine:* new settings for answering calls (proposed: truthfully, not at all, falsely) and for calling others, looked up unit > mission > side like the others (GR-044), with their defaults in `config/doctrines.json`.
  - *Needed:* a callsign or tail number for aircraft; **Add Air Traffic** gives only names such as "Flight 1234". An order and an answer in the protocol, so a new protocol number.
  - *Traps:* an answer is what somebody **says**. Keep it with the contact as a claim: it is no positive identification and does not change the affiliation. No answer proves nothing either. The client must not be able to tell from the menu or from an error what the contact really is. A call is a transmission: whether others hear it, and how far it reaches, has to be settled ([GR-082](../rules/GR-082-communications.md)).
  - *To settle when building:* what "nobody has fired yet" means for a unit that has not heard of the first shot. GR-097 has the same question for ships that hide, and lets each ship judge by what it knows.
- **V4. The computer uses the disguise, and sees through it.** An enemy at an airliner's speed on an airway passes for one, but no computer pilot does so on purpose. And a contact taken for an airliner is only not fired at: nobody is sent to look at it for that reason. The counterpart of GR-097 and T1. `flown_by` in `shared/air_use.hpp` answers the question.
- **V5. Airways of today in old wars.** The chart is that of 2013, as the lanes are those of 2026: decide together with T8. **Add Air Traffic** also puts jets into 1941.
- **V6. One-way airways and closed airspace.** Neither is in the data; flights cross Ukraine, for example.
- **V7. Airports as units,** so that they can be seen and attacked. Needs X1 and X2 first.
- **V8. Newer airways.** No free ones were found after 2013. The owner accepted the GPL of the file on December 30, 2026; if that changes, the game runs without it, but then without airports too, because `AirUse::load` reads both files.
- **V9. IFF: equipment that answers by itself.** Decided by the owner on December 30, 2026: wanted.
  - *Civilian and neutral units:* it is on from the start and answers always.
  - *Military units:* as their doctrine says, and depending on whether there is fighting.
  - *Both:* only what can be detected answers. The signal has to reach the one who asks, by the rules of detection; nothing is known just because it is so.
  - *Ships:* their counterpart is AIS. We take the decision to include it; ask the owner if that turns out to be a lot of work.
  - *Where:* proposed as a module of its own in `shared/sensors/`, since it has a range, a horizon and a switch like the others; whether a unit has it on belongs to the doctrine. It shares the claim that an answer leaves on a contact with V3.
  - *Traps:* no answer proves nothing: it may be switched off, broken or out of reach. A warship that hides among merchants (GR-097) or poses as an airliner (V4) would be given away by its silence, so settle all of them together. AIS came into use only after 2000, and civil transponders after the Second World War: go by the year of the scenario (T8, V5).

### Figures that are only estimates

They are marked in the records and listed in [AIRCRAFT_DATA_GAPS.md](AIRCRAFT_DATA_GAPS.md). Best worth a search: load limits of nearly all aircraft; fuel weight of the Il-38, SH-3H, MQ-8B, Walrus, Ar 196 and Hudson; wing area of the MQ-4C; how far off the nose the AIM-9M and PL-8B lock on (those of the R-73, R-60M and AIM-9X are from forums only); rounds of the F-14A and F/A-18E; the ratings of the PL-12 and the Type 1493 radar.

## 7. The rest of the agreed order

The owner agreed to this order: dogfights, MAD, sonobuoys, infrared, then what is left. Dogfights are done but for the above. Each of the others has its line in the [punch list](PUNCHLIST_4.5.md).

| Next | What to know |
|---|---|
| S1. MAD | The records of the helicopters and patrol aircraft name it in their notes; nothing uses it. A new module in `shared/sensors/`, like the other four. GR-084 waits for it |
| S2. Sonobuoys | The P-3C, Il-38, SH-60B and others carried them. They are sensors that stay where they are and run out. `sonar` already has what a buoy hears; new are the buoys, their number and the radio link to the aircraft ([GR-082](../rules/GR-082-communications.md)) |
| S3. Infrared | In the catalogue without rules ([GR-021](../rules/GR-021-visual-detection.md)). Clouds and height are there already from the heat seekers |
| W17, W18, W20, W21 | Rest of chapter 7. For W18 the catalogue needs an anti-radiation missile first |
| A2, A4, A9, A11, A12, A13, A15 | Rest of chapter 9. A13 changes every air defense battle: on its own, with a comparison before and after. A9 needs an older heat seeker in the catalogue |
| E4 | Second step of the data links |
| Chapters 8, 11, 12, 13 and 14 | Not compared with the code yet. Compare first, section by section, and show the owner the differences |
| Steps 3 and 4 of [GR-081](../rules/GR-081-decisions.md) | One home for all decisions: the page says what is left |

How we decide when the rulebook and our engine disagree: real physics and the engine win (AGENTS.md).

## 8. Answering an attack from out of sight

Since #207 the computer looks for whoever fired at it and fires back ([GR-030](../rules/GR-030-computer-opponent.md), [GR-075](../rules/GR-075-captains-in-surface-battles.md)). Known limits:

- **K1. A ship whose missiles do not reach.** Petrov's SS-N-14 reaches 22 nm at the usual 85%, the Harpoon she is fired at with much farther. She has to
  close for half an hour under fire. Decide whether she should do that alone, stay with Slava, or screen her.
- **K2. No aircraft in the air.** Then only ships search. `launch_aircraft` in `shared/doctrine/air.cpp` sends aircraft up only against an
  enemy that is on the plot. It should also launch one to search after an attack.
- **K3. Waypoints.** Harpoons sent round by waypoints lead the search the wrong way. That is fair, but a searcher that finds nothing could
  widen its search instead of flying the same line again.

## 9. Loose ends found when 2.6 was checked

Named as open in a merged pull request or a rule page, but on no list until December 30, 2026.

- **C10. Paths for missiles that the computer fires**, and for automatic fire ([GR-047](../rules/GR-047-weapon-paths.md)). Both always shoot straight at the target. Decision in `shared/doctrine/`.
- **C11. The computer uses groups** ([GR-098](../rules/GR-098-groups.md)). An attack by several ships is still ordered ship by ship.
- **U8. Groups:** names, not only numbers, and a field in the Scenario Editor, which today only keeps what the file says.
- **U9. Air patrols** ([GR-092](../rules/GR-092-air-patrols.md)): set them up in a scenario, and a sector to search instead of a point.
- **G5. Credits of 95 pictures** in `database/images`. `CREDITS.csv` says "Not recorded": the owner collected them from public sources. Find author and license, or a picture with a known one. The repository is public.
- **G6. Kalibr ships in a scenario.** The Buyan-M and the Kilo 636.3 are in none, so no play tester meets them. The 91R, the anti-submarine Kalibr, is missing.
- **O4. Windows.** The game had stopped compiling with Visual Studio, and nobody knew until #206, because Windows is built only by hand. The installer uses another compiler and has not been built since. The owner wants Windows taken up in 2.7: build it, then decide how often it is checked, for example every night.

## Worth knowing from the last weeks

- **Air-to-air combat is one module, civil air traffic another, ships in the lanes a third.** AGENTS.md says which files. Do not mix them.
- **Rule numbers collide** when several sessions work at once; it happened three times. Before you take one, look at all branches: `for b in $(git branch -r | grep -v HEAD); do git ls-tree --name-only $b rules/; done | sort -u | tail`. GR-100 was the last one used when this was written.
- **Data that ages:** closed sea areas in `maps/regional/sea_use.json` are those of December 29, 2026; the airways are of 2013 ([SOURCES.md](../SOURCES.md)).
- The whole test suite takes 6 to 8 minutes; `computer` alone nearly 4, since the default scenario has 36 more merchants.

## 10. Play styles for the computer

- **C12. The computer plays in a certain style.** Asked for by the owner on December 30, 2026: a setting for the computer player, tied to doctrine. **Only listed here; nothing is built.** It is a task and a pull request of its own in 2.7.

  | Style (named by the owner) | Proposed effect, to be agreed with him |
  |---|---|
  | **Normal**, the default | Plays as the computer does today, and answers truthfully |
  | **Sneaky** | Gives false answers while nobody has fired (V3), switches IFF off (V9), hides among merchants and on airways (GR-097, V4), keeps its radar silent |
  | **Bold** | Calls contacts early and answers truthfully, goes close to look, presses the attack, withdraws late |
  | **Conservative** | Answers truthfully or not at all, keeps its distance, waits until a contact is identified, withdraws early |

  - *What exists:* `aggressiveness` (Cautious, Normal, Press the attack) counts only in surface battles (GR-075). The doctrines in `config/doctrines.json` are tasks, such as Blockade a port, not characters. Neither says anything about deceiving.
  - *Proposed:* a style is a named set of values for settings that exist or come with V3 and V9, kept as data in `config/`. The code asks for the setting, never for the name of the style. What a scenario, mission or unit sets still counts more (GR-044).
  - *Decided by the owner on December 30, 2026:*
    - **Normal** is the fourth style and the default.
    - **Default doctrine rules for each side** are to be made that fit the style, so that nobody has to set anything up before a first game. This goes for a player's side as well as the computer's.
    - **The scenario sets the style; the player can change it.**
    - **Everybody knows it.** The style of each side is shown when a game is started and to those who join: in the start window and in the lobby (GR-101).
  - *The default rules today:* one set for all sides, `defaults` in `config/doctrines.json`, for whatever a scenario leaves out. All weapons are on Hold there and `aggressiveness` is Cautious, so a side without rules of its own hardly fights by itself. All our scenarios have rules of their own for their sides or units. To agree with the owner: the values for Normal, side by side with today's.
  - *Traps:* the default scenario presses the attack, so "Normal" must not overwrite what a scenario says: compare `test_computer` and the default scenario before and after. `StartWindow::save` keeps settings nobody touched (U3); saved that way, one game's style would override the next scenario's. The start window must still not show the other side's briefing or units (GR-038): the style only. Old scenarios and saved games without a style count as Normal.
  - *To ask the owner:* what a scenario says counts more than a default. `default.json` and `norwegian_sea_shipping.json` put all of BLUE's weapons on Hold, so BLUE's player still has to change that by hand, whatever the style. Should those lines go, so that the style decides? In the tutorials Hold is part of the lesson.
  - *To settle when building:* who may change the style in a game with several players (proposed: the host, before the start), and whether it can change during a game.
  - *Order:* after V3 and V9, which bring the settings. V3 can be built before it: without a style, the computer does not lie.
