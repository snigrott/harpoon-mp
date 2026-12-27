# GR-067 — Player names

**Date:** 2026-12-27  
**Status:** Implemented; live acceptance pending  
**Source:** Project decision (asked for with #15); not a Harpoon V rule

## Decision

Every connected player has a name. It is entered in the start window, remembered on that computer, and can be changed during the game with **Game > Your Name…**. The browser client has a field for it.

- **Without a name** a player is called *Player 1*, *Player 2* and so on.
- **The same name twice:** the second player gets a number, as in *Anna (2)*. Someone who comes back after losing the connection keeps the name.
- **At most 24 bytes**, in any alphabet. Characters that could pass for part of the game's own messages, or hide or turn text, are left out.
- **Everybody sees** who plays which side, who joins and who leaves. The turn bar names who is not ready yet ([GR-065](GR-065-turns-and-deadlines.md)). The list of orders says who gave each one ([GR-066](GR-066-orders-given.md)), to their own side only.
- The names are in the server's log and in the game file.

## Limits

- **A name proves nothing.** There are no passwords: anybody can use any name and join any side.
- The game does not suggest the name of the computer's user, so nobody gives it away by mistake.

Code: `shared/player_name.hpp`, `name_player` in `server/main.cpp`. Tests: `tests/test_network_state.cpp`, `tests/test_order_log.cpp`.
