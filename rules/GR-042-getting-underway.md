# GR-042 — Getting underway from harbour

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Branch:** `version-2.5`
**Rules:** Harpoon V 3.6.

A scenario can start a ship, or a surfaced submarine, in port with its engines shut down. Set **Engines** in the scenario editor, or `engine_readiness` in the file:

- `cold_iron`: it cannot move until the engines are ready.
- `inport_steaming`: one boiler is lit. It can move at once, at up to a quarter of its top speed. Steam and nuclear ships only.
- `ready`: the default. Use it for a ship at anchor or on a buoy, with speed 0.

Any order to move starts the engines. The client shows the time left. Stopping again does not start the wait over.

| Size class | Gas turbine, diesel and others | Steam |
|---|---|---|
| A, B | 1D10 / 2 turns | 2D6 × 10 minutes |
| C, D | 1D10 / 3 turns | 2D6 / 2 × 10 minutes |
| E to G | 1D10 / 4 turns | 2D6 / 3 × 10 minutes |

A turn is three minutes. Nuclear ships take twice the steam time. In-port steaming halves it. Fractions are kept.

## Limitations

- The rulebook gives times only to size class E. F and G use the same.
- Everything else works normally in port, including radar and weapons.
- The computer gets a ship underway as soon as it has an order for it. It does not wait for an alarm.
- Neutral ships without a player get no orders, so they stay in port.
- There are no harbours on the map. A ship in port is a ship that is not moving.
