# GR-068 — Turn summaries by e-mail

**Date:** 2026-12-27  
**Status:** Implemented; not yet tried with a real mail provider  
**Source:** Project decision (asked for with #15); not a Harpoon V rule

## Decision

In a game played in turns ([GR-065](GR-065-turns-and-deadlines.md)), a side can get an e-mail each time the game stops to plan: the turn's messages, the state of its units, and how long it has to plan.

It is in two parts, so that mail can never slow down or change the game:

1. **The server** adds one line for each side that has had a player to `player/games/<game>.turns.jsonl`, beside the game file. It only reads the simulation (`shared/turn_report.hpp`).
2. **`tools/turn_mail.py`** reads that file and sends the mail. It is a program of its own and needs only Python 3.

- **A side gets only its own messages and units.** The server's log is not used, because it knows about both sides.
- Only what is in the player's log is told ([GR-070](GR-070-player-log.md)). At most 200 messages are given; the e-mail says how many are missing.
- **By default only sides with nobody connected** when the turn ends get mail (`when = always` changes that).
- Nothing is sent twice, also after the server or the mail program starts again. If the mail server cannot be reached, it is tried again every minute. If the program is stopped at the very moment of sending, a mail can come twice.
- `--dry-run FOLDER` writes the e-mails to files and sends nothing. `--test SIDE` sends one test e-mail.

## Privacy

- Addresses are in `player/mail.ini`, which git ignores. The password is only read from an environment variable.
- The password and the mail are only sent encrypted, unless the mail server is on the same computer.
- The players of a side do not see each other's addresses.
- With `--dry-run`, and in the file itself, the summaries of **all** sides can be read by whoever runs the server.

## Limits

- Addresses belong to sides, not to player names. Orders cannot be given by e-mail.
- Games without turns send nothing.
- The Windows installer does not include Python.

Tests: `tests/test_turn_report.cpp` (each summary holds what the side was told in that turn), `tests/test_turn_mail.py` (against a mail server of its own; nothing leaves the computer).
