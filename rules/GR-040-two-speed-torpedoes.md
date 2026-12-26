# GR-040 — Two-speed torpedoes

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Branch:** `version-2.5`
**Extends:** GR-017. Harpoon V 3.5.

Some torpedoes have a slow setting that runs farther and a fast one that does not.

- **At launch** the player picks slow, fast or automatic. Automatic runs fast when the expected run is within 90% of the fast range (provisional), otherwise slow. A shot down a bearing has no known range, so automatic runs slow.
- **On its wire** a torpedo changes speed when told. The share of its run that is left stays the same.
- **When it finds a target** it goes to its fast setting by itself.

| Torpedo | Slow | Fast | Source |
|---|---|---|---|
| Mk 48 ADCAP | 27 nm at 40 kt | 21 nm at 55 kt | Published estimates: [Wikipedia](https://en.wikipedia.org/wiki/Mark_48_torpedo), [Covert Shores](https://www.hisutton.com/Guide-to-heavyweight-533mm-torpedoes.html) |
| 65-76 | 54 nm at 30 kt | 27 nm at 50 kt | Its weapon record |

In a weapon record, `range_speed_profile` holds both settings; `speed_kts` and `max_range_nm` repeat the slow one.

## Limitations

- The Mk 46 and USET-80K are also said to have two speeds, but no paired figures were found, so they keep one.
- The range ring shows the slow setting's range.
- Computer players and automatic fire always use automatic, and do not change speed afterwards.
