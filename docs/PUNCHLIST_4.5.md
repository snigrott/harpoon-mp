# Harpoon MP — Punch list

**Updated:** December 30, 2026, for `version-2.7`. What comes first: [plan for 2.7](PLAN_2.7.md)
**Authority:** Harpoon V rules and the accepted decisions in the [rules index](../rules/README.md)

This is the project's list of open work. It replaces the gate-by-gate list of December 19, 2026, which had fallen far behind the code; that text is in the Git history of this file. What each rule covers, and its smaller limits, is in its rule file. "Done" means built, tested and merged. Many rules still wait for people to try them in play (L1).

## 1. Next, in the agreed order

1. [x] **Chapter 6** (combat systems and fire control): compared and built (GR-082 to GR-084)
2. [ ] **Chapter 7** (weapons): compared and mostly built (GR-087, GR-088). Left: W17 and W18, after sonobuoys and MAD
3. [ ] **Dogfights and the rest of chapter 9** (A1–A5). Compared; missiles built (GR-090), modern and Chinese fighters added (A14); turning (GR-093) and pilots' decisions (GR-094) built, guns and dogfight missiles (GR-096) too, propellers and helicopters (GR-100); left: A2, A4, A9, A11 to A13, A21 to A25.
4. [x] **Magnetic detection (MAD)** (S1)
5. [x] **Sonobuoys** (S2)
6. [x] **Infrared sensors** (S3)

## 2. Open issues

