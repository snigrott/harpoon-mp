# Harpoon MP game logic and rules reference

This folder records game-design decisions, rationale, data ownership, and implementation status. It is not a reproduction of another game's rulebook or data tables.

## Decision index

| ID | Decision | Status |
|---|---|---|
| [GR-001](GR-001-surface-horizon.md) | Categorical surface visibility horizon | Implemented; live acceptance pending |
| [GR-002](GR-002-aircraft-altitude.md) | Continuous aircraft altitude; discrete rule bands where needed | Implemented through GR-018 and GR-049 |
| [GR-003](GR-003-ship-class-heights.md) | Standard ship class game heights and sensor inheritance | Implemented; live acceptance pending |
| [GR-004](GR-004-sensor-environment.md) | Scenario game weather and terrain screens | Implemented; live acceptance pending |
| [GR-005](GR-005-contact-presentation.md) | Contact symbology, primary solution precedence and uncertainty | Implemented; live visual acceptance pending |
| [GR-006](GR-006-map-palette.md) | Standards hierarchy, selectable geographic palettes and JOG-inspired elevation bands | Implemented; live acceptance pending |
| [GR-007](GR-007-geographic-coordinate-model.md) | WGS 84 geographic coordinates and spherical game Earth | Adopted design; implementation pending |
| [GR-008](GR-008-radar-emcon-control.md) | Commanded radar mode and live emission status | Implemented; live acceptance pending |
| [GR-009](GR-009-measurement-units.md) | SI measurement standard and explicit unit conversion | Adopted; first increment implemented |
| [GR-010](GR-010-multiplayer-state.md) | Multiplayer state and protocol v6 | Implemented |
| [GR-011](GR-011-passive-esm.md) | Passive ESM eligibility, measurements and fusion | Implemented, live checks pending |
| [GR-012](GR-012-independent-radar-observations.md) | Independent radar observations, co-temporal fusion and sensor-specific continuity | Implemented; CI and live acceptance pending |
| [GR-013](GR-013-sonar-detection-and-contact-fusion.md) | Sonar observations, acoustic intercept and fusion | Implemented; live acceptance pending |
| [GR-014](GR-014-general-sensor-contact-workflow.md) | Sensor-to-contact workflow and track filter | Implemented; live acceptance pending |
| [GR-015](GR-015-missile-guidance.md) | Missile launch solution, active-radar seeker search and bearing-only launch | Implemented; live acceptance pending |
| [GR-016](GR-016-visual-detection-and-identification.md) | Visual detection and positive identification | Implemented; live acceptance pending |
| [GR-017](GR-017-sam-torpedo-asw-employment.md) | SAM, torpedo and anti-submarine weapon employment | Implemented; live acceptance pending |
| [GR-018](GR-018-altitude-and-depth.md) | Altitude, depth and vertical motion | Stages 1–3 implemented; live acceptance pending |
| [GR-019](GR-019-starting-loadouts.md) | Starting loadouts | Implemented |
| [GR-020](GR-020-radar-and-esm-detection.md) | Radar clutter, ducting and electronic support | Implemented; live acceptance pending |
| [GR-021](GR-021-visual-detection.md) | Visual detection by size, light and weather | Implemented; live acceptance pending |
| [GR-022](GR-022-sonar-detection.md) | Sonar ranges, propagation and acoustic classification | Implemented; live acceptance pending |
| [GR-023](GR-023-range-rings.md) | Range rings that follow current conditions | Implemented; live acceptance pending |
| [GR-024](GR-024-ship-size-classes.md) | Ship size classes from displacement | Implemented; live acceptance pending |
| [GR-025](GR-025-publisher-corrections.md) | Publisher corrections | Implemented; live acceptance pending |
| [GR-026](GR-026-damage.md) | Damage points and damage effects | Implemented; live acceptance pending |
| [GR-027](GR-027-critical-hits.md) | Critical hits, fire and flooding | Implemented; live acceptance pending |
| [GR-028](GR-028-automatic-classification.md) | Automatic classification of missiles and hostile contacts | Implemented; live acceptance pending |
| [GR-029](GR-029-doctrine.md) | Doctrine and rules of engagement | Implemented; live acceptance pending |
| [GR-030](GR-030-computer-opponent.md) | Computer opponent | Implemented; live acceptance pending |
| [GR-031](GR-031-neutral-nationality.md) | Nationality of neutral shipping | Implemented; live acceptance pending |
| [GR-032](GR-032-estimates.md) | Ratings estimated from public facts | Implemented; live acceptance pending |
| [GR-033](GR-033-ship-handling.md) | Turning, speed changes, rough seas and helm orders | Implemented; live acceptance pending |
| [GR-034](GR-034-time-and-routes.md) | Speed of time and routes | Implemented; live acceptance pending |
| [GR-035](GR-035-submarine-limits-and-collisions.md) | Sea floor, surfaced speed, emergency blow and collisions | Implemented; live acceptance pending |
| [GR-036](GR-036-firing-arcs.md) | Firing arcs | Implemented; live acceptance pending |
| [GR-037](GR-037-diesel-submarines.md) | Diesel submarines: batteries, snorkel, air-independent power, tank times | Implemented; live acceptance pending |
| [GR-038](GR-038-doctrine-and-scenario-tools.md) | Doctrine, scenario loader and scenario editor | Implemented; live acceptance pending |
| [GR-039](GR-039-ramming.md) | Ramming on purpose, and joined ships | Implemented; live acceptance pending |
| [GR-040](GR-040-two-speed-torpedoes.md) | Two-speed torpedoes | Implemented; live acceptance pending |
| [GR-041](GR-041-grounding.md) | Running aground, and keeping clear of land | Implemented; live acceptance pending |
| [GR-042](GR-042-getting-underway.md) | Getting underway from harbour | Implemented; live acceptance pending |
| [GR-043](GR-043-unmanned-vehicles.md) | Unmanned vehicles and their control link | Implemented; live acceptance pending |
| [GR-044](GR-044-missions-and-inheritance.md) | Missions, and rules inherited from side to mission to unit | Implemented; live acceptance pending |
| [GR-045](GR-045-follow-and-computer-command.md) | Following others, and handing a unit to the computer | Implemented; live acceptance pending |
| [GR-046](GR-046-sea-depths.md) | Real sea depths everywhere, for submarines, sonar and the map | Implemented; live acceptance pending |
| [GR-047](GR-047-weapon-paths.md) | Paths and seeker orders for weapons | Implemented; live acceptance pending |
| [GR-048](GR-048-evading-and-withdrawing.md) | Evading torpedoes and missiles, and withdrawing | Implemented; live acceptance pending |
| [GR-049](GR-049-flight-and-fuel.md) | Aircraft speed, turning, fuel and going home | Implemented; live acceptance pending |
| [GR-050](GR-050-air-operations.md) | Aircraft on deck and at bases: making ready, launching, landing | Implemented; live acceptance pending |
| [GR-051](GR-051-missile-turns-and-pop-up.md) | How missiles turn, and pop-up attacks | Implemented; live acceptance pending |
| [GR-052](GR-052-land-bases.md) | Land bases | Implemented; live acceptance pending |
| [GR-053](GR-053-low-flight.md) | Low flight, high ground and hovering | Implemented; live acceptance pending |
| [GR-054](GR-054-missile-reach.md) | How far missiles reach against aircraft | Implemented; live acceptance pending |
| [GR-055](GR-055-refuelling-from-ships.md) | Helicopters refuelling from ships | Implemented; live acceptance pending |
| [GR-056](GR-056-tankers.md) | Refuelling from tanker aircraft | Implemented; live acceptance pending |
| [GR-057](GR-057-carriers.md) | Carriers: catapults, arresting gear and wind over the deck | Implemented; live acceptance pending |
| [GR-058](GR-058-point-defense.md) | Guns against missiles: shots, ammunition and fragments | Implemented; live acceptance pending |
| [GR-059](GR-059-countermeasures.md) | Jammers and decoys against missiles | Implemented; live acceptance pending |
| [GR-061](GR-061-armor-and-flight-decks.md) | Armor, torpedo protection and damage to flight decks | Implemented; live acceptance pending |
| [GR-062](GR-062-repeatable-games.md) | One seed for each game; the same orders give the same game | Implemented |
| [GR-063](GR-063-saved-games.md) | Every game is written to a file and can be resumed | Implemented |
| [GR-064](GR-064-torpedo-attacks.md) | Torpedo hit chances, decoys, wake homing, second attacks | Implemented |
| [GR-065](GR-065-turns-and-deadlines.md) | Play in turns, deadlines, messages for absent players | Implemented |
| [GR-066](GR-066-orders-given.md) | A list of all orders and what became of them | Implemented |
| [GR-067](GR-067-player-names.md) | Names for the people who play | Implemented |
| [GR-068](GR-068-turn-summaries-by-email.md) | Turn summaries by e-mail | Implemented |
| [GR-069](GR-069-surface-gunnery.md) | Surface gunnery | Implemented |
| [GR-070](GR-070-player-log.md) | What the player's log tells | Implemented |
| [GR-071](GR-071-eras-and-wwii-ships.md) | Year and era of each record; ships of the Second World War | Implemented; live acceptance pending |
| [GR-072](GR-072-unguided-torpedoes.md) | Unguided torpedoes, fired in spreads | Implemented; live acceptance pending |
| [GR-073](GR-073-showing-gunfire.md) | Gunfire on the map and in the log | Implemented; live acceptance pending |
| [GR-074](GR-074-torpedo-wakes.md) | Lookouts see the tracks of old torpedoes | Implemented; live acceptance pending |
| [GR-075](GR-075-captains-in-surface-battles.md) | How captains fight with guns and torpedoes | Implemented; live acceptance pending |
| [GR-076](GR-076-floatplanes.md) | Floatplanes, and the aircraft of the Denmark Strait | Implemented; live acceptance pending |
| [GR-089](GR-089-formations.md) | Stations around a guide, and the Formation Editor | Implemented; live acceptance pending |
| [GR-090](GR-090-air-to-air-missiles.md) | Air-to-air missiles: hit chances, warning and defense | Implemented; live acceptance pending |
| [GR-091](GR-091-shipping-traffic.md) | Real shipping traffic from AIS data | Implemented; live acceptance pending |
| [GR-092](GR-092-air-patrols.md) | Air patrols by turns | Implemented; live acceptance pending |
| [GR-093](GR-093-turning-and-energy.md) | How aircraft turn, and what it costs in speed and fuel | Implemented; live acceptance pending |
| [GR-094](GR-094-pilots-at-close-range.md) | What pilots do at close range: attack, break, leave | Implemented; live acceptance pending |
| [GR-095](GR-095-sea-lanes-and-ranges.md) | Shipping lanes and military ranges on the map and in the Scenario Editor | Implemented; live acceptance pending |
| [GR-096](GR-096-guns-and-dogfight-missiles.md) | Guns, dogfight missiles and surprise | Implemented; live acceptance pending |
| [GR-097](GR-097-hiding-among-merchants.md) | Merchants keep to the lanes, fishing boats out of them, and a warship may hide among them; hunts by chance | Implemented; live acceptance pending |
| [GR-098](GR-098-groups.md) | Groups that the server keeps | Implemented; live acceptance pending |
| [GR-099](GR-099-airways-and-civil-flights.md) | Airways, airports and civil flights | Implemented; live acceptance pending |
| [GR-100](GR-100-propellers-and-rotors.md) | How propeller aircraft and helicopters turn and burn fuel | Implemented; live acceptance pending |
| [GR-101](GR-101-network-play.md) | Playing over a network: lobby, chat, who commands which unit | Implemented |
| [GR-102](GR-102-asking-who-it-is.md) | Asking an aircraft or a ship by radio who it is | Implemented; live acceptance pending |
| [GR-103](GR-103-transponders.md) | Transponders: IFF for aircraft, AIS for ships | Implemented; live acceptance pending |
| [GR-104](GR-104-play-styles.md) | Play styles: how a side fights when nobody says otherwise | Implemented; live acceptance pending |
| [GR-105](GR-105-civilians-avoid-fights.md) | Civil flights keep out of a fight | Implemented for airliners; live acceptance pending |
| [GR-106](GR-106-finding-out-who-it-is.md) | A contact that does not answer is looked into; suspicious ships | Implemented; live acceptance pending |
| [GR-107](GR-107-gunners-and-damaged-aircraft.md) | Turrets and tail guns; damaged aircraft | Implemented; live acceptance pending |
| [GR-108](GR-108-magnetic-detectors.md) | Magnetic detectors (MAD) | Implemented; live acceptance pending |
| [GR-109](GR-109-infrared-sensors.md) | Infrared cameras, and search and track | Implemented; live acceptance pending |
| [GR-110](GR-110-sonobuoys.md) | Sonobuoys | Implemented; live acceptance pending |
| [GR-111](GR-111-names-and-callsigns.md) | Names and callsigns | Implemented; live acceptance pending |
| [GR-112](GR-112-victory.md) | Victory, points and the time limit | Implemented; live acceptance pending |
| [GR-113](GR-113-mines.md) | Mines | Implemented, stage 1; live acceptance pending |
| [GR-114](GR-114-torpedo-tubes.md) | Torpedo tubes of submarines | Implemented; live acceptance pending |
| [GR-115](GR-115-anti-radiation-missiles.md) | Anti-radiation missiles, and home on jam | Implemented; live acceptance pending |
| [GR-116](GR-116-salvo-leader.md) | One of a salvo flies ahead | Implemented; live acceptance pending |
| [GR-117](GR-117-strikes-on-bases.md) | Strikes on bases | Implemented; live acceptance pending |
| [GR-118](GR-118-bombs.md) | Bombs | Implemented; live acceptance pending |
| [GR-119](GR-119-height-and-wingmen.md) | Height and wingmen in a dogfight | Implemented; live acceptance pending |
| [GR-120](GR-120-land-that-blocks-radar.md) | Land that blocks radar, radio and sight | Implemented; live acceptance pending |
| [GR-121](GR-121-scanners-and-cameras-of-ships.md) | Infrared scanners and cameras of ships | Implemented; live acceptance pending |
| [GR-122](GR-122-low-attacks.md) | Rockets, cluster bombs, retarded bombs and strafing | Implemented; live acceptance pending |
| [GR-123](GR-123-jamming-and-chaff-lanes.md) | Jamming of radars, chaff lanes and distraction | Implemented; live acceptance pending |
| [GR-124](GR-124-radio-war.md) | Bearings on radios, jammed radios, orders that wait | Implemented; live acceptance pending |
| [GR-125](GR-125-computer-attacks-bases.md) | The computer attacks bases | Implemented; live acceptance pending |
| [GR-126](GR-126-escorts-patrols-tankers.md) | Escorts, patrols and tankers of the computer | Implemented; live acceptance pending |
| [GR-127](GR-127-minesweeping.md) | Known mines, safe lanes, sweeping and hunting | Implemented; live acceptance pending |
| [GR-128](GR-128-air-defense-of-ships.md) | Air defense of ships: chance to hit, reaction time; guided missiles that miss | Implemented; live acceptance pending |
| [GR-129](GR-129-special-mines.md) | Special mines, controlled fields, and mines for the computer | Implemented; live acceptance pending |

The [handoff page](../HANDOFF.md) tracks open work. The [real-time architecture](../docs/REALTIME_PROCESSING_ARCHITECTURE.md) remains the authority for phase order and clock behavior. A rule record should link to the relevant code, tests and issue rather than duplicating the punch list.

## Not needed in real time

Harpoon V 2 and 3 also contain rules for playing on a table: turn phases, plotting orders, impulse movement (3.1.7), hidden submarine plots (3.2.2) and the arrival of units (3.7). The simulation moves and detects everything continuously, so it does not need them.

## Record conventions

- Stable ID, decision date, status, scope, rationale, source/context and alternatives.
- Distinguish original game tuning from source catalog data, and design decisions from completed code.
- Document defaults, ownership, overrides, compatibility, acceptance and limitations.
- Update the record and tests when a gameplay rule changes; retain the old rationale in version history.
