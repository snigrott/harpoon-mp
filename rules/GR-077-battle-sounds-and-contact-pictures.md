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

The Contact Report shows a picture and a description once a contact is identified, never before. A side's own weapon in flight has one too; another side's never does. Every picture is enlarged or reduced to the same frame (320 × 180) and shown whole in its own shape. Black bars in the file itself are left out, and where the shape differs the frame is filled with the picture's own edges, mirrored and blurred. The files are not changed.

The frame is always there. It says *No Image Available* for a contact without a picture, also when that is because it is not identified yet. A click on a picture opens the file.

Pictures that may be passed on come with the game, in `database/images/`, each with its credit in `CREDITS.csv` there ([Sources](../SOURCES.md)). A player's own picture for the same record takes its place.

Put the pictures in `player/images/` (folders inside it are read too):

Pictures may be `.webp`, `.jpg` or `.png`. A folder named `CWDB` is skipped: its numbers belong to another database.

| File name | Matches |
|---|---|
| `Ship_123.jpg`, `Aircraft_10.png`, `Submarine_5.jpg`, `Facility_7.jpg`, `Weapon_1840.jpg` | the database record with that number |
| `Kongo.jpg` | the class or type by name |

A `.txt` file of the same name is the description. Where the names differ, `player/images/index.csv` has lines `number or class,file`, with a file name in the folder or the path of a file anywhere (the database editor's **Picture** tab writes them); `Weapon_1840,file name` says which kind is meant. Restart the client after adding files.

Most records that come with the game have Harpoon-MP numbers (999000000 and up), not CMO numbers: name those pictures by that number (`Ship_999000173.jpg`) or by class, or list them in `index.csv`.

Check CMO's weapon pictures before using them: some numbers belong to another weapon in a different database version (`Weapon_2210` shows a 20 mm gun, our 2210 is the Mk 46 torpedo).

`player/` is not in Git, so pictures taken from another game are not published with this one. Never copy one from there to `database/images/` without knowing its license.

Network protocol 71: a track carries the database number of an identified contact. Rebuild server and clients together.
