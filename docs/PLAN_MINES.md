# Mines: plan and to-do list (X4)

**Written:** 2026-12-31, for whoever builds it. **Status:** stages 1 ([GR-113](../rules/GR-113-mines.md)) and 2 ([GR-127](../rules/GR-127-minesweeping.md)) are built and compared with the pages. Stage 3 is not. **Asked for by:** a player who wants a minelaying scenario.
**Rulebook:** Harpoon V chapter 13, pages 13-1 to 13-5 (PDF pages 120 to 124). The PDF is not in the repository: ask Dale. What follows is a summary in our own words; check the numbers against the pages before you use them.

Read [AGENTS.md](../AGENTS.md) first: a branch for each stage, PR into `version-2.7`, merge when all tests pass on your own machine, no force-push.

## Working beside the other session

Another session works on weapons (W17, W18, W21), strikes on land (X1 to X3) and air combat (A21 to A23) at the same time.

- **Reserved for mines:** rule page `GR-113`, branches `mines-1`, `mines-2`, `mines-3`. The other session starts at GR-114.
- **Put nearly everything in new files:** `shared/game_mines.hpp` (rules, without a simulation), `shared/mine_settings.hpp`, `config/mines.json`, `shared/sim/mines.cpp`, `client/v2/MineLayer.*` or similar, `tests/test_mines.cpp`.
- **Both sessions touch these, so keep changes there small and merge `origin/version-2.7` often:** `shared/protocol.hpp`, `shared/sim_core.hpp`, `shared/sim/setup.cpp`, `shared/sim/turn.cpp`, `shared/sim/snapshot.cpp`, `shared/sim/orders.cpp`, `client/v2/MainWindow.cpp`, `CMakeLists.txt`.
- **Network version:** when packets change, use one more than `NETWORK_PROTOCOL_VERSION` in `version-2.7` at the time you merge, not at the time you branch.
- Leave `shared/sim/torpedoes.cpp`, `launch.cpp`, `missiles.cpp`, `damage.cpp` and `air_combat.cpp` to the other session.

## The rules, in short

**A field** is an area with lines of mines. It has a length, a number of lines, a distance between the mines of a line (at least 50 yards for contact mines, 75 for influence mines) and between lines (at least 200 yards, usually 200 to 500). Mines in a line = length / distance + 1. Depth of the field = (lines + 1) x distance between lines. Lines of one field may hold different mines.

**Attacks:** a ship or submarine in the field is attacked once for each stretch of (depth of the field / lines) that it sails. The victim does not learn where the blow came from: it may just as well have been a torpedo.

**Chance of a hit** for one line falls with the distance between its mines. The table on page 13-3 follows closely, with the distance in yards:

| Ship size | Contact mine | Influence mine |
|---|---|---|
| A | 30 / distance | 56 / distance |
| B | 24 / distance | 45 / distance |
| C | 14 / distance | 26 / distance |
| D | 8 / distance | 15 / distance |
| E to G | 5 / distance | 9 / distance |

Changes of the size for the throw:

- A warship counts one size smaller against magnetic mines, since it is degaussed.
- A ship at 15 knots or more counts one size larger against acoustic mines.
- A ship below 5 knots counts one size smaller against pressure mines, except F and G.
- A supertanker (160,000 dwt or more) adds 15% of the value.

**Depth decides who is in danger.** A contact mine has to hang at periscope depth to reach a ship. A bottom influence mine reaches small ships from there, and sizes A to C from shallow depth too. A submarine is attacked by mines at its own depth level. Every type has a greatest depth of water and a greatest depth of its case.

**Damage** is underwater damage with critical hits, like that of a torpedo. Contact mines have to get through a torpedo protection system; bottom mines go off below it. Influence mines vary (optional rule, recommended): of the throws that hit, the best 40% do full damage, the next 30% about 60%, the next 20% about 30%, the rest about 15%. From shallow depth an influence mine does the 30% to a surface ship. A submarine also risks its pressure hull.

**Other mines:** antenna mines; mines that release a homing torpedo when something comes within 500 to 1,000 yards (settle them with the torpedo rules we have); mobile mines that a submarine fires from afar.

**Laying:**

| Layer | Mines in three minutes | Limits |
|---|---|---|
| Minelayer | 20 | Up to 20 knots, better 15; sea state 4 |
| Warship with rails | 16 | The same; half as many in a fight |
| Converted merchant | 12 | The same |
| Other ship | 8 | The same |
| Submarine | As many as it has tubes, which take two turns to load | About 5 knots; sea state 5. Mobile mines at any speed |
| Aircraft | Its load in one run | Scattered: a ship meets half as many attacks as there were aircraft, 100 to 600 yards apart |

