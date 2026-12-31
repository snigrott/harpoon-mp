# Plan for version 2.7

**Written:** December 30, 2026, on `version-2.6` after #202. **For:** whoever starts work on 2.7, person or agent.

The owner opened the 2.7 line on December 30, 2026, and all work goes there ([AGENTS.md](../AGENTS.md)). Everything else that is open is in the [punch list](PUNCHLIST_4.5.md); tick things off there, and delete this file when all parts are done.

| Part | State |
|---|---|
| 1. Opening the 2.7 line | Done |
| 2. Turrets and tail guns (A19) | Not started. Nobody has it yet: write your branch here when you take it |
| 3. Interface, left from the readability work (#197): U1 to U7 | U2 and U3 done; U4 waits for the testers |
| 4. Latitude and longitude for distances and movement (G1) | Steps 1 and 2 of 3 done: the game measures and moves on the globe. The map drawing is left |
| 5. Merchant traffic, lanes and hiding (GR-091, GR-095, GR-097): T1 to T9 | T1, T2 and T4 are done. T5 is dropped for now |
| 6. Aircraft, air combat and airliners: A20 to A25, V1 to V9 | V2, V3 and V9 are done. A20 after part 2 |
| 7. The rest of the agreed order: MAD, sonobuoys, infrared, chapters 7 and 9 | Not started |
| 8. Answering an attack from out of sight: K1 to K3 | Not started |
| 9. Loose ends: C10, C11, U8, U9, G5, G6, O4 | Not started. Small, each on its own |
| 10. Play styles and default rules for each side: C12 | Done ([GR-104](../rules/GR-104-play-styles.md)) |

**Order, agreed with the owner on December 30, 2026:** V3 (asking who it is), V9 (IFF), C12 (play styles), then V2, T4 and T1, then G1, then A19 and A20, then S1 to S3. Small things fit in between. **Passwords for sides (P1): not yet**, by his decision.

## 1. Opening the 2.7 line

Done on December 30, 2026, from `version-2.6` at `416ac35`. No pull request was open, and nothing meant for 2.6 was left on another branch.

The first R2.7 installer was published on December 30, 2026 (`958010d`), and the download links lead to it.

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

### The way

Each step is a pull request of its own that leaves the game playable.

1. **One place for the math, results unchanged: done.** `shared/geo.hpp` has distance, bearing, "so far on this course", offsets, how close a way passes, and the change between the map and the globe. `shared/globe.hpp` has the globe. `tests/test_geo.cpp` fails if anybody in `shared` or `server` works out a place by hand.
2. **Positions become latitude and longitude: done.** In `Entity`, routes, contacts, scenarios, saved games and `shared/protocol.hpp`, **and** `geo.hpp` calculates on the globe. These two were separate steps, but functions that get only two places in miles cannot know where on the globe they are. Protocol 94; older saved games no longer load. Where two bearings cross is worked out on the globe as well: north at two ships 100 nm apart differs by several degrees in the far north. A missile fired on a bearing flies straight on, so its heading changes.
3. **The map** draws with a projection that does not change any distance: range rings, uncertainty ellipses, routes and the scale. Suggested: stereographic, which keeps angles and draws range rings as circles, also in the far north.

A **local projection** around the fight itself is right for dogfights, torpedoes, gunnery and position tracking: within some 50 nm it is as good as the globe, faster, and that code can stay as it is. What must go is one projection for the whole map.

### Decided by the owner on December 30, 2026

- **Great circles on a sphere, for everything.** Not Vincenty on the ellipsoid: a sphere is at most about 0.5% off, 2 nm in 400 and less than the thickness of a symbol at tactical distances, and it is faster. What counts is that all of the game uses the same. The tests measure it against Vincenty.
- **Calculate on the globe.** A flat projection only for drawing the map and for fights at close range, as GR-007 says.
- **A unit that is given a course keeps that course.** Routes between two places follow from the math of latitude and longitude, so they become great circles, for ships, aircraft and on land. That is not automatic: a steady course is not a great circle, so a unit on its way to a waypoint must steer for it anew as it goes.

### Traps

- `heading_deg` stays a compass course. On a great circle it changes under way.
- Longitude jumps at 180°: use `wrapped`. Near the poles nothing may divide by the cosine of the latitude.
- Old scenarios give `x_nm`, `y_nm` or latitude and longitude. Convert the first with the old formula, or units move.
- The client draws on a flat map (`chart()`, `flat()` in `client/v2/TacticalPlotWidget.cpp`), and only there. Until step 3 a range ring far north or south of the middle of the map is too narrow from west to east: numbers are right, rings are not. `sea_use.hpp` measures lanes with a formula of its own, on latitude and longitude already.
- To compare two versions, play both with the same seed and compare every position. **Results that change by the last decimal can turn a decision between two equal choices** and look like a mistake: step 1 found one, a ship running with the enemy right astern.
- **Balance changes:** the Kola bases came much closer to Norway (Iowa to Severomorsk 375 nm instead of 508), and so did the carrier groups to the battleships: Kiev fired at Iowa in minute 6. The two groups now start some 75 nm further west, each as far from the other as before, and the fights begin when they did.
- Sines and cosines cost more than `hypot`: the default scenario takes about a quarter more time, and still runs about 100 times as fast as the clock.

### Done when

The three distances above are right to 1%, the tests that GR-007 lists pass, an aircraft flies the real distance in the right time, old scenarios start with every unit where it was in latitude and longitude, and GR-007, GR-091 and G1 are updated.

## 5. Merchant traffic, lanes and hiding

2.6 has merchants with voyages, lanes and ranges on the map, traffic that keeps to the lanes, and a computer that may hide a ship among it ([GR-091](../rules/GR-091-shipping-traffic.md), [GR-095](../rules/GR-095-sea-lanes-and-ranges.md), [GR-097](../rules/GR-097-hiding-among-merchants.md)). Left:

- **T1. The computer becomes suspicious of a ship that does not behave like a merchant.** Done: [GR-106](../rules/GR-106-finding-out-who-it-is.md), with who goes to look, as the owner asked. *Left open:* a ship lying still where there is no field.
- **T2. A switch for hiding in the Scenario Editor.** Done with C12: it is the rule `hide_among_merchants`, for a side, a mission or a unit.
- **T3. "Random hunt" in the start window.** `--random-hunt` exists only on the command line of `sim_server`.
- **T4. Hailing ships and submarines.** Done: [GR-102](../rules/GR-102-asking-who-it-is.md).
- **T5. Pirate hunt.** Dropped for now by the owner on December 30, 2026. The idea: a mother ship that poses as a fishing boat until it closes on a merchant, in the Gulf of Aden.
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
- **V2. Airliners turn away from a fight.** Done: [GR-105](../rules/GR-105-civilians-avoid-fights.md). Merchants could use the same decision; they only report so far.
- **V3. Asking an aircraft who it is.** Done: [GR-102](../rules/GR-102-asking-who-it-is.md). `SideContact::claim` holds what a contact says, for T4 and V9 as well; `Simulation::knows_of_fight` says whether a unit knows that the shooting has started.
- **V4. The computer uses the disguise, and sees through it.** An enemy at an airliner's speed on an airway passes for one, but no computer pilot does so on purpose. And a contact taken for an airliner is only not fired at: nobody is sent to look at it for that reason. The counterpart of GR-097 and T1. `flown_by` in `shared/air_use.hpp` answers the question.
- **V5. Airways of today in old wars.** The chart is that of 2013, as the lanes are those of 2026: decide together with T8. **Add Air Traffic** also puts jets into 1941.
- **V6. One-way airways and closed airspace.** Neither is in the data; flights cross Ukraine, for example.
- **V7. Airports as units,** so that they can be seen and attacked. Needs X1 and X2 first.
- **V8. Newer airways.** No free ones were found after 2013. The owner accepted the GPL of the file on December 30, 2026; if that changes, the game runs without it, but then without airports too, because `AirUse::load` reads both files.
- **V9. IFF and AIS.** Done: [GR-103](../rules/GR-103-transponders.md).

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
  close for half an hour under fire. Decided by the owner on December 30, 2026: she stays with her group instead of closing alone.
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
- **O4. Windows.** The R2.6 installer was built, installed and started on Windows on December 30, 2026 (`353ef21`). Left: Visual Studio, with which the game had stopped compiling until #206 and nobody knew, because Windows is built only by hand. The owner wants Windows taken up in 2.7: build it, then decide how often it is checked, for example every night.

## Worth knowing from the last weeks

- **Air-to-air combat is one module, civil air traffic another, ships in the lanes a third.** AGENTS.md says which files. Do not mix them.
- **Rule numbers collide** when several sessions work at once; it happened three times. Before you take one, look at all branches: `for b in $(git branch -r | grep -v HEAD); do git ls-tree --name-only $b rules/; done | sort -u | tail`. GR-100 was the last one used when this was written.
- **Data that ages:** closed sea areas in `maps/regional/sea_use.json` are those of December 29, 2026; the airways are of 2013 ([SOURCES.md](../SOURCES.md)).
- The whole test suite takes 6 to 8 minutes; `computer` alone nearly 4, since the default scenario has 36 more merchants.

## 10. Play styles for the computer

- **C12. The computer plays in a certain style.** Done: [GR-104](../rules/GR-104-play-styles.md). Normal, Sneaky, Bold and Conservative are sets of rules of engagement in `config/doctrines.json`, for players' units too. The values are our proposal; the owner may still adjust them.
  - *Left open:* changing a style during a game, and choosing missions or courses by style.
