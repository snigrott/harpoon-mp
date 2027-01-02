# GR-022 — Sonar detection

**Date:** 2026-12-25  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V section 5.4, pages 5-7 to 5-19

## Decision

Sonar follows the rulebook tables. They replace the provisional ranges and
chances of [GR-013](GR-013-sonar-detection-and-contact-fusion.md), whose rules
for custody, EMCON and fusion still apply. The thermal layer and cavitation
stay in [GR-018](GR-018-altitude-and-depth.md).

## Range and chance

- Every sonar has a range at which it has a 50% chance, for pinging and for
  each band it listens in. Modifiers add up and scale that range.
- The chance falls evenly: 90% at a fifth of the scaled range or closer, 50% at
  the range itself, 10% at 1.8 times it, nothing beyond. The game calculates
  this directly instead of rounding to table rows.
- One throw decides each three minutes, for each sonar and target. A contact is
  therefore held or lost for that time, and appears when it closes to the
  distance the throw allows.
- An alerted operator gets 15 points more, up to 12 minutes after losing a
  contact. So does one who is told over a data link where to listen
  ([GR-084](GR-084-what-a-crew-can-handle.md), which also limits how many
  contacts he can follow).

## Modifiers

| Modifier | Listening | Pinging |
|---|---|---|
| Target | Noise class, −6 to +6 | Size, −1 to +3 |
| Behaviour | Cavitating +4; silent at 3 knots or less −1, diesel boats −2 (by itself, when submerged and not snorkeling); surfaced diesel boat +3 | Coated hull −1; end-on −1; broadside +1 |
| Both speeds | −8 to +5 | −4 to +2 |
| Sea, traffic, rain, ice | Noisiest source only | Sea or ice |
| Water of 200 m or less | −1 to −3 by band | −1 to −3 by band |
| Thermal layer | GR-018 | GR-018 |

- Above 30 knots a ship's sonars are deaf. A high-speed towed array ignores
  7 knots.
- Hull sonars have blind arcs astern: 60° for bow sets, 90° for keel sets.
- Up to generation 4 a set cannot listen while it pings.
- A pinging ship is heard at +8 in the same band and the next lower one.
- A submarine launching a torpedo counts as Noisy for three minutes, and as
  Loud after a missile.
- A hull that breaks up is Loud for three minutes ([GR-080](GR-080-breaking-up-noises.md)).
- Of two contacts within 5°, the stronger hides the weaker.
- Aircraft at 500 m or lower are very quiet contacts for VLF and LF arrays, if
  the listening ship makes 8 knots or less.

## Long paths

- **Convergence zones** need 2,100 m of water and a generation 3 set. They lie
  every 30 nm, 25 nm from 66° latitude, or 20 nm in the Mediterranean. MF sets
  use them only there. Noise and speed set how many zones can be used;
  very quiet targets start one zone down (GR-025).
- **Bottom bounce** needs an LMF set, a rocky bottom and 2,000 to 5,000 m of
  water. It covers 4–8 nm at 2,000 m and 10–20 nm at 5,000 m.
- Both start from 60% and change by 5 points for each modifier.

## Classification

Hearing a contact does not classify it. From the next three-minute turn, a
throw against the detection chance plus 15 points gives one of these:

| Result | Shown as |
|---|---|
| Ship, submarine or torpedo | SKUNK, GOBLIN or TORPEDO |
| Propulsion (10 points harder) | In the server's classification reason |
| Class (20 points harder) | Positive identification |

LMF, MF and HF sets reach only the first result, except for torpedoes. The
class result shows the unit's name, as visual recognition does; the rulebook
gives the class only. Nationality is not shown. Affiliation stays UNKNOWN.

## Intercept receivers

A receiver always hears a ping inside three to five times the range at which
that ping would find it. The bearing error is 20° for generation 1 down to 3°
for generation 5, and drifts slowly. From generation 3 the contact shows the
sonar's name, before that its band. A homing torpedo's seeker is heard too, and
is reported as a torpedo.

## Arrays in the water

- A variable-depth sonar works up to 25 knots. Surface ships cannot stream any
  array above sea state 5. An array needs more water than its own depth.
- A dipping sonar works only from a hover (1 knot or less) at 30 m or lower.
- Arrays are otherwise taken as streamed. The 21 minutes to stream or recover
  them, the turn needed to settle left from right, and lost arrays are not
  modelled.

## Data

`game_attributes.sonar` in each sensor record holds the ratings.

- **From the rulebook examples:** both Polinom arrays when pinging, Platina's
  generation, and the BQQ-5A, TB-16A and TB-23 ranges used for the American
  sets.
- **Published:** the SQS-56 and SQR-19, from the Harpoon V Jumpstart of
  1 March 2026.
- **Estimated:** everything else. [sonar_base_ranges.py](../tools/sonar_base_ranges.py)
  shows the calculation: the sonar equation for the SQS-56, which gives
  3.3 nm where the published figure is 3.0, and scaling by CMO maximum ranges for the rest.
- **BQQ-10, TB-16D, TB-29A, TB-34, BQS-15, Arfa-M and the Chinese sets** use the
  lines by generation in [GR-032](GR-032-estimates.md) instead.
- Annex K would replace these estimates. Annex A gives quiet launch systems.
- Water depth comes from the sea depth map ([GR-046](GR-046-sea-depths.md)) unless a scenario sets one.
- The Ka-27 sonar uses CMO record 2397, as listed in a search result; the site
  itself had closed.

## Land

Land stops sound, on every path and both ways: no passive contact, no echo, no intercepted ping, for ships, boats, dipping sonars and sonobuoys alike. Height does not count, as it does for radar ([GR-120](GR-120-land-that-blocks-radar.md)). The land has to be half a mile wide on the line between the two (PROVISIONAL): sound bends round rocks and islets, and the map is no finer. Harpoon V has no rule for it. Sonar range rings do not show the gaps, and torpedoes are not covered.

## Not modelled

Sonobuoys, MAD, wake sensors, noise jammers, explosions, mobile decoys, passive
ranging by flank arrays, and depth from an active echo.

Code, in `shared/sensors/`: `sonar.hpp`, `sonar.cpp`, `sonar_rules.hpp`, `sonar_layers.hpp`.
