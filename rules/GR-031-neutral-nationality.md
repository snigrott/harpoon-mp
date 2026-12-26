# GR-031 — Nationality of neutral shipping

**Date:** 2026-12-25  
**Status:** Implemented; live acceptance pending  
**Source:** House rule.

Every neutral unit gets a random nationality when the scenario loads, so it differs from
game to game. The list is `config/neutral_nationalities.json`. A unit of any side can be
given a fixed one with `"nationality"` in the scenario.

Other sides learn it only with positive identification, which requires a confirmed
signature: the ship recognized by eye or by its sound. It appears in the Contact Report,
and for the player's own ship in Unit Status. It has no effect on play: relations
between sides, not flags, decide who is hostile ([GR-029](GR-029-doctrine.md)).