| Issue | State | Left to do |
|---|---|---|
| [#5](https://github.com/snigrott/harpoon-mp/issues/5) Missile guidance and seekers | Built (GR-015, GR-047, GR-051, GR-059) | Last check against the issue's list, then the owner's decision to close |
| [#8](https://github.com/snigrott/harpoon-mp/issues/8) ESM detection and bearings | Built (GR-011, GR-020); the mirrored-side test exists | Live check, then the owner's decision to close |
| [#16](https://github.com/snigrott/harpoon-mp/issues/16) Whole-battle tests | Tests and the check in the real client are done | Waits for #5 and #8 |
| [#11](https://github.com/snigrott/harpoon-mp/issues/11) Ordered processing | Umbrella | Close after #5, #8 and #16 |

## 3. Rulebook chapters

Chapters 2 to 7, 9 and 10 were compared with the code section by section. All 14 were gone through again on December 31, 2026, to find rules that no list had: A26, A27, S9 to S12, W22 to W28, X5, X6, D4 and D5. For chapters 8 and 11 to 14 that was a **first look**: which sections are built, not whether the numbers in their tables agree. Compare those before working on them.

| Chapter | Compared | Built | Known gaps |
|---|---|---|---|
| 2–3 Turn, ships and submarines | Yes | Nearly all | M1–M3 |
| 4 Aircraft and missile movement | Yes | Most | A6–A8, A26 |
| 5 Detection | Yes | Most | S4–S12 |
| 6 Combat systems and fire control | Yes | All of it that fits real time: GR-082 to GR-084 | Choosing which sonar contacts to follow |
| 7 Weapons | Yes | Guidance, arcs, waypoints, pop-up, wakes, reattack and speeds of torpedoes | W22, W23 |
| 8 Surface warfare | First look | Point defense, gunnery, missiles, torpedoes | W3–W6, W24–W27, A13 |
| 9 Air warfare | Yes | Evading missiles, missile reach by speed of the launch, own radar of missiles, torpedoes from aircraft | A2, A4, A5, A9, A11, A12, A27 |
| 10 Submarine warfare | 10.1–10.5 | Torpedo attacks, guided and unguided | W7, W28 |
| 11 Strikes on land targets | First look | Bases, shelling by guns | X1–X3, X5, X6 |
| 12 Electronic warfare | First look | Jammers and decoys of ships and submarines | E1–E3 |
| 13 Mines | First look | Nothing | X4 |
| 14 Damage | First look | Damage, critical hits, fire, flooding, armor, sinking | D1–D5 |

## 4. Open work by subject

### Aircraft and air combat

- [x] A16. Aircraft turn, slow down and burn fuel by their own wing, thrust, weight and g limit (GR-093). First step to A1.
- [x] A17. Turn and fuel data for every aircraft, propellers and helicopters included (GR-100); what is still estimated is in the [list](AIRCRAFT_DATA_GAPS.md)
- [x] A19. Turrets and tail guns: Sunderland, Hudson, Walrus, Ar 196, Tu-22M3 (GR-107)
- [x] A20. A damaged aircraft slows down, turns worse and goes home (GR-107)
- [ ] A21. Dives and climbs in a dogfight, and height in the aim of guns (GR-094)
- [ ] A22. Wingmen who work together (GR-094)
- [ ] A23. Shells left on the unit's page, not only in the messages (GR-096)
- [ ] A24. Gun pods, as on the Yak-38
- [ ] A25. What the turning model leaves out: weight of fired weapons, drag of tanks, swing wings, movable nozzles, gearboxes (GR-093, GR-100)
- [x] A18. Pilots attack, break and leave at close range (GR-094). Second step to A1.
- [x] A1. Dogfights: guns, and missiles that need the nose (4.1, 9.4; GR-093 to GR-096). From the real positions, turn rates and speeds of the aircraft, not from the circle and the position throw of the rulebook.
- [ ] A2. Aircraft maneuver and damage ratings (9.1, 9.2)
- [x] A3. Air-to-air missiles hit by their rating against the target's maneuver rating, with radar, speed, size and countermeasures (GR-090)
- [x] A14. Modern fighters: J-11B, J-15, F/A-18E and Su-35S, with PL-8, PL-12, AIM-9X, AIM-120C, R-73 and R-77-1, and the base Lingshui (GR-090)
- [ ] A15. A Chinese carrier with a ski-jump for the J-15 (GR-057), and its anti-ship load
- [ ] A9. Heat seekers that need the tail of the target, for older aircraft; missiles that are at their best in a dogfight (7.4.2, 9.5). Done: not through solid cloud (GR-090); near the nose (GR-096).
- [x] A10. Surprise: nobody sees straight behind him, and who does not know does not evade (9.4.7; GR-096)
- [ ] A13. Missiles of ships against aircraft and missiles by the same table (8.1.1). Changes every air defense battle, so on its own.
- [ ] A11. Guided bombs and missiles from aircraft hit by seeker generation, target size and countermeasures (9.6.8)
- [ ] A12. Aircraft drop torpedoes at no more than half their full speed (9.7.1). Today only the height counts.
- [ ] A4. Bombs, rockets, cluster bombs and strafing (9.6). The catalogue has no bombs.
- [ ] A5. Depth charges from aircraft (9.7.2)
- [ ] A6. Weight of weapons and its effect on range (needs weapon weights); choosing the load before a flight
- [ ] A7. Moving parked aircraft on deck, lifts; seaplanes landing on the water (floatplanes use any ship with room, GR-076)
- [ ] A8. Stores and fuel aboard ships and at bases that run out
- [ ] A26. Tankers with several hoses, and fuel stores that fighters carry for others (4.8; GR-056)
- [ ] A27. A missile fired into a dogfight may take a friend (9.5.3)

### Sensors

Detection, classification and identification change only where they break the game's rules or physics, or for a plain bug.

- [x] S1. MAD (GR-108)
- [x] S2. Sonobuoys (GR-110)
- [x] S3. Infrared cameras and search-and-track sets of aircraft (GR-109)
- [ ] S4. Real land that blocks radar. Today only screens drawn in a scenario do.
- [ ] S5. Recognizing ship classes by radar image
- [ ] S6. Time to stream a towed array
- [ ] S7. Lasers, wake sensors, starshells, searchlights and smoke (low priority)
- [ ] S8. Replace calculated radar and sonar ranges with published ones. Needs Annexes J and K, which we do not have.
- [ ] S9. Infrared scanners of ships, which also warn of sea-skimming missiles, and TV cameras (5.5.1, 5.5.4). GR-109 is for aircraft only.
- [ ] S10. Aircraft that find the place of a radar by themselves (5.3.1). No such set is in the catalogue yet.
- [ ] S11. Height limits of airborne radars; over-the-horizon radars (5.2.5, 5.2.6). W6 needs the second.
- [ ] S12. Sighting targets on land, local squalls, smoke from funnels (5.8.5, 5.8.6.3, 5.8.11). X1 needs the first.

### Movement

- [ ] M1. Belt armor and reinforced bows in collisions (needs ship data)
- [ ] M2. Grounding by draught and sea depth, not only on the coastline
- [ ] M3. Routes and weapon paths that go round land

### Weapons and defense

- [x] W1. Friendly ships in the line of fire stop the guns (8.3.3); the danger space of 7.3 is W14 and W15
- [x] W2. Number of targets one director can follow; loss of optical directors (GR-084)
- [ ] W3. Guns against aircraft by the rulebook, including WWII guns
- [ ] W4. Hedgehog and other ahead-throwing weapons; depth charges from ships (8.5.3, 8.5.4)
- [ ] W5. Small craft (8.3.4)
- [ ] W6. Ballistic missiles and defense against them (8.2, 8.4.3)
- [ ] W7. Defenses that destroy torpedoes; Shkval (10.4, 10.5)
- [ ] W8. A submarine that carries the SS-N-21 (the missile has a record, no boat has it)
- [x] W9. The 1980s Iowa's Tomahawks and helicopter
- [x] W10. Wires break: 20% at launch, then each three minutes if the submarine goes faster than 10 kt, turns more than 45° or changes depth (7.5.4). (GR-087)
- [x] W11. What a torpedo hears: shallow water and ice, anechoic coating and the target's own noise change its seeker range (7.5.6). (GR-087)
- [x] W12. Two homing torpedoes of a kind close together find each other (7.5.2, 7.5.3); launches keep them apart (GR-087)
- [x] W13. The player chooses the depth of a search; torpedoes dropped into the water search below and above the layer in turn (GR-087)
- [x] W14. A gun salvo that misses can hit a ship near the target (7.3): was in the game already (GR-069)
- [x] W15. No SAM at a low target within 5° of a friendly ship (7.3) (GR-088)
- [x] W16. Active seekers of generation 1 to 3 lock on to land within 5 nm of the target (7.4.4) (GR-088)
- [x] W17. (GR-116) Scout missile of the P-700, which finds targets for the rest of its salvo (7.4.8). The sprint of the YJ-18 is in the game: it really flies faster.
- [x] W18. (GR-115) Anti-radiation missiles and home on jam (7.4.2).
- [x] W19. Sea state 7 stops trainable launchers and ahead-thrown weapons, 9 the fixed and vertical ones (7.6). (GR-088)
- [x] W20. A torpedo that missed can be steered back by its wire, with 40% that the wire breaks (10.2.7)
- [x] W21. Torpedo tubes: what each is loaded with, three minutes to reload one, two at a time in Western and four in Russian boats (GR-114)
- [ ] W22. Anti-ship missiles that are corrected in flight or steered over a two-way link (7.4.5, 7.4.6; GR-015)
- [ ] W23. Missiles that loiter, and seekers that change their mode by themselves (7.4.8). Only when a weapon in the catalogue does so.
- [ ] W24. Reaction time of the combat system before the first shot at aircraft and missiles (6.1, 8.1.1). Older ships are slower. Together with A13.
- [ ] W25. Shoulder-fired missiles, small arms and laser dazzlers against aircraft (8.1.2, 8.1.7, 8.1.9). **To decide:** wanted at all?
- [ ] W26. Artillery, tanks and infantry that fire at ships (8.3.5 to 8.3.7). **To decide:** wanted at all?
- [ ] W27. Anti-ship missiles guided by infrared, laser or command can miss, and flares work against them (8.4.1). Today they always hit unless shot down (GR-059).
- [ ] W28. Submarines launch missiles only at 3 to 10 kt (10.3). Today only the depth counts.

### Fire control (chapter 6)

- [x] F1. Crossing bearings between ships needs a near-real-time data link (6.3.3). Today a voice report is enough.
- [x] F2. One gun director serves one target (6.2.2); optical directors are lost with the sensors
- [x] F3. Submarines: how many contacts they can track and how many wire-guided torpedoes they can control (6.4)
- [x] F4. Data links help to find a contact, and alert a sonar operator once (6.3.9)

### Strikes, mines

- [ ] X1. Missiles and aircraft against land targets (11.1–11.3). Missiles: done (GR-117)
- [x] X2. Runways, radars and other parts of a base as separate targets; repair (11.5)
- [x] X3. Air defenses at bases (GR-117)
- [ ] X4. Mines: laying, fields, sweeping, damage (chapter 13). Plan and list: [PLAN_MINES.md](PLAN_MINES.md)
- [ ] X5. Naval gunfire support: spotting, barrages and single targets on land (11.4). Bases can be shelled already (GR-069).
- [ ] X6. Ports as targets (11.7)

### Electronic warfare

- [ ] E1. Jamming and chaff from aircraft; long-range chaff (12.1–12.3)
- [ ] E2. Floating, towed and flying decoys (12.4, 12.7); towed torpedo decoys for Soviet and Chinese ships (no public source found)
- [ ] E3. Noise jamming against sonar and mobile submarine decoys (12.5, 12.6.2)

- [ ] E4. Communications, second step: jamming of ship links, bearings on whoever transmits, held orders for a unit that is cut off (GR-082)

### Damage

- [ ] D1. Repairs (14.6)
- [ ] D2. Damage to small craft; more visible damaged ships; time to sink
- [ ] D3. Search and rescue, nuclear effects (optional rules, low priority)
- [ ] D4. Communications knocked out, slow helm after a bridge hit, help from other ships (14.4, 14.5; GR-027)
- [ ] D5. Airburst shells and bombs, beached ships that are harder to destroy, equipment that breaks down (14.1.4, 14.2.4, 14.7; the last is optional)

### Computer players and doctrine

For the doctrine and rules-of-engagement work:

- [ ] C1. Use tankers, refuel helicopters from ships, launch patrols, and give strikes an escort. Strikes and interceptions are built (GR-086).
- [ ] C2. Shell bases
- [ ] C3. Battle lines, shared targets and screens
- [ ] C4. Keep clear of friendly ships, above all a slowed leader in a column
- [ ] C5. Escorts under the computer that choose their own stations. Stations, the Formation Editor and its proposed screens for players are built (GR-089).
- [ ] C6. Manage a diesel submarine's battery and snorkel
- [ ] C7. Close to a range at which ships get a clear shot. In `russia_china.json` they may never fire.
- [ ] C8. Avoid firing near neutrals and giving away a silent ship by gunfire
- [ ] C9. Strikes on a list of targets, missions with patrols by turns (players can order them, GR-092), start times for missions
- [ ] C10. Paths for missiles that the computer or automatic fire launches (GR-047)
- [ ] C11. Use groups, for example to attack together (GR-098)
- [x] C12. Play styles tied to doctrine: normal (default), sneaky, bold, conservative, with default rules for each side. Set by the scenario, changeable by the host, shown to everybody (GR-104)
- [x] K1. A ship whose missiles do not reach stays with her group (GR-075)
- [x] K2 and K3. After an attack from out of sight: aircraft launched to search, a search that widens (GR-030; [plan](PLAN_2.7.md))

### Playing the game

- [ ] P1. Passwords for sides. Today anyone who reaches the server can join any side. **Not yet**, by the owner's decision of December 30, 2026
- [x] P2. Resume a saved game from the start window (GR-063)
- [x] P3. Victory conditions, points and a time limit (GR-112)
- [x] P4. Smaller network pictures: 390 KB becomes about 9 KB (GR-101)
- [ ] P5. Turn e-mails: try with a real mail provider; include what they need in the Windows installer
- [ ] P6. Delete or limit old saved-game files
- [ ] P7. Decide: NATO names first for weapons too, as for ships and aircraft?

### Interface

**For 2.7**, notes in the [plan](PLAN_2.7.md):

- [ ] U1. Try the readable labels, fields and torn-off menus on Linux Mint, a Mac and in the Night theme
- [x] U2. The steps of missile defense are Hold, Tight and Free, as for WRA (GR-029)
- [x] U3. Save only settings that the player changed, so that new defaults reach everybody else
- [ ] U4. Ask testers whether the name WRA confuses those who know Command: Modern Operations
- [ ] U5. Themes in a JSON file that players can change, not in code
- [ ] U6. Old words for WRA in a few pages; decide whether torn-off menus are remembered
- [x] U7. Open the player's handbook (`docs/gameplay/`) from the Help menu
- [x] U8. Names for groups, suggested by the side's conventions, and fields for them in the Scenario Editor (GR-098)
- [x] U10. Tactical callsigns by side, country and type, and names for missions, from one module (GR-111)
- [ ] U9. Air patrols in scenarios, and over a sector instead of a point (GR-092)

### Airliners

**For 2.7**, notes in the [plan](PLAN_2.7.md):

- [x] V1. Airliners in our own scenarios: allowed, none needed now (owner, December 30, 2026). The editor adds them (GR-099)
- [x] V2. Airliners turn away from a fight that they see or are warned about, and land elsewhere if they must (GR-105)
- [x] V3. Right-click an aircraft and ask who it is: civilians give callsign or tail number, military aircraft answer by doctrine and may lie until somebody has fired. The computer asks too (GR-102)
- [ ] V4. Computer pilots pose as airliners, and the computer sends somebody to look at one that may be false
- [ ] V5. Airways and aircraft that fit the year of the scenario; with T8
- [ ] V6. One-way airways and closed airspace
- [ ] V7. Airports as units (after X1 and X2)
- [ ] V8. Newer airways than those of 2013, if a free source turns up
- [x] V9. IFF for aircraft and AIS for ships: neutrals always send, military units by doctrine and state of the conflict, received only within detection (GR-103)

### Merchant traffic and hiding

**For 2.7**, notes in the [plan](PLAN_2.7.md):

- [x] T1. The computer looks into ships that do not answer, and is suspicious of those that do not behave like merchants. Carriers send somebody (GR-106)
- [x] T2. Switch for hiding in the Scenario Editor: a rule of engagement now (GR-104)
- [x] T3. "Random hunt" in the start window (GR-097)
- [x] T4. Ask ships who they are by radio, and submarines on the surface (GR-102)
- [ ] T5. Pirate hunt, with a mother ship that poses as a fishing boat. **Dropped for now** (owner, December 30, 2026)
- [ ] T6. An order for a player's own ship to hide in a lane
- [ ] T7. Missing ranges and lanes; renew the closed areas from NGA (GR-095)
- [ ] T8. Lanes that fit the year of the scenario
- [ ] T9. Recorded traffic for waters outside Norway (GR-091)

### Map, units of measure and data

- [x] G1. Calculate distances, bearings and movement from latitude and longitude, not on a flat map (GR-007). The map is drawn with a stereographic projection
- [ ] G2. Finish the change to SI units (GR-009)
- [ ] G3. WWII aircraft and air-search radars
- [ ] G4. Replace estimates marked PROVISIONAL when published figures turn up
- [ ] G5. Author and license of 95 pictures in `database/images`
- [ ] G6. A scenario with the Kalibr ships; the 91R anti-submarine missile

### Operation

- [ ] O1. Measure and log server load: time for each step, queues, network
- [ ] O2. Decide how long saved games stay usable. Today a new protocol number ends them.
- [ ] O3. Guide for running a server: ports, logs, backups
- [ ] O4. Windows: the installer works again; build with Visual Studio too, and decide how often it is checked

## 5. To be tried by people

- [ ] L1. Rules marked "live acceptance pending" in the [rules index](../rules/README.md)
- [ ] L2. A whole game on a Windows PC. GitHub installs the game and starts it there, but nobody has played one through.
- [ ] L3. Damage to armored ships in a full game
- [ ] L4. A game in turns between two people
- [ ] L5. `build_and_run` from update to play on a Mac and on Windows (#206), and sound over VNC with a real Mac (#199)
- [ ] L6. Two players who ask for different speeds of time (#203)

## 6. Done since the list of December 19

| Subject | Rules or pull requests |
|---|---|
| Ship and submarine movement, collisions, grounding, ramming, batteries, harbors | GR-033, GR-035, GR-037, GR-039, GR-041, GR-042 |
| Damage, critical hits, fire, flooding, armor, flight decks (#20) | GR-026, GR-027, GR-061 |
| Radar, ESM, visual and sonar detection; sea depths | GR-020, GR-021, GR-022, GR-046, #104 |
| Contact classification (#14) and radar silence (#18) | GR-008, GR-014, GR-016, GR-028 |
| Missile guidance, paths, pop-up attacks | GR-015, GR-047, GR-051 |
| Torpedoes (#21) | GR-040, GR-064, GR-072, GR-074 |
| Point defense (#9), jammers and decoys (#6) | GR-058, GR-059 |
| Surface gunnery, gunfire on the map | GR-069, GR-073 |
| Aircraft: flight, fuel, decks, bases, carriers, tankers | GR-049, GR-050, GR-052–GR-057 |
| Unmanned vehicles | GR-043 |
| Doctrine, missions, computer players, captains | GR-029, GR-030, GR-038, GR-044, GR-045, GR-048, GR-075 |
| Repeatable and saved games | GR-062, GR-063 |
| Turns, order list, player names, turn e-mails (#15) | GR-065–GR-068 |
| Shorter player log | GR-070 |
| Second World War ships and scenarios | GR-071 |
| Start window, scenario and database editors, player folder | GR-038, #103, #118, #121 |
| Standard map symbols | #114, #126 |
| Pictures no longer stop in large battles | #122 |
| Windows installer, built and started by GitHub | #95, #121 |

## 7. Standing rules

1. Harpoon V decides; the newest Jumpstart wins over the older rulebook. CMO, Wikipedia and other public sources fill the gaps. Estimates are marked PROVISIONAL.
2. Rules are generic and driven by data. No special cases for a named ship, weapon or scenario.
3. A side acts only on what it knows. The server never gives away the truth about the enemy.
4. Detection, classification, affiliation, identification, position and fire-control quality stay separate. An unknown contact is UNKNOWN, never NEUTRAL.
5. The same scenario, seed and orders give the same game, live or in turns.
6. Catalogue records describe undamaged equipment. Damage and ammunition belong to the running game.
7. The Qt desktop client is the only client.
8. All work targets `version-2.7`.

**A rule is done when** it cites its source, has tests including limits and bad data, runs in at least one scenario, passes on Linux and Windows, and its rule file names what is missing. An issue is closed only with the owner's word.
