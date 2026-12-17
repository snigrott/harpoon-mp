# Submarine Reference Import Notes

Branch: `version-2.4`

This note records the public references and the CMO DB3000 platform records used for the two submarine catalogue imports. CMO launcher/loadout rows are preserved as database records; they are not assumed to be a literal count of physical tubes.

## Improved Los Angeles / 688i — SSN 771 Columbia

### Public references
- U.S. Navy, [Attack Submarines (SSN) fact file](https://www.navy.mil/Resources/Fact-Files/Display-FactFiles/article/2169558/attack-submarines-ssn/): class role, propulsion, and class characteristics; later Los Angeles boats have 12 VLS cells.
- COMSUBPAC, [USS Columbia (SSN 771)](https://www.csp.navy.mil/columbia/About/): USS Columbia commissioned in 1995 and is described as a 688 Improved platform.

### CMO platform record
- [CMO DB3000 record 549 — SSN 771 Columbia, 2005 configuration](https://cmo-db.com/en/cmo/submarine/549)
- Record values: length 109.7 m; beam 10.1 m; draft 9.75 m; crew 129; standard displacement 6,330 t; full displacement 7,177 t; CMO damage points 39.
- **Date reconciliation:** CMO record 549 displays 2005 as its Year Commissioned, but the U.S. Navy's historical page says the actual USS Columbia commissioned in 1995. The ship record stores 1995 as the historical commissioning year and 2005 separately as the CMO configuration/reference year.

### CMO sensor fit
AN/TB-29A (105); AN/WLR-9A (271); AN/BPS-15A (1043); AN/BRD-7 (1146); AN/TB-16D (4572); AN/WLR-10 (1658); AN/BQS-15 (1663); AN/BQQ-10 A-RCI (2401); AN/BLD-1 (3857); AN/WLR-8(V)6 (3870); Type 18 Periscope Optical Component (5888); Generic Submarine Periscope LLTV (5851).

### CMO launchers, magazines, and datalinks
- Launchers: 533mm Mk67 TT (capacity 1; comment Mk48); Mk45 VLS [12 Cells] (12); 3-inch Signal Ejector (2; comment ADC Mk2 Mod 0); CSA Mk2 Mod 4 [Mk151] (7; comment ADC Mk4 Mod 0).
- Magazines: CSA Mk1 Signal Ejector (20); Los Angeles (24).
- Datalinks: Torpedo Wire Control [4 Wires] (30 nm, 4 channels); Tomahawk Command Datalink (1600 nm, 160 channels); VHF secure; MILSTAR; UHF secure.
- Weapon records verified in CMO: [ADC Mk4 Mod 0 Sonar Jammer, weapon 2459](https://cmo-db.com/en/cmo/weapon/2459) exactly matches the platform comment for the CSA Mk2 Mod 4 [Mk151] launcher. [ADC Mk2 Mod 1 Torpedo Decoy, weapon 128](https://cmo-db.com/en/cmo/weapon/128) is also separately listed as used by SSN 771 Columbia (2005) with that launcher; both source associations are retained without conflating the models.
- Mk48 variant, VLS payload, and ADC Mk2 Mod 0 exact CMO weapon IDs remain unresolved. No guessed weapon IDs are assigned.

## Victor III / Project 671RTMK

### Public references
- U.S. Army ODIN, [Victor III Class (Project 671RTM/RTMK Shchuka)](https://odin.t2com.army.mil/WEG/Asset/Victor_III-Class_%28Project_671RTM/RTMK_Shchuka_Class%29_Russian_Nuclear-Powered_Attack_Submarine): class entered service in 1979; four 533 mm and two 650 mm tubes; published capacity of 24 weapons or 36 mines.

### CMO platform record
- [CMO DB3000 record 240 — PLA-671RTMK Victor III, 1988 configuration](https://cmo-db.com/en/cmo/submarine/240)
- Record values: length 107.2 m; beam 10.8 m; draft 7.2 m; crew 115; standard displacement 5,000 t; full displacement 7,000 t; CMO damage points 39.
- CMO record 240 is a dated 1988 platform configuration; it is not used to redefine the public class entry-into-service date of 1979.

### CMO sensor fit
Shark Tail [MG-541 Skat-1] (29); Shark Gill [MGK-500 Skat-1] (458); Park Lamp (1502); Mouse Roar [MG-519 Arfa-M] (4541); Brick Pulp [MRP-21 Zaliv-P] (2394); Snoop Tray 2 [MRK-50 Kaskad] (3432); Generic Acoustic Intercept (4402); Generic Submarine Periscope Optical (5843); Generic Submarine Periscope LLTV (5851).

### CMO launchers, magazines, and datalinks
- Launchers: Signal Ejector (2); SA-N-8 Gremlin [9K34 Strela-3] Mast Launcher (12); 533mm TT / MG-74 (1); 533mm TT / USET-80 (1); 650mm TT / 65-76 (1).
- Magazines: Torpedo Decoys (20); Victor III (18; comment SS-N-21).
- Datalinks: Torpedo Wire Control [2 Wires] (30 nm, 2 channels); HF secure (300 nm, 10 channels); LF unsecure (100 nm, 10 channels); VHF secure; UHF secure.
- Weapon records verified: [MG-74, weapon 114](https://cmo-db.com/en/cmo/weapon/114), which CMO classifies as an expendable decoy; [65-76 Kit WH, weapon 1680](https://cmo-db.com/zh/cmo/weapon/1680), a wake-homing torpedo; and [SS-N-21a Sampson, weapon 1115](https://cmo-db.com/en/cmo/weapon/1115), which explicitly lists the 1988 Victor III platform record and its 533mm TT / Victor III magazine. The 1115 record is the nuclear a-variant; do not conflate it with the conventional SS-N-21b record 3348.
- Exact current CMO weapon IDs remain unresolved for USET-80 and the SA-N-8 Gremlin naval fit. Legacy cmano-db IDs are not substituted for current CMO IDs.

## Import rules

1. Preserve CMO source IDs and platform record IDs as provenance.
2. Preserve the CMO launcher, magazine, and datalink inventory separately from physical class-level tube counts.
3. A launcher comment is not sufficient to invent a weapon ID. Mark unresolved payloads explicitly until the exact current CMO weapon record is verified.
4. Do not infer a Tomahawk variant from the presence of a Tomahawk command datalink.
5. Keep CMO simulation values distinct from independently sourced historical class facts.
