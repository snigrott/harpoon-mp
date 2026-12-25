# Harpoon V data sheets in the catalogue

Source ([links and terms](../SOURCES.md)): *Harpoon V Jumpstart*, 1 March 2026 edition, Admiralty Trilogy Group,
by Larry Bond, Chris Carlson and Kevin Martell. It replaces the June 2021
edition and overrides the October 2021 rulebook where they differ.

| Record | ID | From |
|---|---|---|
| CG 34 Biddle, Belknap class | 999000055 | USS Biddle sheet |
| FFG 39 Doyle, long-hull Perry | 999000056 | USS Doyle sheet |
| MRK Aysberg, Nanuchka III with Dubrava and Osa-M | 999000057 | Aysberg sheet |
| MRK Rassvet, Nanuchka III with Monolit-T and Osa-MA | 999000058 | Rassvet sheet |
| SH-60B Seahawk | 7542 | SH-60B form |

Their radars, sonars, receivers and weapons are catalogued too. Try them with
`scenarios/guardian.json`.

## The `harpoon_v` block

Ships, aircraft and weapons from a sheet carry a `harpoon_v` block with every
published field, including ones the game does not use yet: damage steps, turning,
acceleration, armor, combat system, sonobuoys and gun range bands. The simulation
does not read this block. When a rule is implemented, move the value it needs to
`game_attributes` or `characteristics`.

## Not from the sheets

- **Damage** stays on the catalogue's current scale, so new ships are comparable
  with old ones. Published figures wait in `harpoon_v` until ships and weapons
  are converted together. Biddle (870), Doyle (380), the P-120 (220) and the
  5-inch gun (8) are estimates.
- **Loads** the sheets do not give (gun, Phalanx, chaff and flare) are estimates,
  marked in each record.
- The **SPG-55B** range is an estimate.
- The Baza radar's published search is for low targets only. The game lets it
  search at any height.

## Known differences

The 2026 edition adds a sea-skimming altitude band below Very Low. The game still
uses the rulebook's bands.
