# GR-062 — Repeatable games

**Date:** 2026-12-27  
**Status:** Implemented  
**Source:** Harpoon-MP design decision

## Decision

Each game has one random seed. The same scenario, seed and orders, given at the same game times, produce the same events, movements, damage and contact handles.

- The server picks a new seed for every game and writes it to its log. `--seed=NUMBER` chooses one.
- The seed decides the flags of neutral ships ([GR-031](GR-031-neutral-nationality.md)) and the handles by which players know contacts.
- Detection, hits and damage never used the seed. They are drawn from who does what to whom, and when, so they already repeat.
- Players are not told the seed: with it, someone could work out the handles of contacts.

## Limits

- The server does not record orders yet, so a played game cannot be played back from a file. That needs stored orders (#15).
- Repeats are tested on one computer. Different processors or compilers may round differently.

Code: `Simulation::use_seed` in `shared/sim_core.hpp`. Tests: `tests/test_repeatable.cpp`.
