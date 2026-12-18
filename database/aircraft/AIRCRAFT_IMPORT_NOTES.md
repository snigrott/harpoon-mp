# Aircraft import notes

## Model rules

- Aircraft are catalogue entities in `database/aircraft/`, with their own `aircraft_id`.
- Ship profiles list embarked aircraft in the top-level `aircraft` array. The aircraft count is distinct from hangar capacity, deck spots, and the ability to accept visiting aircraft.
- Use a verified CMO DB3000 aircraft ID when the exact record is known. Otherwise allocate from the reserved Harpoon-MP range `999000000-999999999` and register it in `database/id_registry.json`.
- Do not treat a hangar's capacity as proof of the embarked complement. Scenario-specific aircraft can be assigned separately.
- Aircraft sensor and payload fits are recorded as aircraft data; later runtime work can map those into the common sensor and weapon catalogues as exact records are verified.

## Representative ship complements

| Platform | Aircraft | Quantity | Basis |
|---|---|---:|---|
| Kirov / Project 1144, CMO 153 | Ka-25PL / Ka-25BSh | 3 | Early Kirov fit; Project 1144 sources describe three Ka-25s, with later Ka-27 fits commonly carrying two. |
| Slava / Project 1164, CMO 593 | Ka-27PL Helix A | 1 | Project 1164 aviation arrangement specifies one Ka-27. |
| Oliver Hazard Perry short hull, CMO 1769 | SH-2F Seasprite, LAMPS I | 1 | Short-hull FFG-7 aircraft complement; SH-60B two-aircraft fits belong to long-hull ships. |
| Iowa, CMO 1169 | None assigned | 0 | Helicopter-capable landing deck, but no permanent detachment in the selected 1990 profile; visiting/temporary aircraft remain scenario-assigned. |
| Krivak I, Improved Los Angeles, Victor III, civilian fixtures | None assigned | 0 | No standard embarked helicopter complement in the selected representative profiles. |

## Source and identity notes

- Ka-25BSh record 1808 is a real CMO DB3000 aircraft record, but its specific operator profile is India. It is reused only as the catalogue representative of the Ka-25PL family; the record notes this limitation.
- No exact current DB3000 aircraft ID could be confirmed for the Soviet Ka-27PL profile or the USN SH-2F 1980s profile. Both therefore use bespoke IDs 999000021 and 999000022, respectively.
- CMO DB3000 record 966 is a New Zealand SH-2F profile from 1999-2001; it is deliberately not reused as the USN short-hull aircraft.
- The Ka-27PL sensor and weapon fit is recorded as aircraft-level model data. Exact equipment IDs remain unresolved where no reliable CMO identifier was established.

## References

- Project 1144 aircraft complement: https://weaponsystems.net/system/1547-Project%201144%20Orlan%20class
- Project 1164 / Slava aircraft complement: https://www.kchf.ru/eng/ship/cruisers/slava.htm
- FFG-7 short-hull aircraft fit: https://www.usna.edu/NAOE/_files/documents/Courses/EN400/EN400_Course_Notes%2C_Summer_2020.pdf
- U.S. Navy SH-60B mission and sensor information: https://www.history.navy.mil/content/history/museums/nnam/explore/collections/aircraft/s/sh-60b-seahawk.html
- Ka-27 service and technical reference: https://www.govinfo.gov/content/pkg/GOVPUB-D201-PURL-LPS106117/pdf/GOVPUB-D201-PURL-LPS106117.pdf
