> **Branch policy:** This document is maintained on the `version-2.4` branch only. All code, rules, tests, and documentation changes must target `version-2.4`. Follow [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# GR-010 — Multiplayer state and presentation boundaries

Version 2.4 development; protocol 6. No change to the five-event game loop
or authored game-model assumptions.

- Join is explicitly accepted or rejected on reliable channel 1. A transport
  connection alone is not authorization. Side selection is still unauthenticated.
- World snapshots on channel 0 contain the header and actual track records,
  maximum 512. The visible count describes the same viewer's filtered records,
  never hidden entities. Own records are ordered first; if they exceed the cap,
  some still cannot fit. Client warns when any visible records are omitted.
- An omitted record in a truncated snapshot is not evidence of contact loss.
  History loss/fade processing resumes when a complete snapshot arrives.
- Limits: 32 connected peers, 128 received events per tick, 512 staged orders.
  Queue overflow is rejected and logged; there is no per-order acknowledgment.
- Side-event history retains 256 entries per side and a client reports any
  gap in sequence numbers, including initial backlog truncation. Discarded
  messages cannot be recovered.
- Scenario initialization resets session-local histories. Live reload is not
  supported. Existing client and server must be rebuilt together.
- Track records still use packed native layouts and legacy units. This is not
  a portable serialization scheme or completed SI migration. Large fragmented
  snapshots require real-network tests before declaring scalability accepted.
