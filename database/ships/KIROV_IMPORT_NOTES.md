# Kirov / Project 1144 Orlan Import Notes

Branch: `version-2.4`

## Platform identity and source reconciliation

- CMO DB3000 [platform record 153 — RKR Kirov, Project 1144 Orlan](https://cmo-db.com/en/cmo/ship/153).
- Public ship history [RussiaShips Project 1144/11442](https://russianships.info/eng/warships/project_1144.htm) identifies Kirov as commissioned 30 December 1980. The CMO record's commissioning field displays 1984; the ship record stores the historical date 1980 and records 1984 separately as the CMO configuration/reference year. The equipment fit is specifically record 153.
- CMO characteristics: 252 m length, 28.5 m beam, 9.1 m draft, 24,300 t standard / 28,000 t full displacement, crew 710, CMO DP 2,910.
- Public class sources give approximately 31 knots and two KN-3 nuclear reactors with CONAS steam propulsion.
- This is the original Project 1144 lead-ship fit, not a Project 1144.2 refit and not a modernized Admiral Nakhimov/Pyotr Velikiy fit.

## CMO sensor fit

The sensor IDs below are the IDs linked from the CMO platform record. Repeated installations are represented as quantities in the ship record.

- Fly Screen B (301)
- Tin Man (1067, x4)
- Side Globes [MP-403 Gorzuf] (1108, x4)
- Rum Tub [MP-404] (1111, x4)
- Bell Nip (1161, x2)
- Horse Tail [Polinom] (1286)
- Horse Jaw [Polinom] (4538)
- Eye Bowl [Sprut] (1473, x2)
- Pop Group [MPZ-301] (1474, x2)
- Top Dome [3R41 Volna] (1478, x2)
- Top Steer [Fregat] (1550)
- Top Pair [MR-800 Flag] (1552)
- Palm Frond [MR-212 Nayada] (1581, x3)
- Round House TACAN (3423)
- Kite Screech A [MR-145] sensor group (1536), with Kite Screech A [Radar] (3331) and [TV Camera] (3673) components.
- Bass Tilt [MR-123 Vympal] sensor group (1548, x3), each with [Radar] (3410), [Laser Rangefinder] (3591), and [TV Camera] (3663) components.

## CMO launcher and magazine fit

- PK-2 DL [ZIF-121]: 2 tubes, 140 mm.
- SS-N-19 Shipwreck: capacity 20.
- RBU-1000 [Smerch-3]: one launcher, five salvos, automatic reload.
- RBU-6000 [Smerch-2]: one launcher, six salvos.
- SA-N-4b Gecko [9K33M Osa-2M, ZIF-122] twin rail: two launchers.
- SS-N-14 Silex twin rail: two launchers.
- SA-N-6 Grumble [S-300F Fort, 5R55RM] VLS: eight cells.
- AK-100 100mm/70 single: CMO capacity 175.
- AK-630M 30mm/65 Gatling: five mounts; AK-630M magazine capacity 80.
- 533mm Quint TT: five tubes, ASW fit, SET-65M.
- Magazines: Helicopter Magazine (CMO capacity 10,000; comments specify 24 torpedoes), 533mm Torpedo (10), AK-630M (80).

## Verified weapon associations

- [SS-N-19 Shipwreck [P-700 Granit], weapon 109](https://cmo-db.com/en/cmo/weapon/109): CMO carried/used-by list includes the 1980 Kirov configuration; platform capacity 20. Speeds are owner-supplied; cruise altitude and damage are provisional game estimates (see the record's notes).
- [SS-N-14 Silex [84R, AT-2UM], weapon 411](https://cmo-db.com/en/cmo/weapon/411): CMO carried/used-by list explicitly includes the separately described 1980 Kirov fit. Platform record 153 also lists an SS-N-14 Silex twin-rail launcher, but the public carried/used-by table does not explicitly expose a link to record 153; this is recorded as a model match, not a confirmed platform-record association.
- [SA-N-6a Grumble [5R55RM], weapon 1674](https://cmo-db.com/en/cmo/weapon/1674): CMO carried/used-by list includes Kirov platform record 153.
- [SET-65M Enot-2, weapon 611](https://cmo-db.com/en/cmo/weapon/611): CMO carried/used-by list includes Kirov 1980 through its 533mm Quint TT and magazine.

Exact weapon record IDs are deliberately left unresolved for PK-2 expendables, RBU-1000/RBU-6000 rockets, SA-N-4b missiles, and gun ammunition. Launcher labels alone are not treated as proof of an exact weapon ID.

## References

- CMO DB3000 platform record: https://cmo-db.com/en/cmo/ship/153
- RussiaShips Project 1144/11442: https://russianships.info/eng/warships/project_1144.htm
- U.S. Government naval assessment: https://www.govinfo.gov/content/pkg/GOVPUB-D201-PURL-LPS106117/pdf/GOVPUB-D201-PURL-LPS106117.pdf
