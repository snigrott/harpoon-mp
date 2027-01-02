# Handoff

**The one page for who builds what, and what remains to be done.** For people and Claude sessions that work on this game from different accounts and chats. Chats are not shared, so what the next one needs goes here. It replaces the punch list.

## How to use it

1. **Look first.** Read this page and [AGENTS.md](AGENTS.md). See what is under way on GitHub too: open pull requests, and `git ls-remote --heads origin`.
2. **Claim before you build.** Put your session's name in **Who** and a line in the table below, in a pull request that changes only this page. Merge it at once, then push your branch, even if it is empty, so that others see it.
3. **One item, one session.** If somebody has it, take another or ask the owner. A claim without a branch or a commit for two days is free again.
4. **When you finish,** move the item to **Done** with its rule page and pull request, take your line out of the table below, and add one to **Log**, all in the pull request of the work itself.
5. No passwords, tokens or private details: the repository is public. Rules belong in `rules/`, plans in `docs/`.

**Do not build twice on GitHub.** Every push to an open pull request starts a build of the quick tests.

- Test on your own machine, and push when the work is ready, not after each step.
- A change to this page alone needs no build: put `[skip ci]` in the message of the commit **and** of the merge. Never do that for code, data, or anything that a test reads.
- Merge `origin/version-2.7` into your branch once, just before the merge. Then run **all** tests on your own machine, and merge when they pass. Do not wait for GitHub's check, but look at it afterwards and mend what it finds ([AGENTS.md](AGENTS.md#how-a-change-gets-in)).

## Who is building what

As of December 31, 2026, 11:15 (Phoenix). GitHub shows one account for all sessions, so the names are those of the sessions.

