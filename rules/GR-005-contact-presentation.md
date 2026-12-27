> **Branch policy:** This document is maintained on the `version-2.4` branch only. All code, rules, tests, and documentation changes must target `version-2.4`. Follow [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# GR-005 — Contact symbology and presentation

**Date:** 2026-12-17  
**Status:** Implemented; live visual acceptance pending  
**Issues:** [#7 radar](https://github.com/snigrott/harpoon-mp/issues/7), [#8 ESM](https://github.com/snigrott/harpoon-mp/issues/8)

## Decision

Draw the selected side-owned contact solution, not every contributing sensor report. This is an original interface design informed by general contact plotting and affiliation conventions. No detection, correlation, uncertainty-generation, classification or release rules change.

| Selected solution | Map symbol | ESM LOBs / labels | Uncertainty presentation |
|---|---|---|---|
| Bearing only | Unfilled icon and label on the LOB (2026-12-27); never a position | Solid live or retained bearing; optional error boundaries | No ellipse |
| Passive fix | Estimated position | Live/held ESM label; contributing LOBs hidden by default | High-contrast passive uncertainty area |
| Radar track | Estimated position | Suppressed even if ESM evidence is retained | No passive ellipse |
| Stale radar position | Estimated position + RADAR STALE | Suppressed while radar remains selected | Unoriented conservative area |
| Historical lost position | Faded saved position + CONTACT LOST | Bearing-only if selected; contributing passive LOBs optional | Faded area when available |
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
| Live LOB | Contact affiliation | 1.8 px solid |
| Retained LOB | Contact affiliation, 55% opacity | 1.3 px solid |
| Bearing guide | Contact affiliation, reduced opacity | 1 px dotted, optional |
| Live passive area | Contact affiliation | 2 px solid, 7% fill |
| Held/stale area | Contact affiliation, 65% opacity | 2 px solid, 7% fill |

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

> **Superseded in part by [GR-023](GR-023-range-rings.md):** ring distances now follow current conditions.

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

The original observation-age change advanced the network protocol to 4. Protocol 6 is current on 2.4; the decluttering follow-up does not modify packet layout. Server and all clients must be rebuilt together; older clients are incompatible. No simulation outcomes or event sequencing are altered.

## Acceptance

Core tests exercise mixed radar/ESM suppression, off-screen hidden geometry, passive fallback, stale threshold, snapshot observation age, retained uncertainty, and historical ESM status. Display history tests exercise lost single-bearing contacts. Full Qt rendering/build and manual two-client acceptance remain pending.

## 2.4 default contact display and controls

Follow-up after the two-client screenshot: passive position fixes no longer
draw their contributing bearing lines by default. Preserve each existing fix
label and uncertainty ellipse; never treat a bearing-only report as a plotted
position. Use solid affiliation-colored outlines and bearing center lines,
with optional dotted bearing-error boundaries. Held geometry is dimmed.
This is an original game display choice inspired by the public
[MIL-STD-2525D §5.3.6.12.1 description](https://www.jcs.mil/portals/36/documents/doctrine/other_pubs/ms_2525d.pdf);
it is not a representation of a certified GCCS display or a copy of CMO.

View > Contact Display (local client, defaults on each launch):

| Option | Default |
|---|---|
| Show Uncertainty Areas | On |
| Show Bearing-only Contacts | On |
| Show Contributing ESM Bearings | Off |
| Show Bearing-error Boundaries | Off |
| Show Course and Speed Vectors | On |

Turning on contributing bearings shows available live/held passive geometry;
it never re-enables ESM graphics on a radar or own-unit solution. Toggling
bearing-only contacts does not hide positional tracks. Turning off vectors
leaves textual course/speed unchanged. The inspector remains available for
retained observation evidence. No simulation, server, database, or protocol
changes. Options are session-local and do not persist across launches.

Manual acceptance: default passive fixes have ellipses and no LOBs; single
bearing reports retain their line; contributing-bearing and boundary switches
restore the optional graphics; radar tracks remain bearing-free irrespective
of switches; course vectors and areas toggle independently. The inspector
data and event history must be unchanged. Headless presentation-rule tests
cover these conditions; live Qt validation is still required.

## 2.4 range overlay availability

View > Range Rings independently enables or disables each existing overlay
(radar, sonar, gun, weapon limit); all switches default on. Only the selected
own ship is eligible. The weapon-limit circle is still the existing
doctrine-scaled illustrative circle; its visibility no longer depends on
Weapons Control Status. This does not alter release permission, weapons,
sensors, or any underlying values. The radar ring retains its emission gate.

A status strip distinguishes shown, off-screen, inactive, hidden and no data.
The circle circumference is tested against the viewport, including when the
selected ship is off-screen. Missing or nonpositive fields are not invented.
Server startup diagnostics list unavailable categories for scenario units;
absence can mean intentionally unmodeled or not carried, not necessarily
a catalog error.

The user confirmed Slava's rings appeared after the 2.4 catalog update at baf8731. This confirms visibility only. See [GR-011](GR-011-passive-esm.md) for passive ellipse orientation, nominal LOB reach and radar precedence.

## Contact symbology styles

View > Contact Symbology selects the local map presentation. The default is
**Existing Harpoon Symbols**, which preserves the pre-existing renderer.
**MIL-STD-2525 Style** is an optional native vector rendering for the same
surface, air and subsurface contact domains:

- Affiliation frame: friendly circle, hostile diamond, neutral square,
  unknown quatrefoil; existing affiliation colors are retained.
- Domain frame: surface closed, air open at the bottom, subsurface open at
  the top. The center icon is a compact vector ship, aircraft or submarine
  glyph; heading/course remains the independent game vector.
- Domain is transmitted only when known from the friendly platform record or
  the receiving side's own sensor-assessed classification. ESM-only emitters
  and unclassified contacts remain domain-unknown; no true target class is
  disclosed from authoritative world state.
- Missiles and the existing Goblin-specific contact markers retain their
  current rendering. Bearing-only contacts have an icon on their line; see 2.5 below.
- The setting is client-local and session-only. It does not alter track
  classification, affiliation, detection, correlation, solution quality,
  uncertainty, or weapon behavior.

The optional renderer is 2525-inspired and intentionally limited to Harpoon's
maritime contact domains; it is not a full SIDC parser or a certified
MIL-STD-2525-compliant implementation. Adding the side-assessed domain field
advances the network protocol to 17; server and clients must be rebuilt
together.

## 2.5 map decluttering (2026-12-25)

Presentation only. No detection, tracking, release, protocol or database change.

- **Rings** follow the unit under command, so they stay on while a contact is
  selected. This replaces the interim display of every own unit's rings; that
  view remains under View > Range Rings > Show Rings for All Own Units.
- One radar and one active sonar ring are drawn: the longest transmitting set
  whose circle still reaches the view, labelled with its name. Show Every
  Radar and Sonar draws each one.
- Ring colors no longer match an affiliation: radar pale grey dashed, active
  sonar green, gun tan dash-dot, weapon limit orange. Yellow stays with unknown
  contacts and red with hostile ones.
- **Labels** show the name only. The selected unit, and the one under the
  pointer, also show course, speed, fix and quality text. Unselected positions
  that are not being updated carry `(held)`, `(stale)` or `(lost)`, replacing
  the longer bracketed text above. Show Full Details on Every Label restores it.
- Labels are placed clear of symbols, course vectors, ring labels and each
  other, with a thin line when one has to sit further away. Missiles flying
  together share one counted label.
- God Mode keeps full labels and draws no rings.

## 2.5 map window and mouse orders (2026-12-25)

- The map fills the main window. Panels are stacked tabs that can be popped out.
- The former View menu is now **Map** (rings, contact display, symbols, style,
  colours) and **Panels**. Read "View >" above accordingly.
- Range ring, contact display and symbol choices are now kept between sessions
  on each client. This replaces "session-local" above.
- Dragging from an own ship orders a course, by the same path as Plot Course.
  Selecting, panning and double-clicking send no order. A double-click on a
  contact opens the Engage window; nothing fires without its Fire button.

## 2.5 themes and wording (2026-12-25)

- Unit and ring colors come from the client theme (GR-006). In CMO Style and
  Harpoon Style the radar ring is yellow and weapon rings are red, as those
  games draw them; this replaces the ring colors listed above, which remain in
  the Night theme. Rings are dashed or labelled, so they are not told apart
  from contacts by color alone.
- Wording follows CMO and Harpoon: Contact Report, Magazine, Active and Passive
  for every sensor, and Stop, Creep, Cruise and Flank for speed. The defense
  posture is shown as **Self-defense**, because CMO uses posture for whether a
  contact is friendly or hostile. The rule text and the code keep their names.

## 2.5 icons for contacts known only by direction (2026-12-27)

A contact heard or intercepted from one direction used to be a line and a name, even once it was
identified. Submarines are usually only heard, so they seldom had an icon. This replaces "no position symbol".

- The icon sits on the bearing line and shows what the side has assessed.
- It is **unfilled**, the form MIL-STD-2525 has for symbols without fill: direction known, distance not. Contacts with
  a position are filled. There is no uncertainty area and no course line, and nothing else treats the spot as a position.
- It keeps 40 pixels from the observer, so it stays visible when zoomed out, and moves along the line if
  the observer is off the map. Clicking it selects the contact.
- Same for every side, and for every sensor that gives only a bearing. Map > Contact Display > Show Bearing-only Contacts
  hides line and icon together.

Nothing changes in detection, targeting or the database.

## 2.5 standard MIL-STD-2525D symbols (2026-12-27)

The 2525 style uses the standard's own outlines. It replaces the approximations described above under
"Contact symbology styles", which had closed air and submarine frames and home-made glyphs.
**Do not draw new symbols or alter these; take any that are missing from the standard.**

Frames: closed for surface and land, open below for air, open above under water.

| Shown as | Symbol set and entity | When |
|---|---|---|
| Question mark | Unknown dimension | Detected, not classified |
| Frame alone | 30, 01 | Classified as a ship or aircraft, type not identified |
| Combatant | 30 120000 | Warship, own or identified |
| Merchant ship, general | 30 140100 | Merchant, own or identified |
| Submarine | 35 110100 | Classified as a submarine |
| Torpedo | 35 130100 | Own, or recognised as one |
| Fixed-wing, rotary-wing, unmanned aircraft | 01 110100, 110200, 110300 | Own or identified |
| Missile | 02 110000 | Own, or recognised as one |
| Airport / air base | 20 121301, with the installation bar | Air base |

- A contact identified by its radar alone gets the icon of its type too, not a question mark.
- The server sends the type (`platform_kind`) only for own units and identified contacts. Network protocol 64.
- Fill colors remain those of the theme: blue, red, green and yellow, as in the standard.
- Outlines are from [milsymbol](https://github.com/spatialillusions/milsymbol) 3.0.7 (MIT license), which draws
  [MIL-STD-2525D](https://www.jcs.mil/Portals/36/Documents/Doctrine/Other_Pubs/ms_2525d.pdf).
- Types of warship (carrier, cruiser and so on) and unmanned ships and submarines have symbols of their own in the standard; these are not used yet.
- **Existing Harpoon Symbols** is still there under Map > Symbols and is not 2525.
