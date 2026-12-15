# Harpoon MP 2.2 Development Plan

## Goal

Deliver a reproducible, buildable Harpoon MP 2.2 application for macOS and Debian Linux using JSON scenario and reference data.

## Current architecture

- [x] JSON scenario file under `scenarios/`.
- [x] Ship definitions under `database/ships/` keyed by `ship_id`.
- [x] Weapon definitions under `database/weapons/`.
- [x] JSON schemas under `database/schemas/`.
- [x] Server loads scenario JSON directly.
- [x] Scenario units resolve their ship definitions from the JSON ship catalog.
- [x] Scenario navigation and EMCON state are loaded from JSON.
- [x] CMake builds the server without a relational database dependency.
