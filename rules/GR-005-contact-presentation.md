# GR-005 — Contact symbology and presentation

**Date:** 2026-12-17  
**Status:** Implemented; live visual acceptance pending  
**Issues:** [#7 radar](https://github.com/snigrott/harpoon-mp/issues/7), [#8 ESM](https://github.com/snigrott/harpoon-mp/issues/8)

## Decision

Draw the selected side-owned contact solution, not every contributing sensor report. This is an original interface design informed by general contact plotting and affiliation conventions. No detection, correlation, uncertainty-generation, classification or release rules change.

| Selected solution | Map symbol | ESM LOBs / labels | Uncertainty presentation |
|---|---|---|---|
| Bearing only | No position symbol; label along LOB | Live or retained evidence | Bearing guides |
| Passive fix | Estimated position | Live/held ESM label and available LOBs | High-contrast passive uncertainty area |
| Radar track | Estimated position | Suppressed even if ESM evidence is retained | No passive ellipse |
| Stale radar position | Estimated position + RADAR STALE | Suppressed while radar remains selected | Unoriented conservative area |
| Historical lost position | Faded saved position + CONTACT LOST | Only if passive solution remains selected | Faded area when available |
| Own exact position | Own-unit symbol | None | None |

Radar merely being switched on does not change contact presentation. A new observation must actually change the selected solution. The map no longer shows an ESM suffix on radar-derived tracks; the selected contact inspector shows primary source, ESM status and live/retained LOB counts, uncertainty and solution age. The side-event log remains unchanged.

## Palette

The symbol and text encode the player's affiliation assessment, independent of the observation type. Radar/sonar/weapon range ring colors remain independent.

| Element | Hex | Style |
|---|---|---|
| Friendly | #46B9FF | Existing symbol |
| Hostile | #FF4B4B | Existing symbol |
| Neutral | #50DC80 | Existing symbol |
| Unknown | #FFE267 | Existing symbol |
| Live LOB | #78DCE8 | 1.8 px dashed |
| Retained LOB | #6C8A94 | 1.3 px dashed |
| Bearing guide | #456C78 | 1 px dotted |
| Live passive area | #F1F5F9 | 2 px dashed, 7% fill |
| Held/stale area | #8497A3 | 2 px dashed, 7% fill |

Historical elements fade by the existing client history policy. A passive fix with insufficient retained orientation is drawn as an unoriented conservative area. Selection uses corner brackets on positional contacts rather than a circle that could be mistaken for uncertainty. Unknown/neutral colors are corrected to the general affiliation hue convention. The display is not represented as a certified MIL-STD-2525 or GCCS implementation.

Reference context: [public MIL-STD-2525C section 5.7.2](https://www.jcs.mil/Portals/36/Documents/Doctrine/Other_Pubs/ms_2525c.pdf), [CMO user manual](https://www.matrixgames.com/amazon/PDF/CMO/CMO_manual_EBOOK.pdf), [Admiralty Trilogy SimPlot](https://admiraltytrilogy.com/simplot.php), and [Navy GCCS-M overview](https://www.secnav.navy.mil/rda/Pages/Programs/GCCSM.aspx).

## Tactical plot range annotations and affiliation decluttering

December 17 follow-up: affiliation is encoded by the existing symbol and color.
Remove the redundant F/H/N/U suffixes from both positional and bearing-only map
labels. Keep affiliation in the contact inspector and operator assessment menu;
retain source/status and course/speed labels.

[Harpoon Classic 97 Operations Manual, pp. 1-8 and 4-17](https://shared.fastly.steamstatic.com/store_item_assets/steam/apps/3086120/manuals/OPMANUAL.PDF)
describes selectable, color-coded circles. The
[CMO manual, pp. 185–186](https://ftp.matrixgames.com/pub/CommandModernOperations/CMO%20manual%20EBOOK.pdf)
describes color-coded arcs/circles and visibility/merge controls. Neither
reference establishes a requirement for numerical text on every ring.
Harpoon MP uses its own compact category + radius annotation in nautical miles.

- The existing selected friendly unit's radar, sonar, gun and weapon-limit rings
  retain their colors, visibility conditions and radius calculations.
- Radar annotation identifies the existing medium-category display envelope.
  Weapon-limit annotation identifies the already-displayed doctrine-scaled
  circle, not a new maximum range or assurance of effectiveness.
- Place a label near the circle edge using alternate bearings to avoid
  overlapping other ring labels; omit it if there is no suitable visible spot.
- No new range data, detection logic, game mechanics or network fields are added.

## Presentation metadata and compatibility

The snapshot includes the age of the already side-owned selected observation. Radar positions are marked stale after the existing 60-second continuity/aging threshold; this is not a claim of continuous live radar tracking between scans. A historical record must never claim a current ESM bearing. The underlying uncertainty is retained and shown in the inspector even when the normal map has no passive ellipse.

Network protocol version advances to 4 because the packed snapshot layout changes. Server and all clients must be rebuilt together; older clients are incompatible. No simulation outcomes or event sequencing are altered.

## Acceptance

Core tests exercise mixed radar/ESM suppression, off-screen hidden geometry, passive fallback, stale threshold, snapshot observation age, retained uncertainty, and historical ESM status. Display history tests exercise lost single-bearing contacts. Full Qt rendering/build and manual two-client acceptance remain pending.
