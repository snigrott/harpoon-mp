# Database review, 2026-12-25

Every ship, aircraft, sensor and weapon record was checked against the fields the engine reads and against the JSON schemas. No existing non-zero number was changed without an owner decision (listed below). Zeros that stood for "not known" and nulls were filled where a source was found. Each edited record carries a `2026-12-25 data review` note with its source.

## Corrected

| Area | Problem | Correction |
|---|---|---|
| Guns | Only the AK-130 had a salvo size; every other gun reported "out of ammunition" | Salvo size and interval for the Perry, Iowa and Phalanx guns |
| Point defence | Iowa, Kirov, Slava and Krivak I had none | Phalanx linked on Iowa; AK-630M, AK-176 and AK-100 records added |
| Chaff | Only the Perry had any | Loads for Iowa, Kirov, Slava and Krivak I |
| Slava | No sonar and no ESM | MGK-335 Platina and Rum Tub, as on CMO platform 593 |
| Columbia | Towed arrays only, no active sonar | AN/BQQ-10 and AN/BQS-15 |
| Submarines | Classified as surface contacts; 16 m default horizon | `subsurface`, and `low` horizon when surfaced |
| Helicopters | Three of four had no runtime sensors; the Ka-27PL used a test radar; SH-60B signature defaulted to medium | Radar and ESM from their own CMO `sensor_fit`; SH-60B very small |
| Directors | Pop Group, Front Door C and the Iowa directors could not direct anything | Roles added; Iowa director ranges from CMO |
| Guidance | SA-N-4 listed as semi-active; SS-N-14 as INS plus IR; RBU-6000 needed a radar director | Command guidance; command plus IR; no director |
| Perry SAM | SM-2MR, not carried by US Perrys | SM-1MR Blk VIB, same range, speed and damage |
| P-500 | Flew its whole run at 4 m | 5,000 m cruise, 50 m attack |
| Schemas | 10 validation errors; gun fields declared where the engine does not read them | 0 errors |

## Provisional values to tune

- AA strength: AK-630M 6.7 (midpoint of AK-726 and Phalanx); AK-176 and AK-100 3.9 (copied from AK-726). Not Harpoon V ratings.
- Damage: AK-630M 1.8, AK-100 2, SA-N-6 49, SA-N-8 0.44, AT-2UM 56, UMGT-1 47.
- PK-2 chaff 60 per ship counts the self-reloading magazine; other ships count ready rounds only.
- P-500 attack speed repeats the cruise speed.

## Existing numbers changed by owner decision

| Record | Was | Now |
|---|---|---|
| Iowa AN/SPS-67(V)1 range | 15 nm | 35 nm (CMO) |
| Iowa LN-66LP range | 8 nm | 32 nm (CMO) |
| Iowa 16-inch range | 10 nm | 12 nm (CMO, against ships) |
| Kirov damage points | 29,100 | 2,910 (CMO value for sister ship Kalinin) |
| Kirov SA-N-6 / SA-N-4 / SS-N-14 loads | 8 / 2 / 2 | 96 / 40 / 14 |

## Existing numbers that still look wrong (not changed)

| Record | Now | Published value |
|---|---|---|
| Iowa Harpoons | 4 (one launcher) | 16 |
| Krivak I SA-N-4 load | 2 (one launcher) | Not checked |
| Slava AK-130 load | 90, spent 2 per salvo | CMO counts 90 two-round bursts, so 180 rounds |

## Engine limits that data cannot fix

- SAMs, torpedoes and ASW weapons are launchable under [GR-017](../rules/GR-017-sam-torpedo-asw-employment.md).
- Guns do not check for a director.
- MAD was left off the helicopters because there is no MAD model. Dipping sonars were fitted later (GR-022).
- The client shows at most 255 rounds per weapon; Kirov carries 350 AK-100 rounds.

## Sources

CMO/CMANO platform listings (cmano-db.com 399, 593, 664, 1169, 1769; Baloogan Campaign Wiki); NavWeaps post-war Russian torpedoes; Wikipedia: P-500 Bazalt, S-300, 9K33 Osa, Metel, 9K34 Strela-3, RIM-66 Standard, SH-60 Seahawk, Slava-class cruiser, Kirov, USS Iowa, Los Angeles-class submarine. The CMO listings were read as search extracts because the sites were closed or blocked automated access.