| Session | Has | Branch | State |
|---|---|---|---|
| **ChatGPT — Helicopter sonobuoys** | GR-110 loadout follow-up; shared Ka-27 training/default profile and regression check | `catalogue/active-helicopter-sonobuoys` | Data and sonobuoy test only; no ASW engine changes |
| **ChatGPT — Server startup** | Nothing open | None | SM1–SM8 complete; startup modernization done |
| **ChatGPT — Norway 1940** | N1; period Norwegian naval catalogue, linked records, images and scenario data; IDs 999000579–599 reserved | `catalogue/norway-naval-n1` | First batch in PR #289; remaining six hull profiles pending; no shared engine changes; N2/N3 follow N1 |
| **ChatGPT — Fog of war** | Player event privacy and rejection-information leak (GR-070) | `player-event-privacy` | Reviewing event routing and adding regression coverage; coordinate launch/orders changes with other work |
| **Weapons** (Dale's chat "Version 2.7 fixes") | Nothing at the moment | None open | A4, E1 and E4 are done |
| **Mines** | Nothing at the moment | None open | X4 is done: all three stages |
| **Lunhoa's Claude** | Sounds, see [below](#sounds) | None open | Waits for the recordings |
| **Rulebook** (Dale's chat on the rulebook) | A9, then X5, W26 and W5. D2 core work merged; residual small-craft work coordinated with W5 | None open | A12, A13, W24, W27 and W28 are done |

**Numbers in use:** rule pages up to GR-129. Take GR-130 next, and add a line here before you use a number:

| Rule page | Kept for |
|---|---|
| GR-113 | Mines |
| GR-125 | The computer attacks bases |
| GR-126 | Escorts, patrols and tankers of the computer |
| GR-129 | Special mines, and mines for the computer (X4, stage 3) |

**Catalogue ids:** the mines session takes 999000300 and up; the computer's air war 999000400 to 999000449; everybody else goes on from `next_id` in `database/id_registry.json`. 999000600 and 999000601 are used (S9); 999000579–999000586 allocated by Norway N1 first batch; 999000587–999000599 remain reserved for N1; do not allocate elsewhere until released.

**Files of the two new tasks:** the computer's air war has `shared/doctrine/air.cpp`, `commander.*`, `computer_players.*` and new files of its own. The weapons session has `shared/sim/bombs.cpp`, `strikes.cpp`, `air_combat.cpp`, `comms.cpp` and the jammers and decoys.

**Files that belong to somebody for now:** the split between mines and weapons is in [PLAN_MINES.md](docs/PLAN_MINES.md#working-beside-the-other-session).

## What comes next

The order agreed on December 30, 2026 is done: dogfights, magnetic detectors, sonobuoys, infrared, chapter 7. Left from the [plan for 2.7](docs/PLAN_2.7.md): **A2, A9, A11, A15, A24, A25**. The owner says what is first.

## Norway campaign follow-up (owner direction)

| Item | Work package | State |
|---|---|---|
| N0 | Geographic dispersion, multi-day original scenario, doctrine, secondary units and objectives | Merged in #281 — 76 units, 96h, 57 images; runtime validation pending |
| N1 | Norwegian naval class profiles, sourced data and image coverage | Partial — PR #289 first batch: five hull profiles, three gun records, five credited photos and three scenario units. Remaining six hull profiles (Eidsvold/Norge, Tordenskjold, Olav Tryggvason, Trygg, A/B submarines), linked ratings and images outstanding; IDs 999000587–599 remain reserved |
| N2 | Period WWII sensor catalogue | Queued, after N1 |
| N3 | Period logistics catalogue | Queued, after N2 |
| N4 | ASW engine W4/A5 | Separate engine assignment |
| N5 | WWII aviation W3/A6/A7/A8 | Separate engine assignment |
| N6 | Scenario playtesting and balance, image/license completeness | Platform image coverage completed in N0; scenario balance/runtime after catalogue passes |

Database-only changes are batched for validation; no intermediate builds requested by owner. Do not use unverified or unlicensed historical images. Do not edit other sessions' engine files.

## What remains to be done

Size is a guess: S, M or L. Rule is the section of Harpoon V. An empty **Who** means free: claim it first.

### Aircraft and air combat

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| A24 | Gun pods, as on the Yak-38 |  |  |  |  |
| A25 | What the turning model leaves out: weight of fired weapons, drag of tanks, swing wings, movable nozzles, gearboxes (GR-093, GR-100) |  |  |  |  |
| A2 | Aircraft maneuver and damage ratings | 9.1, 9.2 | M |  | Turning comes from physics (GR-093) |
| A15 | A Chinese carrier with a ski-jump for the J-15 (GR-057), and its anti-ship load |  |  |  |  |
| A9 | Heat seekers that need the tail of the target, for older aircraft; missiles that are at their best in a dogfight. Done: not through solid cloud (GR-090); near the nose (GR-096). | 7.4.2, 9.5 | S | Rulebook, later | Needs an older missile in the catalogue |
| A11 | Guided bombs and missiles from aircraft hit by seeker generation, target size and countermeasures | 9.6.8 | M |  |  |
| A5 | Depth charges from aircraft | 9.7.2 | M |  | Same rules as W4 |
| A6 | Weight of weapons and its effect on range (needs weapon weights); choosing the load before a flight | 4.7.5, 9.1 | L |  | Needs weapon weights in the records |
| A7 | Moving parked aircraft on deck, lifts; seaplanes landing on the water (floatplanes use any ship with room, GR-076) | 4.6.1, 4.6.3–4.6.6 | M |  |  |
| A8 | Stores and fuel aboard ships and at bases that run out |  |  |  |  |
| A26 | Tankers with several hoses, and fuel stores that fighters carry for others (GR-056) | 4.8 | S |  |  |
| A27 | A missile fired into a dogfight may take a friend | 9.5.3 | S |  |  |

### Sensors

Detection, classification and identification change only where they break the game's rules or physics, or for a plain bug.

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| S5 | Recognizing ship classes by radar image | 5.2.3 | S |  |  |
| S6 | Time to stream a towed array | 5.4.2 | S |  |  |
| S7 | Lasers, wake sensors, starshells, searchlights and smoke (low priority) | 5.6, 5.7.3, 5.8.7 | M |  |  |
| S8 | Check calculated radar and sonar ranges of Soviet and Chinese sets against published ones. | 5.2.4, 5.4.6 | L |  | American ship radars are done (GR-020). The rest is blocked: we have only *America's Navy* |
| S10 | Aircraft that find the place of a radar by themselves. No such set is in the catalogue yet. | 5.3.1 | M |  |  |
| S11 | Height limits of airborne radars; over-the-horizon radars. W6 needs the second. | 5.2.5, 5.2.6 | M |  |  |
| S12 | Sighting targets on land, local squalls, smoke from funnels. X1 needs the first. | 5.8.5, 5.8.6.3, 5.8.11 | S |  |  |

### Movement

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| M1 | Belt armor and reinforced bows in collisions (needs ship data) | 3.3.2 | S |  |  |
| M2 | Grounding by draught and sea depth, not only on the coastline | 3.2, 3.4 | M |  | The coastline counts on purpose: the depth map is too coarse near the shore |
| M3 | Routes and weapon paths that go round land |  |  |  |  |

### Weapons and defense

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| W3 | Guns against aircraft by the rulebook, including WWII guns | 8.1.3 | M |  | Automatic fire is only at missiles; fire by order uses an old flat chance |
| W4 | Hedgehog and other ahead-throwing weapons; depth charges from ships | 8.5.3, 8.5.4 | M |  | Russian and Chinese rockets have a simple model of our own |
| W5 | Small craft | 8.3.4 | M | Rulebook, later | No boats of size F or G in the catalogue. With D2 |
| W6 | Ballistic missiles and defense against them | 8.2, 8.4.3 | L |  | Needs such missiles, and S11 to aim them |
| W7 | Defenses that destroy torpedoes; Shkval | 10.4, 10.5 | M |  | Neither is in the catalogue |
| W8 | A submarine that carries the SS-N-21 (the missile has a record, no boat has it) |  |  |  |  |
| W22 | Anti-ship missiles that are corrected in flight or steered over a two-way link (GR-015) | 7.4.5, 7.4.6 | M |  |  |
| W23 | Missiles that loiter, and seekers that change their mode by themselves. Only when a weapon in the catalogue does so. | 7.4.8 | S |  |  |
| W25 | Shoulder-fired missiles, small arms and laser dazzlers against aircraft. | 8.1.2, 8.1.7, 8.1.9 | S | Nobody: on hold | **Deferred** (owner, December 31, 2026) |
| W26 | Artillery, tanks and infantry that fire at ships. | 8.3.5 to 8.3.7 | M | Rulebook, later | **Wanted** (owner, December 31, 2026), for historic landings such as D-Day and Iwo Jima. Those need X5, W5 and A4 too |

### Fire control

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| F5 | The player chooses which sonar contacts to follow when there are too many | 6.4 | S |  | The game keeps the nearest ones (GR-084) |

### Strikes, mines

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| X5 | Naval gunfire support: spotting, barrages and single targets on land. Bases can be shelled already (GR-069). | 11.4 | M | Rulebook, later |  |
| X6 | Ports as targets | 11.7 | M |  |  |

### Electronic warfare

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| E2 | Floating, towed and flying decoys; towed torpedo decoys for Soviet and Chinese ships (no public source found) | 12.4, 12.7 | M |  | Towed decoys against torpedoes are built |
| E3 | Noise jamming against sonar and mobile submarine decoys | 5.4.6.5, 12.5, 12.6.2 | M |  | Decoys against torpedoes are built |

### Damage

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| D1 | Follow-up: dockyard and flight-deck repair modelling | 14.6 | M |  | Campaign repair queue merged in #316; structural/deck repair at sea and ammunition restoration are not implemented |
| D2 | Follow-up: detailed small-craft crew factors (coordinate W5) | 14.1 | M |  | Flotation, signature degradation and delayed sinking merged in #315/#317 |
| D3 | Follow-up: survivor plotting, drift and expanded rescue objectives | 14.8 | L |  | Optional group recovery and abstract scripted special events merged in #319; no physical nuclear model |
| D4 | Follow-up: separate historical radio nets and additional damage-control helpers | 14.4, 14.5 | M |  | Bridge, independent radio casualty and firefighting assistance merged in #315/#320 |
| D5 | Follow-up: player fuze selection and more granular reliability | 14.1.4, 14.7 | S |  | Shared fragments, catalogue airburst, grounding protection and optional breakdowns merged in #315/#321 |

### Computer players and doctrine

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| C3 | Battle lines, shared targets and screens |  |  |  |  |
| C4 | Keep clear of friendly ships, above all a slowed leader in a column |  |  |  |  |
| C5 | Escorts under the computer that choose their own stations. Stations, the Formation Editor and its proposed screens for players are built (GR-089). |  |  |  |  |
| C6 | Manage a diesel submarine's battery and snorkel |  |  |  |  |
| C7 | Close to a range at which ships get a clear shot. In `russia_china.json` they may never fire. |  |  |  |  |
| C8 | Avoid firing near neutrals and giving away a silent ship by gunfire |  |  |  |  |
| C9 | Missions with patrols by turns (players can order them, GR-092), a list of targets given by a player or scenario, start times for missions. The computer chooses bases to attack by itself (GR-125) |  |  |  |  |
| C10 | Paths for missiles that the computer or automatic fire launches (GR-047) |  |  |  |  |
| C11 | Use groups, for example to attack together (GR-098) |  |  |  |  |

### Playing the game

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| P1 | Passwords for sides. Today anyone who reaches the server can join any side. |  |  | Nobody: on hold | **Not yet** (owner, December 30, 2026) |
| P5 | Turn e-mails: try with a real mail provider; include what they need in the Windows installer |  |  |  |  |
| P6 | Delete or limit old saved-game files |  |  |  |  |
| P7 | Decide: NATO names first for weapons too, as for ships and aircraft? |  |  |  |  |

### Interface

Notes in the [plan for 2.7](docs/PLAN_2.7.md).

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| U1 | Try the readable labels, fields and torn-off menus on Linux Mint, a Mac and in the Night theme |  |  |  |  |
| U4 | Ask testers whether the name WRA confuses those who know Command: Modern Operations |  |  |  |  |
| U5 | Themes in a JSON file that players can change, not in code |  |  |  |  |
| U6 | Old words for WRA in a few pages; decide whether torn-off menus are remembered |  |  |  |  |
| U9 | Air patrols in scenarios, and over a sector instead of a point (GR-092) |  |  |  |  |

### Airliners

Notes in the [plan for 2.7](docs/PLAN_2.7.md).

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| V4 | Computer pilots pose as airliners, and the computer sends somebody to look at one that may be false |  |  |  |  |
| V5 | Airways and aircraft that fit the year of the scenario; with T8 |  |  |  |  |
| V6 | One-way airways and closed airspace |  |  |  |  |
| V7 | Airports as units (after X1 and X2) |  |  |  |  |
| V8 | Newer airways than those of 2013, if a free source turns up |  |  |  |  |

### Merchant traffic and hiding

Notes in the [plan for 2.7](docs/PLAN_2.7.md).

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| T5 | Pirate hunt, with a mother ship that poses as a fishing boat. |  |  | Nobody: on hold | **Dropped for now** (owner, December 30, 2026) |
| T6 | An order for a player's own ship to hide in a lane |  |  |  |  |
| T7 | Missing ranges and lanes; renew the closed areas from NGA (GR-095) |  |  |  |  |
| T8 | Lanes that fit the year of the scenario |  |  |  |  |
| T9 | Recorded traffic for waters outside Norway (GR-091) |  |  |  |  |

### Map, units of measure and data

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| G2 | Finish the change to SI units (GR-009) |  |  |  |  |
| G3 | WWII aircraft and air-search radars |  |  |  |  |
| G4 | Replace estimates marked PROVISIONAL when published figures turn up |  |  |  |  |
| G5 | Author and license of 95 pictures in `database/images` |  |  |  |  |
| G6 | A scenario with the Kalibr ships; the 91R anti-submarine missile |  |  |  |  |

### Operation

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| O1 | Measure and log server load: time for each step, queues, network |  |  |  |  |
| O2 | Decide how long saved games stay usable. Today a new protocol number ends them. |  |  |  |  |
| O3 | Guide for running a server: ports, logs, backups |  |  |  |  |
| O4 | Windows: the installer works again; build with Visual Studio too, and decide how often it is checked |  |  |  |  |

### Server modernization (SM1–SM8)

**Owner direction, December 31, 2026.** One authoritative C++ server, one set of server settings in JSON, and one shared way to start it. Four modes: dedicated without a display (terminal or service), dedicated and managed in a window (the administrator need not play), host and play (private single-player too), and join only. The Qt desktop client remains the only game client. This is infrastructure work, not a change to the rules of the game or the network protocol.

**Status:** the owner approved the architecture and, after a review the same day, the decisions below. SM1 is complete (see Done); SM8 is complete (see Done); SM2 is complete (see Done); SM3 is complete (see Done); SM4, SM5, SM6 and SM7 are complete (see Done). The startup modernization is complete. Claim an item under [Who is building what](#who-is-building-what) before the first commit. The items stand in the order to build them; each merges before the next one that needs it starts.

| Item | What is left | Rule | Size | Who | Notes |
|---|---|---|---|---|---|
| SM5 (done) | Stop cleanly on SIGINT, SIGTERM and when the window that started it asks: finish the game file, right exit code. What to do when nobody is left or the game ends, as a setting. Runs in the foreground, for systemd. | | M | | After SM4; `server-lifecycle`. With the guide for running a server (O3). `packaging/windows/play.cpp` starts the server by itself and kills it at the end: it must stop it cleanly. |
| SM6 (done) | Server Manager, a window of the Qt client: open, check, edit and save the settings; start, stop and restart its own server; status, players and logs; says which changes need a restart. | | L | | `server-manager`. The editing part can start after SM2; starting and stopping waits for SM5. |
| SM7 (done) | The same settings and the same way of starting for Host Game, private single-player, resume and Join Game. | | M | | After SM5 and SM6; `server-client-launch`. Reuse `LocalServer` and `start_game.hpp`. |

SM9, a final round of tests, is dropped as an item of its own: each item brings the tests for what it changes, and SM7, the last one, goes through [Done when](#server-done-when).

**Decided by the owner**

1. **Client and server share one file of network settings.** That stays `config/network.json` with `player/network.json`: port, address to listen on, lobby, host, number of players, join address, player name. `server.json` does not repeat any of them, so there is never a second port. The Server Manager edits both files.
2. **What counts, from least to most:** the shipped `config/` files; the player's `player/` files; options on the command line; and, for what it holds itself, a saved game.
3. **A saved game wins.** It has its own scenario with play styles and time limit, seed, turns, speed of time and computer players. Where the settings files say something else, the server uses the saved game and says so in the log; it does not refuse to resume. Options on the command line that contradict a saved game are refused with a reason, as most of them are today.
4. **The build without Qt comes early** (SM8).

**Settings, to agree in SM2:** `config/server.json` with what is shipped, `player/server.json` with what the administrator changed, or the file named by `--config` in its place; the schema in `config/schemas/server.schema.json`. It holds the version, folders to write to, scenario or saved game, computer players, play styles, random hunt, seed, speed of time and time limit, turns and deadlines, console, logs and tracing, and what happens when nobody is left. Use the types that exist for network, turns and settings; no second set of defaults or checks in Qt. Scenarios, doctrine and the numbers of the rules stay in their own files. Relative paths count from the data folder, not from the working folder. Never drop a setting silently or write over a file with a mistake in it. A game started from the client passes its choices as options, as today, and leaves the saved settings of a dedicated server alone.

**How it must start and stop:** one click still starts a private game: the same `sim_server`, on this computer only, with the computer playing the sides that are free. A server that a window started ends cleanly with that window. Dedicated servers live on when clients leave or the manager's window closes. Joining never starts a server. A service needs no display, Qt, terminal or open input. Remote administration and side passwords (P1, on hold) are not part of this. Ordinary clients must not see private settings, full logs or the truth of the server.

**Beside the other sessions**

| Files | Who has them |
|---|---|
| `server/main.cpp` | SM1, SM3, SM4 and SM5, one after the other |
| `CMakeLists.txt` | SM8 is finished; otherwise only the lines for new files |
| `client/v2/StartWindow.*`, `LocalServer.*`, `client/v2/main.cpp`, `shared/start_game.hpp` | SM7. SM6 agrees with it how a server is started and stopped |
| `packaging/windows/play.cpp` | SM5 |
| `client/v2/MainWindow.*` | Free: mines (#256) and weapons (#258) are merged. SM6 and SM7 add only a menu entry |
| `docs/RUNNING.md` | Free: mines (#256) are merged. Each SM item changes its own part |
| `.github/workflows/build.yml`, `old-mac.yml` | They start the server and wait for it. Whoever changes what they rely on changes them too, without extra builds |
| `shared/sim/`, `shared/doctrine/`, `shared/sensors/`, `shared/protocol.hpp` | Not for this work. It takes no rule numbers or catalogue ids either |

Each item gets a branch of its own. Look at this page and the open pull requests again before touching a shared file and before merging.

#### Server: done when

- The settings survive a round trip through the Server Manager and the server without change.
- All four modes work with one server program, and a private game is still one click and closed to others.
- A dedicated server builds without Qt, and starts and stops cleanly without a display.
- Bad or missing settings and paths give a clear message; two servers can run side by side.
- Old saved games resume. The same scenario and orders give the same event log with and without a window. (Another seed is no test: it changes names and contact numbers, not the dice.)
- The handbook and `docs/RUNNING.md` are up to date.

### Left over from finished items

Small. Take one along with other work on the same file.

- **Sonobuoys** (S2, GR-110): ships that receive them, a pattern by one order, a limit on how many an aircraft can listen to.
- **Magnetic detectors** (S1, GR-108): titanium hulls count as steel.
- **Infrared** (S3, GR-109): the sets of the J-11B, J-15 and Su-35S need a source.
- **Damaged aircraft** (A20, GR-107): whether a big one may survive a small missile.
- **Bases** (X1 to X3, GR-117, GR-118): destroyed radars and batteries are not replaced.
- **The computer and bases** (C2, GR-125): anti-radiation missiles against the radar of a base, bombers that fly in low, which base matters most.

## Notes on work that is open

### Mines (X4)

[docs/PLAN_MINES.md](docs/PLAN_MINES.md) has the rules, the three stages and which files are whose. **All three are built** ([GR-113](rules/GR-113-mines.md), [GR-127](rules/GR-127-minesweeping.md), [GR-129](rules/GR-129-special-mines.md)), with `tutorial_4_mines.json`, `tutorial_5_minesweeping.json` and `mines_off_kildin_1989.json`. Their numbers were compared with chapter 13. Nobody has clicked through the menus in a live game yet. Another session is on weapons, strikes and air combat: keep to the file split. The rulebook is not in the repository and must not be added.

The owner's answers to the three questions at the end of the plan. **They replace the plan's defaults** where the two differ:

1. A ship that hits a mine **knows it was a mine** (the plan's stage 1 still says it hears only of an underwater explosion).
2. The computer's ships **do not avoid enemy fields nobody has found**. Once a field is discovered, the side learns of it through the normal data link.
3. Navies' mines, in this order: **US, Soviet/Russian, Chinese, German** (the plan has US, Soviet and one from the Second World War).

### Sounds

- **Navy launch recordings.** The CIWS and missile launch sounds are generated by `tools/make_sounds.py`. Clips picked to replace them: [Tomahawk, USS Barry](https://www.dvidshub.net/video/110283), [Standard, USS Higgins](https://www.dvidshub.net/video/919106), [CIWS, USS Boxer](https://www.dvidshub.net/video/462336), Harpoon, [USS Coronado](https://www.dvidshub.net/video/545390). Downloading needs a free DVIDS sign-in. Add each to `SOURCES.md`.
- **Sounds, live check.** Not yet heard in a live game by the session that added them ([GR-077](rules/GR-077-battle-sounds-and-contact-pictures.md)).
- **CIWS** sounds only when it shoots a missile down: bursts that miss are not sent to the side.

## Rulebook by chapter

Chapters 2 to 7, 9 and 10 were compared with the code section by section. All 14 were gone through again on December 31, 2026, to find rules that no list had: A26, A27, S9 to S12, W22 to W28, X5, X6, D4 and D5. For chapters 8 and 11 to 14 that was a **first look**: which sections are built, not whether the numbers in their tables agree. Compare those before working on them.

| Chapter | Compared | Built | Known gaps |
|---|---|---|---|
| 2–3 Turn, ships and submarines | Yes | Nearly all | M1–M3 |
| 4 Aircraft and missile movement | Yes | Most | A6–A8, A26 |
| 5 Detection | Yes | Most | S5–S8, S10–S12 |
| 6 Combat systems and fire control | Yes | All of it that fits real time: GR-082 to GR-084 | F5 |
| 7 Weapons | Yes | Guidance, arcs, waypoints, pop-up, wakes, reattack and speeds of torpedoes | W22, W23 |
| 8 Surface warfare | First look | Point defense, gunnery, missiles, torpedoes | W3–W6, W25, W26 |
| 9 Air warfare | Yes | Evading missiles, missile reach by speed of the launch, own radar of missiles, torpedoes from aircraft, dogfights, gunners (GR-107) | A2, A5, A9, A11, A27 |
| 10 Submarine warfare | 10.1–10.5 | Torpedo attacks, guided and unguided | W7 |
| 11 Strikes on land targets | First look | Bases with parts, repair and air defenses; missiles, shells and bombs against them (GR-117, GR-118) | X5, X6 |
| 12 Electronic warfare | First look | Jammers and decoys of ships and submarines | E2, E3 |
| 13 Mines | 13.1–13.7 | Fields, laying, hits (GR-113), sweeping and hunting (GR-127), special mines and the computer (GR-129) | – |
| 14 Damage | Engine batch merged | Damage, critical hits, fire, flooding, armor, sinking, campaign repairs and optional abstractions | D1–D5 follow-ups only; see Damage section |

## To be tried by people

- [ ] L1. Rules marked "live acceptance pending" in the [rules index](rules/README.md)
- [ ] L2. A whole game on a Windows PC. GitHub installs the game and starts it there, but nobody has played one through.
- [ ] L3. Damage to armored ships in a full game
- [ ] L4. A game in turns between two people
- [ ] L5. `build_and_run` from update to play on a Mac and on Windows (#206), and sound over VNC with a real Mac (#199)
- [ ] L6. Two players who ask for different speeds of time (#203)

## Open issues on GitHub

| Issue | State | Left to do |
|---|---|---|
| [#5](https://github.com/snigrott/harpoon-mp/issues/5) Missile guidance and seekers | Built (GR-015, GR-047, GR-051, GR-059) | Last check against the issue's list, then the owner's decision to close |
| [#8](https://github.com/snigrott/harpoon-mp/issues/8) ESM detection and bearings | Built (GR-011, GR-020); the mirrored-side test exists | Live check, then the owner's decision to close |
| [#16](https://github.com/snigrott/harpoon-mp/issues/16) Whole-battle tests | Tests and the check in the real client are done | Waits for #5 and #8 |
| [#11](https://github.com/snigrott/harpoon-mp/issues/11) Ordered processing | Umbrella | Close after #5, #8 and #16 |

## Standing rules

1. Harpoon V decides; the newest Jumpstart wins over the older rulebook. CMO, Wikipedia and other public sources fill the gaps. Estimates are marked PROVISIONAL.
2. Rules are generic and driven by data. No special cases for a named ship, weapon or scenario.
3. A side acts only on what it knows. The server never gives away the truth about the enemy.
4. Detection, classification, affiliation, identification, position and fire-control quality stay separate. An unknown contact is UNKNOWN, never NEUTRAL.
5. The same scenario, seed and orders give the same game, live or in turns.
6. Catalogue records describe undamaged equipment. Damage and ammunition belong to the running game.
7. The Qt desktop client is the only client.
8. All work targets `version-2.7`.

**A rule is done when** it cites its source, has tests including limits and bad data, runs in at least one scenario, passes on Linux and Windows, and its rule file names what is missing. An issue is closed only with the owner's word.

## Done

- **D1–D5 damage engine batch (GR-026, GR-027).** Merged PRs #316, #317, #319, #320 and #321, following #315. Equipment repair queue; low-observable hull degradation and small-craft flotation; delayed surface sinking; optional rescue and abstract scripted special events; radio casualties, helm delay and firefighting assistance; shared fragment damage, airburst flag, grounded-hull protection and optional reliability. Both Linux quick checks passed on every PR. These are Harpoon-MP real-time abstractions; the follow-up rows retain unimplemented details.

- **Scenario unit names (GR-111).** USS Napier is selectable for US submarines in the Scenario Editor; names are data-driven by country and type, and existing classes and scenarios are unchanged (PR #309). Regression tests in `test_naming`.

### Server modernization

- **SM7.** Shared launch arguments for host, private, resume and detached dedicated management; join is connection-only. Per-game window launch choices do not overwrite dedicated settings. Private play defaults to loopback and AI, with explicit lobby, debug, time-limit and turns override handling. Exact port/bind is used for local joins. Shutdown waits for EOF, and cancelled journal replay leaves the saved file untouched. Parser and launch regression tests plus a Unix live two-server/stop/resume smoke test are included.

- **SM6.** Local Server Manager in the Qt start window: effective server/network JSON editing, shared validation and changed-key saving, explicit detached start, graceful stop and restart, persisted local control directory, player list and private log tail. Closing the manager does not stop dedicated play. Settings apply at restart; no protocol changes.

- **SM5.** SIGINT/SIGTERM, parent-input EOF, local manager stop requests, empty-server idle policy and game-over policy share a graceful shutdown path; journals are explicitly closed and failed writes return nonzero. Windows direct-play launcher uses EOF rather than immediate termination. Dedicated service guide in RUNNING.md; lifecycle unit test added. Windows build remains owner-triggered.

- **SM4.** Compact periodic status is default; events and interactive dashboard remain selectable, with non-terminal dashboard fallback. Console and diagnostic severity, destination, text/JSON Lines format, status interval, contact and network traces are applied independently; crash reports follow the configured log folder. Game journals remain separate. All six existing start-window readiness/resume/failure lines bypass severity and ANSI styling. Registered console policy test and Linux live smoke tests passed, including real ANSI terminal, redirected output, stderr, JSONL, logging disabled, resume, bad scenario, occupied port and bad save. Windows path/terminal handling updated, not built locally.

- **SM3.** `server/startup.hpp` parses the existing CLI plus `--config`, `--help`, `--version` and `--check-config`; `sim_server` now loads and applies typed settings. CLI launch-source selection overrides the file choice, and saved fields override settings with named log warnings; contradictory CLI options are refused. Configured log and journal directories are honored. Parser tests and Linux live checks passed: help/version, read-only configuration check, malformed override, CLI priority, custom paths, journal creation and resume with saved settings. The emergency crash log remains at the data-root legacy path pending SM4.

- **SM2.** Version 1 server settings contract: `config/server.json`, `config/schemas/server.schema.json`, Qt-free `shared/server_settings.hpp` and [settings inventory](docs/SERVER_CONFIG.md). Strict validation, nested overrides and atomic saving; network file remains separate. Standalone and headless CMake `server_config` tests passed; schema validates shipped defaults. SM3 adopts the loader; SM6 reuses it.

- **SM8.** CMake option `HARPOON_BUILD_CLIENT=OFF` builds the dedicated server (and non-client tests if enabled) without Qt, miniaudio or libwebp; default ON preserves the desktop build. Linux configure, server build, no-display startup/EOF stop and `test_start_game` passed; dynamic linkage has no Qt or media libraries. Work PR: #280 (`server-headless-build`).

- **SM1.** One normalized, absolute game-data root for default scenarios, explicit scenarios, random hunt, saved games, network settings, maps and logs; explicit `--data-root` overrides discovery. CLI paths that exist remain caller-relative; missing relative paths are also tried under the data root. Linux full server build, nine live startup smoke cases and `test_start_game` passed locally. No Qt, protocol, sensor or rule changes; Windows/macOS runtime not tested. Work PR: #267 (`server-paths`). All tests passed again after merging #256, #270, #271 and #272.

### Scenarios and catalogue

- Norway 1940 surface scenario expansion (PR #264): 19 source-backed period ship profiles, 15 gun variants and early Seetakt; 28 units, schema and new formula-field checks passed. Additional carriers, aircraft, submarines and Norwegian vessels remain research work, not claimed. See [catalogue notes](docs/NORWAY_1940_CATALOG.md).

### Aircraft and air combat

- A16. Aircraft turn, slow down and burn fuel by their own wing, thrust, weight and g limit (GR-093). First step to A1.
- A17. Turn and fuel data for every aircraft, propellers and helicopters included (GR-100); what is still estimated is in the [list](docs/AIRCRAFT_DATA_GAPS.md)
- E4. Bearings on radios, jammed radios, and orders that wait for a unit that is cut off (GR-124)
- E1. Aircraft that jam radars and lay chaff, and chaff that distracts missiles (12.1 to 12.3, GR-123)
- A4. Bombs (GR-118), and rockets, cluster bombs, retarded bombs and strafing (GR-122)
- A21 to A23. Climbs and dives in a dogfight, wingmen, and shells left on the unit's page (GR-119)
- A19. Turrets and tail guns: Sunderland, Hudson, Walrus, Ar 196, Tu-22M3 (GR-107)
- A20. A damaged aircraft slows down, turns worse and goes home (GR-107)
- A18. Pilots attack, break and leave at close range (GR-094). Second step to A1.
- A1. Dogfights: guns, and missiles that need the nose (4.1, 9.4; GR-093 to GR-096). From the real positions, turn rates and speeds of the aircraft, not from the circle and the position throw of the rulebook.
- A3. Air-to-air missiles hit by their rating against the target's maneuver rating, with radar, speed, size and countermeasures (GR-090)
- A14. Modern fighters: J-11B, J-15, F/A-18E and Su-35S, with PL-8, PL-12, AIM-9X, AIM-120C, R-73 and R-77-1, and the base Lingshui (GR-090)
- A10. Surprise: nobody sees straight behind him, and who does not know does not evade (9.4.7; GR-096)

### Sensors

- S1. MAD (GR-108)
- S2. Sonobuoys (GR-110)
- S3. Infrared cameras and search-and-track sets of aircraft (GR-109)
- S4. Real land blocks radar, radar warning, radio, sight and seekers (GR-120)
- S9. Infrared scanners and cameras of ships (GR-121)
- A13, W24 and W27. Missiles of ships hit by their rating, combat systems need time, steered missiles can miss (GR-128)

### Weapons and defense

- W1. Friendly ships in the line of fire stop the guns (8.3.3); the danger space of 7.3 is W14 and W15
- W2. Number of targets one director can follow; loss of optical directors (GR-084)
- W9. The 1980s Iowa's Tomahawks and helicopter
- W10. Wires break: 20% at launch, then each three minutes if the submarine goes faster than 10 kt, turns more than 45° or changes depth (7.5.4). (GR-087)
- W11. What a torpedo hears: shallow water and ice, anechoic coating and the target's own noise change its seeker range (7.5.6). (GR-087)
- W12. Two homing torpedoes of a kind close together find each other (7.5.2, 7.5.3); launches keep them apart (GR-087)
- W13. The player chooses the depth of a search; torpedoes dropped into the water search below and above the layer in turn (GR-087)
- W14. A gun salvo that misses can hit a ship near the target (7.3): was in the game already (GR-069)
- W15. No SAM at a low target within 5° of a friendly ship (7.3) (GR-088)
- W16. Active seekers of generation 1 to 3 lock on to land within 5 nm of the target (7.4.4) (GR-088)
- W17. (GR-116) Scout missile of the P-700, which finds targets for the rest of its salvo (7.4.8). The sprint of the YJ-18 is in the game: it really flies faster.
- W18. (GR-115) Anti-radiation missiles and home on jam (7.4.2).
- W19. Sea state 7 stops trainable launchers and ahead-thrown weapons, 9 the fixed and vertical ones (7.6). (GR-088)
- W20. A torpedo that missed can be steered back by its wire, with 40% that the wire breaks (10.2.7)
- W21. Torpedo tubes: what each is loaded with, three minutes to reload one, two at a time in Western and four in Russian boats (GR-114)

### Fire control (chapter 6)

- F1. Crossing bearings between ships needs a near-real-time data link (6.3.3). Today a voice report is enough.
- F2. One gun director serves one target (6.2.2); optical directors are lost with the sensors
- F3. Submarines: how many contacts they can track and how many wire-guided torpedoes they can control (6.4)
- F4. Data links help to find a contact, and alert a sonar operator once (6.3.9)

### Strikes, mines

- X1. Missiles and aircraft against land targets (11.1 to 11.3): GR-117, and bombs GR-118 (#250)
- X2. Runways, radars and other parts of a base as separate targets; repair (11.5)
- X3. Air defenses at bases (GR-117)

### Computer players and doctrine

- X4. Mines, all three stages (GR-113, GR-127, GR-129)
- C1. Escorts, air patrols, tankers, jamming aircraft with a strike, and helicopters that take fuel from ships (GR-126)
- C2, and the strikes of C9. The computer attacks bases with bombs, missiles and guns, by a rule of engagement of its own (GR-125)
- C12. Play styles tied to doctrine: normal (default), sneaky, bold, conservative, with default rules for each side. Set by the scenario, changeable by the host, shown to everybody (GR-104)
- K1. A ship whose missiles do not reach stays with her group (GR-075)
- K2 and K3. After an attack from out of sight: aircraft launched to search, a search that widens (GR-030; [plan](docs/PLAN_2.7.md))

### Playing the game

- P2. Resume a saved game from the start window (GR-063)
- P3. Victory conditions, points and a time limit (GR-112)
- P4. Smaller network pictures: 390 KB becomes about 9 KB (GR-101)

### Interface

- U2. The steps of missile defense are Hold, Tight and Free, as for WRA (GR-029)
- U3. Save only settings that the player changed, so that new defaults reach everybody else
- U7. Open the player's handbook (`docs/gameplay/`) from the Help menu
- U8. Names for groups, suggested by the side's conventions, and fields for them in the Scenario Editor (GR-098)
- U10. Tactical callsigns by side, country and type, and names for missions, from one module (GR-111)

### Airliners

- V1. Airliners in our own scenarios: allowed, none needed now (owner, December 30, 2026). The editor adds them (GR-099)
- V2. Airliners turn away from a fight that they see or are warned about, and land elsewhere if they must (GR-105)
- V3. Right-click an aircraft and ask who it is: civilians give callsign or tail number, military aircraft answer by doctrine and may lie until somebody has fired. The computer asks too (GR-102)
- V9. IFF for aircraft and AIS for ships: neutrals always send, military units by doctrine and state of the conflict, received only within detection (GR-103)

### Merchant traffic and hiding

- T1. The computer looks into ships that do not answer, and is suspicious of those that do not behave like merchants. Carriers send somebody (GR-106)
- T2. Switch for hiding in the Scenario Editor: a rule of engagement now (GR-104)
- T3. "Random hunt" in the start window (GR-097)
- T4. Ask ships who they are by radio, and submarines on the surface (GR-102)

### Map, units of measure and data

- G1. Calculate distances, bearings and movement from latitude and longitude, not on a flat map (GR-007). The map is drawn with a stereographic projection

### Before December 30, by subject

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

## Log

| Date | Who | What |
|---|---|---|
| 2027-01-02 | ChatGPT — Ship sonobuoys and patterns | Released GR-110 ship-based buoy receivers and automated aircraft buoy-pattern deployment for other agents. No implementation was committed; existing manual aircraft buoy deployment is unchanged. The exploratory branch `feature/ship-buoy-receivers-patterns` is available to reuse or replace. Before implementation, define a data-driven ship receiver fit and multi-receiver report semantics; preserve server-authoritative validation and add pattern-order protocol/UI/tests. |
| 2027-01-02 | ChatGPT — Damage rules | D1–D5 engine batch merged (#316, #317, #319, #320, #321); earlier #315 also merged. All quick checks passed after radio casualty accounting fix. Ownership released; follow-up limitations listed under Damage. |
| 2027-01-01 | ChatGPT — Scenario unit names | USS Napier selection (GR-111), PR #309; existing scenarios unchanged. |
| 2026-12-31 | ChatGPT — Norway 1940 | N0 merged in #281: four-day dispersed scenario and 57 credited platform images; N1 research and source list in catalogue notes. All non-build checks passed; CI pending. N0 ownership released. |
| 2026-12-31 | ChatGPT — Server modernization | SM1 complete in PR #267 (`server-paths`); path discovery and log anchoring confined to `server/main.cpp`. Nine live Linux startup checks passed, including hunt and resume. SM8 remains gated on #256 and #259. |
| 2026-12-31 | ChatGPT — Norway 1940 | Expanded PR #264 with sourced period surface catalogue and scenario; IDs 999000500–518 and 999000520–535 used; remaining reservation released on merge. No engine changes. |
| 2026-12-31 | ChatGPT, for the owner | Added the server modernization workstream (SM1–SM9), unclaimed, with dependency gates and file ownership boundaries; no implementation started. |
| 2026-12-31 | Claude, for Lunhoa | Battle sounds and contact pictures (GR-077), with separate CIWS, Standard, Harpoon and Tomahawk sounds, went into 2.6 and are in 2.7. Added this page. |
| 2026-12-31 | Claude, for Lunhoa | Recorded the owner's decisions on mines. |
| 2026-12-31 | Claude, for Dale (rulebook session) | Went through all 14 chapters of the rulebook. Moved the punch list and the table of rule gaps here and deleted `docs/PUNCHLIST_4.5.md`. Added 17 rules that no list had. |
| 2026-12-31 | Claude, for Dale (weapons session) | Bombs and strikes on bases (GR-117, GR-118). |
| 2026-12-31 | Claude, for Dale (weapons session) | Height and wingmen in dogfights, shells on the unit's page (GR-119). |
| 2026-12-31 | Claude, for Dale (rulebook session) | Real land blocks radar, radio and sight (GR-120). |
| 2026-12-31 | Claude, for Dale (weapons session) | Rockets, cluster bombs, retarded bombs and strafing (GR-122). |
| 2026-12-31 | Claude, for Dale (weapons session) | Jamming aircraft, chaff lanes, distraction chaff (GR-123). |
| 2026-12-31 | Claude, for Dale (rulebook session) | Reviewed the server plan and wrote in the owner's decisions: shared network settings, saved games win, order of priority, the build without Qt second, SM9 folded into the others. |
| 2026-12-31 | Claude, for Dale (weapons session) | Radio: bearings, jamming, orders that wait (GR-124). |
| 2026-12-31 | Claude, for Dale (computer's air war) | The computer attacks and shells bases (GR-125). The mask of the rules of engagement is full now: the next new rule needs wider masks. |
| 2026-12-31 | Claude, for Dale (computer's air war) | Escorts, patrols and tankers of the computer (GR-126). Fighters now also meet unknown aircraft and have a look at them. |
| 2026-12-31 | Claude, for Lunhoa (mines session) | Mines, stage 1 (X4, GR-113): six mines, fields in scenarios, laying by ships, submarines and aircraft. The training scenarios moved off Kaohsiung, with three merchants on a shipping lane, and a fourth one for mines. Catalogue ids 999000300 to 999000305. |
| 2026-12-31 | Claude, for Dale (Harpoon sources) | All ship modifiers of the publisher's Damage Point Summary in the formulas, tested against ten published classes (GR-026). No record changed. |
| 2026-12-31 | Claude, for Lunhoa (mines session) | Recorded the owner's decision: merge when all tests pass on your own machine, without waiting for GitHub's check. |
| 2026-12-31 | Claude, for Dale (computer's air war) | Scenario *Strike on Andoya, 1989*. The computer's bombers fly high until they are near, so that short-legged ones get there. All three branches of the task are done. |
| 2026-12-31 | Claude, for Dale (Harpoon sources) | 16 records of ships laid down before 1925 have 15% fewer damage points, as the publisher rates them (GR-026, owner's decision). |
| 2026-12-31 | Claude, for Dale (rulebook session) | Infrared scanners and cameras of ships (S9, GR-121). |
| 2026-12-31 | Claude, for Dale (Harpoon sources) | The Fubuki, Akatsuki and Takao have 15% fewer damage points for their aluminum superstructure, as the publisher rates them (GR-026, owner's decision). |
| 2027-01-01 | Claude, for Dale (Harpoon sources) | Radar maximums for every search radar that has one, and a formula for them from 36 American ship radars. CMO figures for the radars of the A-6E, Tu-22M3, Ka-25 and Ka-27 (GR-020). S14 is new. |
| 2027-01-01 | Claude, for Lunhoa (mines session) | Mines, stage 2 (X4, GR-127): marks for mines met, safe lanes and passages, sweeping by ships and helicopters, hunting. Avenger, Natya and MH-53E and Kaohsiung airport (catalogue ids 999000306 to 999000309), Tutorial 5. |
| 2027-01-01 | Claude, for Dale (Harpoon sources) | A small default scenario, 23 units: on each side two ships with a helicopter, a submarine and a base with five aircraft; three merchants. The old one, 148 units, is `tests/scenarios/norwegian_sea_large.json`, for tests only. |
| 2027-01-01 | Claude, for Dale (Harpoon sources) | Quick tests and GitHub checks for 3 to 5 minutes a merge: tests about a few ships no longer play the large scenario, six long battles carry the label `long` and run at night, the game and the client are checked side by side, a merge does not test again, and release builds run at night or with the label `full-tests`. |
| 2027-01-01 | Claude, for Dale (Harpoon sources) | S14 (GR-020): clutter, jamming and weather shorten the echo; then the radar's own maximum and the horizon cut it off. Large targets keep more range in clutter; in clear conditions nothing changes. No record changed: the game works the echo out from each table. |
| 2027-01-01 | Claude, for Dale (rulebook session) | Air defense of ships by rating and reaction time, and steered missiles that can miss (A13, W24, W27, GR-128). Also a crash when a slow missile came at a ship with no gun to bear. |
| 2027-01-01 | Claude, for Dale (Harpoon sources) | A12 (GR-017): aircraft drop homing torpedoes at no more than half their full speed, and the computer's pilots slow down for it. Protocol 110. |
| 2027-01-01 | Claude, for Dale (Harpoon sources) | W28 (GR-018): submerged boats fire missiles only at 3 to 10 kt, and computer captains slow down for it. Protocol 111. |
| 2027-01-02 | Claude, for Lunhoa (mines session) | Mines, stage 3 (X4, GR-129), and with it all of X4: torpedo, rocket, mobile and antenna mines, controlled fields, `mine_work` in scenarios, the computer sweeps ahead and switches fields, minefields in the Scenario Editor, *Mines off Kildin, 1989*. Ships wait where land leaves no way round mines. Protocol 112. Catalogue ids 999000310 to 999000312. |
| 2027-01-02 | Claude, for Dale (Harpoon sources) | S13 (GR-022): land stops sound, for every sonar and sonobuoy. |

- Norway aviation follow-up (PR #269): IDs 999000536–999000578 allocated; unused 579–599 released on merge. Historical period carrier, land and maritime aircraft, facilities, four submarine classes, mine and free bombs added; depth-charge runtime omitted pending ASW engine work. Sources and limitations in [catalogue notes](docs/NORWAY_1940_CATALOG.md). No shared engine code changed.

- Norway geographic follow-up: 96-hour campaign composite, 76 units, 20 independent missions, German bold and selected British bold/normal. Added credited image assets for all 57 platform profiles in the Norway catalogue, including non-deployed classes; provenance and later variants documented in [image audit](docs/NORWAY_1940_IMAGE_AUDIT.md). N0 merged in PR #281. N1 research started; no new ID allocated until complete records are ready. Schema and reference validation passed; no intermediate C++ build (owner direction), runtime/CI validation pending.