Mines are armed in the second three-minute turn after laying, after three at intermediate depth. Mines without a cable to the shore attack friend and foe alike, so a defensive field needs a safe passage (usually 500 yards wide, with a turn).

**Sweeping:** each pass lowers the chance of what is left in the swept lane, never below a quarter. Newer mines take more passes: roughly three to four for the first generation, six to eight for the third.

| Gear | Against | Width | Fastest | Time to stream |
|---|---|---|---|---|
| Wire (Oropesa) | Moored | 500 yards | 15 knots | 60 min |
| Magnetic | Magnetic | 200 yards | 12 knots | 30 min |
| Acoustic | Acoustic | 250 yards | 7 knots | 30 min |
| Helicopter | Either | As the gear | 20 knots | Two passes count as one |

Streaming needs 5 knots or less. Mines with two fuzes need both sweeps at once. The newest, and pressure mines, have to be hunted one by one, one to three hours each and not in a fight.

## Stage 1: playable (branch `mines-1`, about 2 hours)

- [x] **Mine records** in the catalogue: type (contact, magnetic, acoustic, pressure, or several), moored or on the bottom, generation, greatest depth of water and case, damage. Start with four with public sources: a moored contact mine, the Mk 52 or Quickstrike, a Soviet AMD or MDM bottom mine, and one of 1939 to 1945. Mark estimates.
- [x] **`game_mines.hpp`:** the field, the chance of a hit, the size changes, the stretch between attacks, the damage. Tested without a simulation.
- [x] **Fields in the simulation:** each keeps its area, its lines, how many mines are left and who laid it. A unit's way through it is summed up as it moves; each stretch is one throw with `weapon_roll`, so that saved games come out the same (GR-062). A mine that has gone off is gone.
- [x] **Water depth** from the map (`water_depth_m`) decides whether a mine works there.
- [x] **A hit** goes through `apply_hull_damage` with an underwater source. Messages: the victim's side hears of an underwater explosion only; the side that laid the field hears nothing unless it can see or hear it.
- [x] **Fields that are there at the start:** `minefields` for a side in the scenario: a line or a box, type, lines, distance.
- [x] **Laying by order:** ships and submarines with mines aboard (`mines` in the unit's stores). The player draws the line on the map; the unit sails it and lays as it goes, as fast as the table allows. Refused with a reason: too fast, too rough, too deep.
- [x] **Aircraft** drop their load at a point.
- [x] **On the map:** own fields with their outline, shaded, with the type and the number of mines left. The enemy's are not shown. The snapshot already carries small lists of this kind: see `BuoyMark` (GR-110).
- [x] **A ship knows its own side's fields** and routes around them: the computer's units too. Otherwise they sail into their own mines.
- [x] **A scenario:** a submarine or a destroyer has to close a strait by night before a convoy comes through. Use `objectives` (GR-112): `reach` for the convoy, points for ships sunk. Take a strait with 20 to 60 m of water.
- [x] Rule page GR-113, schema of the scenario, player's handbook, tests, HANDOFF.md.

## Stage 2: known fields, sweeping and hunting (branch `mines-2`, about 1.5 hours)

- [x] After a hit, a side marks a suspected area on its map. A player can draw one too, and tell his ships to keep out.
- [x] Safe passages through own fields.
- [x] Sweep gear on ships (record, order to stream and recover, speed limits, width), passes counted by lane, chance lowered.
- [x] Minehunting with sonar: slow, one mine at a time.
- [x] Helicopter sweeping.
- [x] A minesweeper and a minehunter in the catalogue.

## Stage 3: the rest (branch `mines-3`, about 1 hour)

- [x] The computer lays fields when its mission says so, and sends sweepers ahead.
- [x] Fields in the Scenario Editor.
- [x] Mines that release a torpedo, mobile mines, antenna mines.
- [x] Controlled fields that are switched on and off from the shore.

## For Dale to decide

1. Should a side be told at once that it was a mine, or only after a second hit? The rulebook leaves it in the dark; the plan follows that.
2. Do the computer's ships know of enemy fields that nobody has found? The plan says no.
3. Which navies and which years first? The plan starts with American and Soviet mines and one from the Second World War.
