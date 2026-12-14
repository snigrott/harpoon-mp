# Harpoon MP 2.1 database

The generated starter SQLite database is written to `database/harpoon.db3` (the binary is provided as a separate generated artifact; regenerate it locally with the command below if it is absent from a checkout). The schema is a small
Harpoon MP domain model informed by the CMO attribute/relationship concepts
documented in `docs/DATA_SOURCES_AND_SCHEMA.md`. It is **not** a native CMO
DB3000 database and does not claim DB3000 physical-schema compatibility.

## Tables

- `ships`: source platform identity, classification/operator IDs, service years, supplied maximum speed, and DamagePoints.
- `weapons`: 14 supplied weapon definitions, including target-domain range
  fields, speed, guidance, aggregate warhead damage.
- `weapon_warheads`: normalized weapon-to-warhead rows.
- `sensors`: unique sensor IDs and the names/roles present in the supplied
  platform fit records. The supplied files do not contain full sensor definitions.
- `ship_sensors`: installed sensor component, per-fit label/role, supplied
  MaxRange, and original arc string.
- `ship_mounts` and `mount_weapon_loads`: installed mount instances and their
  ready/mounted weapon quantities.
- `ship_magazines` and `magazine_weapon_stock`: magazine stock kept separate
  from mounted loads.
- `scenario_slots`: starter scenario assignment (Perry = BLUE, Krivak = RED).
- `harpoon_runtime_profiles`: temporary game-tuning values retained from the
  existing Harpoon MP test scenario while the mount-aware weapon/sensor runtime
  is built. These are not source platform/equipment attributes.
- `scenario_runtime`: compatibility view consumed by the current simulation
  startup path; it joins source ship identity/DamagePoints to the temporary
  scenario profile.

Source units are not explicit in the supplied JSON. The builder stores raw
values without unit conversion. Sensor fit `MaxRange` is not a detection range.

## Starter data

The database contains:

| Data | Count |
|---|---:|
| Ships | 2 |
| Weapons | 14 |
| Unique sensor IDs | 14 |
| Installed sensor fits | 15 |
| Installed mount instances | 16 |
| Mount weapon-load rows | 19 |
| Magazine records | 4 |
| Magazine stock rows | 4 |
| Weapon-warhead rows | 10 |

Perry (2104) is assigned BLUE and Krivak I (1842) RED. Repeated sensor/mount
IDs with different ComponentIDs remain distinct installed instances. Mount
loads and magazine stock are separate.

## Rebuilding the database

The build script uses only Python's standard library:

```sh
python3 database/build_database.py \
  --ships /path/to/oliver_hazard_perry_ffg7.json \
          database/source/krivak_i_project_1135.json \
  --weapons /path/to/ship_weapons_lookup.json
```

The two ship arguments are positional: BLUE first, RED second. The generated
file defaults to `database/harpoon.db3`; use `--output` to choose another path.

The Krivak JSON in `database/source` is the focused source fixture assembled
from the owner-provided record in the project conversation. The Perry and
weapon lookup are the owner's original files; pass their local paths to the
builder rather than duplicating them in this repository.

## Program startup

From the repository root:

```sh
build/sim_server
```

The server opens `database/harpoon.db3` automatically. An alternate SQLite
file can be supplied as the only argument:

```sh
build/sim_server /path/to/harpoon.db3
```

At startup, the simulation loads source platform records, all weapon
definitions, and unique sensor definitions into typed catalogs. Installed
sensor fits, mounts, weapon loads, and magazine stocks remain available on the
platform records for the next runtime integration step.

The current combat engine still uses the separate transitional
`harpoon_runtime_profiles` values for its two-slot weapon/gun behavior and
generic detection placeholders. The source sensor/equipment catalog is loaded,
but it does not yet control detection, fire-control, weapon selection, or
ammunition. That is the next implementation increment.
