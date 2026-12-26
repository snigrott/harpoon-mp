# GR-040 — Torpedoes with several speeds

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Branch:** `version-2.5`
**Extends:** GR-017. Harpoon V 3.5.

Some torpedoes have two or three settings: the slower, the farther and the quieter.

- **At launch** the player picks slow, medium, fast or automatic. Automatic takes the fastest setting whose range covers the expected run with a tenth to spare (provisional), otherwise slow. A shot down a bearing has no known range, so automatic runs at medium, or slow if there is no medium.
- **On its wire** a torpedo changes speed when told. The share of its run that is left stays the same.
- **When it finds a target** it goes to its fast setting by itself.
- **Noise:** each setting has its own, so a slow torpedo is heard later. The rulebook (4.4.5) also rates a torpedo at its lowest speed and makes it noisier above.
- **Automatic fire** stays within the range of the fast setting, times the range its side allows.
- **A rocket** (ASROC) releases its torpedo close by, so it runs at its fast setting.

| Torpedo | Slow | Medium | Fast | Source |
|---|---|---|---|---|
| Mk 48 Mod 7 | 25 nm at 28 kt, very quiet | 22.6 nm at 40 kt, quiet | 15 nm at 65 kt | Torpedo table supplied by the project owner, 2026-12-26 |
| Mk 46 Mod 5 | 8 nm at 30 kt | | 5.9 nm at 45 kt | The same table; 5.9 nm is its weapon record, the table says 6 |
| 65-76 | 54 nm at 30 kt | | 27 nm at 50 kt | Its weapon record |

In a weapon record, `range_speed_profile` holds the settings; `speed_kts` and `max_range_nm` repeat the slow one.

## Limitations

- The USET-80K is also said to have two speeds, but no paired figures were found, so it keeps one.
- The table does not say where its figures come from. They replace public estimates for the Mk 48 (27 nm at 40 kt, 21 nm at 55 kt).
- The range ring shows the slow setting's range.
- Computer players and automatic fire always use automatic, and do not change speed afterwards.
