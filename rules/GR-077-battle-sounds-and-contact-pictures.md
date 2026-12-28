# GR-077 — Battle sounds and contact pictures

**Date:** 2026-12-27
**Status:** Implemented; live acceptance pending
**Source:** Project decision; not a Harpoon V rule.

## Sounds

Gunfire (light, medium, heavy), shells in the water, hits, an explosion for a critical hit or the loss of a quarter of a ship's hull at once, sinking, and the launch of the side's own missiles and SAMs (not torpedoes). A side hears only what it is already shown: nothing about damage to the other side.

*Staff Messages → Battle Sounds* (in the Panels menu) switches them off. A file of the same name in `player/sounds/` replaces one of `assets/sounds/`. `tools/make_sounds.py` writes the supplied ones.

Launches sound by weapon: Standard (`launch_standard`), Harpoon (`launch_harpoon`), Tomahawk (`launch_tomahawk`; no Tomahawk is in the database yet) and `missile_launch` for the rest. A close-in gun (`ciws`) is heard only when it shoots a missile down, since bursts that miss are not sent to the side.

Sounds are played by [miniaudio](https://miniaud.io/), compiled into the client, so there is nothing extra to install. Own files may be `.wav`, `.mp3` or `.flac`. Without a sound device the game runs silently.

## Pictures

The Contact Report shows a picture and a description once a contact is identified, never before. Put them in `player/images/` (folders inside it are read too):

Pictures may be `.webp`, `.jpg` or `.png`. A folder named `CWDB` is skipped: its numbers belong to another database.

| File name | Matches |
|---|---|
| `Ship_123.jpg`, `Aircraft_10.png`, `Submarine_5.jpg`, `Facility_7.jpg` | the database record with that number |
| `Kongo.jpg` | the class or type by name |

A `.txt` file of the same name is the description. Where the names differ, `player/images/index.csv` has lines `number or class,file name`. Restart the client after adding files.

Most records that come with the game have Harpoon-MP numbers (999000000 and up), not CMO numbers: name those pictures by class or list them in `index.csv`.

`player/` is not in Git, so pictures taken from another game are not published with this one.

Network protocol 71: a track carries the database number of an identified contact. Rebuild server and clients together.
