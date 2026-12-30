# Database editor

How to rate a new record from public facts: [Database formulas](DATABASE_FORMULAS.md).

Shows and changes the ships, submarines, aircraft, weapons, sensors and land bases of the game.

## Starting it

- In the game: **Database Editor** in the start window, or **Maintenance > Database Editor** (Ctrl+Shift+D).
- By itself, from the game's folder: `./build/harpoon_database` (`build\harpoon_database.exe` on Windows).

It is the same window. It changes the database on this computer; a game in progress keeps the data it started with, and the next game uses the new data. When you join a game on another computer, that computer's database counts.

## The window

| Part | What it does |
| --- | --- |
| Left | The groups, as in the annexes of Harpoon. Red means that something in it has a problem. |
| Middle | A table of the group. Search, choose an era ([GR-071](../rules/GR-071-eras-and-wwii-ships.md)) or a country, or show only what is changed or has problems. **All fields** adds sources, notes and reference data. Click a heading to sort. |
| Right | All fields of one record. **Go To** opens the weapon, sensor or aircraft an entry names, **Back** returns, and **Used By** lists the records and scenarios that need it. |

Double-click a value to change it, in the table or on the right. Fields with fixed choices offer a list, and weapons and sensors are chosen by name. A value that breaks a rule is refused with the reason. A record that is still incomplete is shown in red and is not saved until it is right.

Blue values are not saved yet. **Save** (Ctrl+S) writes them; Ctrl+Z and Ctrl+Y undo and redo.

In the table, Ctrl+C and Ctrl+V copy and paste blocks of cells, also from and to a spreadsheet. One copied value fills all selected cells. Delete empties them.

## Pictures

The **Picture** tab shows the picture that the Contact Report has for the record ([GR-077](../rules/GR-077-battle-sounds-and-contact-pictures.md)) and the path of its file. Type another path or use **Choose...** to take a picture of your own: PNG, JPG or WebP, from anywhere on this computer. **Use Default** gives it up again: then the picture that comes with the game is shown, if there is one. A new record can have a picture as soon as it is saved.

A change here is kept at once and is not undone with Ctrl+Z. It does not make the record yours: which record has which picture is in `player/images/index.csv`. The file is not copied, so keep it where it is. Put it in `player/images/` first if you want to pass the folder on. Sensors have no pictures.

## Ships of a class

Select a ship and choose **Duplicate** (Ctrl+D). Each line becomes a ship of its own with its own file: give each a name, hull number and year. *Year* and *Era* are for finding it. Afterwards each can be changed by itself. *In service year* is the one the damage rules use (GR-027).

Copies made here get their own ID. A file copied by hand has the ID of the original: the editor marks both, and the game uses neither until one has another ID.

## CSV

**Export Table as CSV** writes the records in the table with all their fields. Change the file in a spreadsheet and save it as *CSV UTF-8*, then use **Import CSV**.

- Records are found by their ID. A line without an ID becomes a new record: copy a line and empty its ID to copy a ship.
- Columns and records that are not in the file stay as they are, so a file may hold just the ID and one field. Nothing is ever deleted.
- An empty cell takes the value away.
- Lists of values are separated with semicolons. Lists of entries, such as the weapons of a ship, are JSON text in one cell.
- A line with a problem is left out and named in the report. The rest waits as unsaved changes, and one Undo takes it all back.

## Without a window

```sh
harpoon_database check                     # every record against its schema
harpoon_database export weapons guns.csv   # ships, aircraft, weapons, sensors or facilities
harpoon_database export all csv/           # one file for each kind
harpoon_database import --dry-run guns.csv # says what would change
harpoon_database import guns.csv           # writes nothing if any line has a problem
```

`--data-root=FOLDER` uses the database in another folder. The exit code is 0 when all is well.

## Files

- Each record is one JSON file. Saving writes only the records that were changed, and never over a file that something else changed in the meantime.
- A file that cannot be read is left out, by the game as well. Only a scenario that needs its record does not start, and says which file is at fault.
- The rules for each field are in `database/schemas/`. A field added there appears in the editor by itself.
- A record that something still uses cannot be deleted, and neither can one that comes with the game.

## Your records and the game's

The game's own files are never changed. What you save goes to `player/database/`:

- A new record or a copy is yours. Its number starts at 999500000, so it never meets a number of the game.
- When you change a record that comes with the game, your version is saved there and takes its place, in every scenario. **Restore Original** gives it up again. The help text of a changed field shows the game's own value.
- Your names are in italics, and **My records** shows only those.

Your version replaces the whole record. If a later version of the game corrects that record, you see the correction only after **Restore Original**.

Give a scenario that uses your records to somebody together with the files from `player/database/`. In a game with others, the records of the computer that runs the server count, and its log says how many are its own. A saved game made before you changed a record it uses may no longer resume.

## Maintaining the game's own records

`harpoon_database --game-files` opens the records in `database/` themselves, and the commands above take the same option. New records then get the next number of `database/id_registry.json`. The number of a deleted record is not used again. Commit the changes afterwards: `build_and_run` does not update while there are uncommitted ones.
