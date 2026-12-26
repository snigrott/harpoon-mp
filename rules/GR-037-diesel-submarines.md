# GR-037 — Diesel submarines

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Branch:** `version-2.5`
**Extends:** GR-018, GR-022, GR-027, GR-035

Covers Harpoon V 3.2.1 (surfacing and submerging), 3.2.3 (crash dive), 3.2.4 (batteries) and 3.2.5 (air-independent power). Code: `shared/game_submarine_battery.hpp`.

## Battery

Charge is in Harpoon V charge units. A boat has a battery only when its record gives `battery.charge_units`; without one its endurance is not limited.

- **Discharge** under water is `1 + 0.0205 × speed³` units an hour, and at least 4. The motor needs the cube of the speed. This stays within about a fifth of the rulebook's rates from 4 to 25 knots. An `old_technology` battery drains twice as fast from 10 knots.
- **Charging** needs the diesels: on the surface, or snorkeling. It adds 20 units an hour, half that above 80% charge, and half again above half speed. Lithium batteries charge twice as fast.
- **Empty:** the boat drifts to a stop. Ballast still brings it up, slowly, to snorkel or surface. It can use the motor again at 5% or once the diesels run (provisional).
- **Battery critical hit:** 5 to 30% of the cells are lost, charged and empty alike.

The owner is warned at 50, 25 and 10%, and when the battery is empty or full. Only the owner sees any of this.

## Snorkel

The snorkel works at periscope depth, 15 knots or less, and comes down by itself otherwise. While it is up:

- the boat is as loud as a surfaced diesel boat (+3, GR-022);
- radar and lookouts can find it like any raised mast;
- the boat's own radar and ESM still need their own mast.

## Air-independent power

It gives up to 6 units an hour, which covers 6 knots. Above that the battery supplies the rest; below it, the surplus charges the battery. Oxygen lasts for 2,400 units.

## Surfacing and submerging

Each takes about three minutes. A boat going down stays a surface target, at surface speed, until its tanks are flooded. A crash dive skips that wait, but only for boats whose record has `crash_dive`; no catalogued boat does yet. An emergency blow is not slowed.

## Battery size of other boats

Where Harpoon's figure is not known, charge units are **half the published submerged range in nautical miles** at 3 or 4 knots (`tools/harpoon_estimates.py battery`). The two boats the rulebook rates in its text fit exactly:

| Boat | Submerged range (Wikipedia) | Estimate | Rulebook |
|---|---|---|---|
| [Type 205](https://en.wikipedia.org/wiki/Type_205_submarine) | 228 nm at 4 kt | 114 | 114 |
| [Type 209](https://en.wikipedia.org/wiki/Type_209_submarine) | 400 nm at 4 kt | 200 | 200 |

The first diesel boat is the [Project 877 Kilo](https://en.wikipedia.org/wiki/Kilo-class_submarine): 400 nm at 3 knots gives 200 units. `scenarios/kilo_patrol.json` tries it out.

## Limitations

- **Computer players do not manage the battery.** They never snorkel, so a Kilo under the computer runs flat in the end: after about 50 hours at 5 knots, 9 at 10, or 2 at 17.
- The Kilo's torpedo load, radar and warning receiver are assumptions, named in its record.
- A crash-diving boat may still fire; the rulebook forbids it.
- Snorkeling does not reduce the boat's own sonar.
- Submarines at periscope depth are not seen from aircraft through the water, and leave no visible wake.
