# GR-063 — Saved games

**Date:** 2026-12-27  
**Status:** Implemented  
**Source:** Harpoon-MP design decision (#15)

## Decision

The server writes every game to a file as it is played. After a stop or a crash the game goes on from there.

- The file holds the scenario, the seed, every order a player sent, the length of every step and which sides had players. It does not hold positions or damage: by [GR-062](GR-062-repeatable-games.md) the same input gives the same game.
- Resuming plays all of it again through the ordinary simulation, computer players included. There is no second way of working out combat.
- Game time stands still while the server is off. Orders that had arrived but were not carried out are still waiting. Each side's messages keep their numbers.
- Once a minute of game time the file gets a check number for the whole state. If a resumed game does not match it, the server refuses to go on and leaves the file as it was. This happens when the program or its data have changed in a way that matters.
- A last line cut short by a crash is dropped.
- The start window lists them under **Saved Games**, with the game time and whether they can go on: **Resume Game** starts the server with the file. By hand: `--resume=GAME_FILE`.

## Limits

- The file contains the seed and both sides' orders. Do not give it to players during a game.
- Changing the time rate is not saved: a resumed game starts at real time.
- A long game takes a while to resume, because all of it is played again: about 6 seconds for each hour of a scenario with 150 units on a Mac.
- Files grow by about 0.7 MB for each hour at real time, more when time is sped up, and stay until somebody deletes them, for instance under **Saved Games**.
- A file belongs to one kind of computer and one network protocol. Another processor may round differently, and then the check refuses it.
- A power failure can lose the last seconds. A crash of the server cannot.

Code: `shared/game_journal.hpp`, `shared/saved_games.hpp`, `client/v2/StartWindow.cpp`. Tests: `tests/test_game_journal.cpp`.
