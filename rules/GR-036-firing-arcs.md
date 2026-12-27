# GR-036 — Firing arcs

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Branch:** `version-2.5`
**Extends:** GR-017, GR-023, GR-027, GR-030

A ship's own structure blocks some of its weapons. A mount fires only at targets
inside its arc (Harpoon V 2.2.1 and 7.2).

## Arcs

Degrees clockwise from the bow. A bearing on the edge counts as inside.

| Name | Covers | Name | Covers |
|---|---|---|---|
| F | 210 to 150, all but astern | A | 30 to 330, all but ahead |
| S / P | 30 to 150 / 210 to 330 | SS / PS | 0 to 180 / 180 to 360 |
| SW / PW | 0 to 150 / 210 to 360 | SA / PA | 30 to 180 / 180 to 330 |
| SB / PB | 0 to 90 / 270 to 360 | SQ / PQ | 90 to 180 / 180 to 270 |

Two names are ours: `ALL` for vertical launchers and shoulder-fired missiles, and
`BOW` for submarine tubes. `PB/SQ` shares the mounts equally between two arcs;
`P&S` means that each mount covers both.

The arc is `firing_arc` on each weapon of a ship record. A weapon without one can
fire all round, as aircraft weapons do.

## Turning after launch

- **Torpedoes** may turn 90 degrees from the direction of the tube, or 120 when wire-guided (10.2.1). The rulebook gives the figures for submarines; they are used for ships as well.
- **Missiles with waypoints** may turn 90 degrees at each (7.4.8). `waypoints` in the weapon record gives the number: three for the Harpoon IC and the YJ-83, enough for any direction. A player can place them ([GR-047](GR-047-weapon-paths.md)).
- Everything else must point at the target.

## In play

- **Bearing** is measured to where the side believes the target to be, from the ship's present heading. A turning ship brings its weapons to bear as it turns.
- **Ammunition** is shared equally between the mounts. The fullest mount that bears fires. An empty side stays empty while the other has rounds left.
- **Damage** that wrecks a mount (GR-027) removes that mount's arc and ammunition.
- **Automatic fire** passes over weapons that do not bear. Point defense uses every gun that can point at the missile ([GR-058](GR-058-point-defense.md)); if none can, there is no gun defense.
- **A refused order** says how far to turn.
- **The computer** turns the least needed to bring a weapon to bear on an enemy in range, then goes on as before.
- **Range rings** show only the part of the circle the weapon can fire into, turning with the ship. The weapon table shows `Turn 32° port` when the selected contact is masked. The other side never sees arcs.

## Where the arcs come from

| Ships | Source |
|---|---|
| Biddle, Doyle, both Nanuchka III | Published: *Harpoon V Jumpstart*, in `harpoon_v` |
| Oliver Hazard Perry | Doyle's, the same class (`same_class`) |
| All others | **Estimated** from the ship's layout (`estimated`) |

Estimates follow the published pattern: launchers fixed forward are `PB&SB`, like
the Nanuchka's; bow mounts are `F`, stern mounts `A`; a pair on the sides is
`P/S`, or `PW/SW` and `PA/SA` at the ends of the superstructure. Wikipedia
confirms these positions:

- [Slava](https://en.wikipedia.org/wiki/Slava-class_cruiser): P-500 launchers fixed facing forward.
- [Sovremenny](https://en.wikipedia.org/wiki/Sovremenny-class_destroyer): Moskit on both sides of the forward superstructure; one Uragan launcher behind each gun.
- [Kirov](https://en.wikipedia.org/wiki/Kirov-class_battlecruiser): two pairs of AK-630 beside the flight deck, rocket launcher on the bow.
- [Krivak I](https://en.wikipedia.org/wiki/Krivak-class_frigate): gun turrets aft.
- [Iowa](https://en.wikipedia.org/wiki/Iowa-class_battleship): two turrets forward, one aft.
- [Type 052D](https://en.wikipedia.org/wiki/Type_052D_destroyer) and [Type 054A](https://en.wikipedia.org/wiki/Type_054A_frigate): vertical launchers.

The other positions come from general knowledge of these ships and have no
source yet. Replace them when published arcs are found.

Waypoints: [Think Defence](https://www.thinkdefence.co.uk/docs/harpoon-anti-ship-missile/)
for the Harpoon IC, where the number is unconfirmed, and
[Defense Media Network](https://www.defensemedianetwork.com/stories/chinas-eagle-strike-eight-anti-ship-cruise-missiles-the-yj-83-c803-and-the-family-tree/)
for the C-802A, the export YJ-83.

## Limitations

- Fire is not multiplied by the number of mounts that bear, as before.
- A missile that turns after launch flies straight at the target and loses no range.
- Fire-control radars and decoy launchers have no arcs.
- Friendly ships in the line of fire (7.3) are not checked.
