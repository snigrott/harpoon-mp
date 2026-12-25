# Database and engine audit against the rules, 2026-12-25

Checked every record against GR-001 to GR-018 and against the fields the engine reads. No existing non-zero number was changed, except the Krivak I SA-N-4 load by owner decision. Edited records carry a `2026-12-25 rules audit` note.

## Values filled

| Value | Source |
|---|---|
| Hit chance (SAM 70%, torpedo 80%), 5 s SAM launch interval, 1 nm torpedo seeker, one guidance channel | GR-017 defaults |
| Aircraft climb rate 7 m/s; radar generation 1-6 | GR-018 default and decade mapping |
| Active-radar seeker range, a quarter of maximum range | GR-015 |
| 4 m flight or attack height for Harpoon and Granit | GR-001 Very Low profile |
| ESM generation `standard`, 1 degree ESM bearing error | GR-011 defaults |
| 1-5 kHz for hull and variable-depth sonars with no listed frequency | GR-018 (LMF when unknown); detection now uses the bands in `game_attributes.sonar` (GR-022) |
| SPS-49(V)5 radar generation 4 | Sister SPS-49(V)4 record |
| SPQ-9 marked 3D | CMO listing |
| Columbia's Type 18 periscope | Existing record; needed by GR-016 |
| 1 s scan interval where none was listed; 1 degree sonar bearing error | Engine defaults made explicit; not source values |

Limits used by GR-018 that the rules do not supply, from public sources:

| Weapon | Limit | Source |
|---|---|---|
| SA-N-6 | 25,000 m | weaponsystems.net |
| SM-1MR Blk VIB | 24,400 m | alternatewars.com (Block VI) |
| SA-N-4 (9M33M3) | 6,096 m | CMO value already in the record |
| SA-N-8 | 3,048 m | Value already in the record |
| USET-80K | 1,000 m deep; 1.51 nm seeker | Values already in the record |
| VTT-1 | 200 m deep | NavWeaps |
| Mk 48 | 800 m deep | Wikipedia (estimate) |
| UMGT-1 | 500 m deep | NavWeaps |
| Mk 46 | 450 m deep | weaponsystems.net |
| SET-65M | 400 m deep | weaponsystems.net (SET-65) |

## Differences from the rules, resolved

| Item | Outcome |
|---|---|
| SA-N-4 hit chance 75% (GR-017 default 70%) | Kept: it is the CMO hit rate. The rule value is only a default |
| Seeker range of SET-65M, AT-2UM and UMGT-1 below the 1 nm default | Kept: published values |
| Guns had `director_required` but nothing checked it | Engine now requires a radiating director, for gunfire and point defence |
| SS-N-14 bearing-only launch allowed | Set to refused (GR-015) |
| Bull Nose frequency label disagreed with its limits | Label corrected; numbers kept |
| Perry, Slava and Krivak I sonars could not hear ships | `surface_search` added to five sets; CMO lists submarine search only |
| SLQ-32, Rum Tub and helicopter ESM scanned every second | 20 s, or 5 s for ALR-66, like comparable CMO sets |
| Krivak I had 2 SA-N-4 | 40 (owner decision) |
| Helicopters had no weapons | SH-60B and SH-2F: 2 Mk 46. Ka-27PL: 1 AT-3. Ka-25: 1 VTT-1. Loads are representative |

## Remaining gaps

- Perry has no 3D radar, so it cannot measure aircraft height.
- Only submarines carry torpedo decoys.
- Granit and P-500 seekers reach 75 nm under the GR-015 quarter-range rule.
- Optical gun directors are not modelled, so they cannot replace a silent radar.

## Engine: places that ignored or overrode the database

No platform, sensor or weapon names or IDs were found in the engine. These general rules did override catalogue values and are fixed:

| Was | Now |
|---|---|
| Guns ignored `target_domains` and `min_range_nm`; automatic guns could fire at a submerged submarine | Both are enforced, and the first gun that can engage is used |
| Anti-ship missiles ignored `min_range_nm` | Refused inside minimum range |
| Torpedoes released by SS-N-14 used a fixed hit chance and target type, and no depth limit | Read from the payload torpedo's record |
| Ammunition counters and weapon slots matched a name cut at 31 characters, so Slava's, Kirov's and Krivak's anti-ship missile count never fell | Matched by catalogue ID |
| Sensors whose source was "Harpoon-MP" got a special flat range | Envelopes come only from the record; a missing one is reported at load |
| Point defence treated every missile as a sea-skimmer | Uses the missile's height (30 m, GR-018) |
| Every missile had a fixed radar size | Optional `radar_signature` |
| Radar generation was guessed from date text | `radar_generation`; the text is a fallback |
| Contact type `subsurface` did not mark a submarine | It does |
| Damage could raise a slow ship's top speed to 8 kt | Never above its own maximum |

Still in the engine by design: rule tables and constants, such as the GR-017 torpedo decoy odds, 25 s chaff duration, 25% chaff effect and the point-defence table.

A core test now fails if any fitted record lacks a value the rules need.
