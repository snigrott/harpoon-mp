# Harpoon MP 2.1 — Owner Data to Harpoon Field Mapping

**Status:** Initial mapping completed against the three supplied sample files/records.  
**Branch:** `version-2.1`  
**Scope:** Perry Long Hull (platform 2104), Krivak I / Project 1135 (platform 1842), and the supplied weapon lookup JSON.  
**Authority policy:** CMO-informed attribute definitions and semantics are the reference for source attributes where verified. The owner's JSON is the immediate data input and contains values assembled from online sources; it is not a verified CMO database export. Harpoon V rules govern game effects. Harpoon MP implementation choices remain a separate layer.

## 1. Purpose and governing separation

The import pipeline must preserve three distinct things:

1. **Source record:** the owner's supplied values, identifiers, nesting, and relationships, without silent correction or unit conversion.
2. **CMO reference meaning:** the attribute definition/semantics used to understand a field, but only where supported by the inspected CMO references.
3. **Harpoon runtime value:** the subset mapped into a Harpoon domain model or a rules calculation. A runtime field must not overwrite the source value.

A field can be preserved without being used by the current simulation. A field can also be used as a rules input without being identical to the final game effect.

## 2. Supplied sample inventory

### Platform records

| Record | Source ID | Top-level name | Sensor fits | Mount fits | Mount weapon-load entries | Magazines | Magazine stock entries | Aircraft facilities | Speed bands | Signatures | Comms |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Perry Long Hull | 2104 | FFG 7 Oliver Hazard Perry [Long Hull] | 7 | 6 | 8 | 2 | 2 | 1 | 4 | 4 | 3 |
| Krivak I | 1842 | SKR Project 1135 Burevestnik [Krivak I] | 8 | 10 | 11 | 2 | 2 | 0 (empty array) | 4 | 4 | 2 |

### Weapon lookup

The third file is a JSON object keyed by weapon ID. It contains 14 definitions. Every weapon ID referenced by either supplied platform record resolves to a definition in this file.

- Perry weapon IDs: 1410, 1490, 1820, 1912, 2210, 2501, 2504.
- Krivak weapon IDs: 1350, 1705, 1760, 2265, 2310, 2540, 2542.
- The lookup object's key agrees with the nested record's `ID` for the supplied entries.

The numeric identifier is meaningful only within its entity namespace. For example, Perry's SensorID 1410 and WeaponID 1410 are different records, not a collision.

## 3. Actual input shape

### Platform object

The two platform objects share these top-level keys:

- Identity/classification: `ID`, `Name`, `Comments`, `Category`, `Type`, `OperatorCountry`, `OperatorService`
- Service dates: `YearCommissioned`, `YearDecommissioned`
- Hull/performance: `Length`, `Beam`, `Draft`, `DisplacementEmpty`, `DisplacementStandard`, `DisplacementFull`, `Crew`, `MaxSpeed`, `MaxSeaState`
- Protection/durability: `ArmorBelt`, `ArmorDeck`, `ArmorBridge`, `ArmorCIC`, `ArmorEngineering`, `DamagePoints`
- Decision-cycle values: `OODADetectionCycle`, `OODATargetingCycle`, `OODAEvasiveCycle`
- Other attributes: `PhysicalSizeCode`, `Hypothetical`, `Cost`
- Nested collections/objects: `Sensors`, `Mounts`, `Magazines`, `AircraftFacilities`, `Propulsion`, `Signatures`, `CommsDatalinks`

The platform sample demonstrates the shape of these two ship variants only. It does not establish that all platform families or all records contain every key.

### Sensor fit object

Observed keys: `ComponentID`, `SensorID`, `Name`, `Role`, `MaxRange`, `Arc`.

This is an **installed sensor fit** embedded in a platform record. It is not a complete sensor definition: the sample does not provide the sensor's full CMO-style type, generation, frequency, scan interval, altitude limits, radar/sonar parameters, capabilities, or codes.

### Mount fit object and load

Observed mount keys: `ComponentID`, `MountID`, `Name`, `Arc`, `Weapons`.

Each `Weapons` child has `WeaponID`, `Name`, `Quantity`. The mount ID identifies the reusable mount definition; ComponentID distinguishes an installed instance in that platform's mount collection. The nested weapon rows are mount loads, not magazine inventory.

### Magazine fit and stock

Observed keys: `MagazineID`, `Name`, `Weapons`; each weapon child has `WeaponID`, `Name`, `Quantity`.

The supplied platform records do not show a separate magazine ComponentID, location, capacity, or detailed magazine definition. Do not invent them.

### Other platform components

- `AircraftFacilities`: `FacilityID`, `Name`, `Capacity`, `MaxAircraftSize`; Krivak explicitly supplies an empty array.
- `Propulsion`: `EngineID`, `Name`, `SpeedBands`; each speed band has `Throttle`, `Speed`, `FuelConsumption`.
- `Signatures`: `Type`, `Front`, `Side`, `Rear`; the supplied ship records do not include a `Top` value.
- `CommsDatalinks`: `CommID`, `Name`.

### Weapon definition

Observed top-level keys:

`ID`, `Name`, `Comments`, `Type`, `Generation`, `Length`, `Span`, `Diameter`, `Weight`, `BurnoutWeight`, `CruiseAltitude`, `CEPSurface`, `CEPLand`, `AirPoK`, `SurfacePoK`, `LandPoK`, `SubsurfacePoK`, `MaxRangeAir`, `MinRangeAir`, `MaxRangeSurface`, `MinRangeSurface`, `MaxRangeLand`, `MinRangeLand`, `MaxRangeSubsurface`, `MinRangeSubsurface` (where present), `MaxFlightTime`, `MaxSpeed`, `Guidance`, `Warheads`, `Sensors`, `Datalinks`.

Child records:
- Warhead: `WarheadID`, `Name`, `DamagePoints`, `NumberOfWarheads`, `Type`.
- Weapon seeker/sensor association: `SensorID`, `Name`, `Role`, `MaxRange`.
- Weapon datalink association: `CommID`, `Name`.

Empty child arrays are meaningful supplied data and must remain distinguishable from absent or null fields.

## 4. Field mapping matrix

Status terms:
- **Preserve + map:** source field is retained and has a direct logical destination.
- **Preserve; runtime pending:** preserve now; no correct existing runtime field or rules mapping is available yet.
- **Preserve only:** retain source value; do not use as a simulation effect without a separate rule.
- **Derived separately:** calculate in a separate Harpoon rules/model layer, never by overwriting the source field.
- **Unverified:** field meaning/unit/encoding needs source evidence before conversion or use.

### Platform fields

| Supplied field(s) | Logical destination | Current Harpoon 2.1 treatment |
|---|---|---|
| `ID` | Platform source identity | Preserve as `source_id`; do not replace with runtime Entity ID. |
| `Name`, `Comments` | Display name, source notes | Preserve; map `Name` to platform display identity. |
| `Category`, `Type`, `OperatorCountry`, `OperatorService` | Classification/operator references | Preserve numeric IDs and add enum resolution only when matching lookup definitions are supplied. |
| `YearCommissioned`, `YearDecommissioned` | Service period | Preserve; no current Entity field. |
| `Length`, `Beam`, `Draft` | Hull dimensions | Preserve; no current Entity field. Units are not declared in the JSON. |
| `DisplacementEmpty`, `DisplacementStandard`, `DisplacementFull` | Displacement profile | Preserve all three separately; do not collapse to one value. Unit not declared in JSON. |
| `Crew`, `MaxSeaState` | Platform characteristics | Preserve; runtime/rules use pending. |
| `MaxSpeed` | Platform maximum speed | Candidate mapping to `Entity.max_speed_kts` only after source unit is verified. Existing runtime field is knots; raw JSON does not declare units. |
| `ArmorBelt`, `ArmorDeck`, `ArmorBridge`, `ArmorCIC`, `ArmorEngineering` | Compartment/protection values | Preserve by compartment; no direct current runtime representation. Do not average or sum. |
| `DamagePoints` | Platform damage capacity | Candidate mapping to `Entity.max_dp` after confirming identical DP semantics. Preserve the source number separately. |
| `OODADetectionCycle`, `OODATargetingCycle`, `OODAEvasiveCycle` | Decision-cycle inputs | Preserve separately; no current runtime field. Unit/interpretation needs confirmation before scheduling. |
| `PhysicalSizeCode` | Physical-size classification | Preserve code; resolve only against the matching enum source. |
| `Hypothetical` | Record status | Preserve boolean; scenario eligibility is a separate policy. |
| `Cost` | Cost metadata | Preserve; not a combat simulation input. Currency/year basis is not supplied. |

### Sensor fits

| Supplied field | Logical destination | Mapping rule |
|---|---|---|
| `ComponentID` | Installed sensor instance identity | Preserve within the platform's Sensors collection; not globally unique. |
| `SensorID` | Sensor definition reference | Preserve as a typed sensor ID. Definition catalog is not included in the three files. |
| `Name`, `Role` | Fit display/denormalized labels | Preserve exactly; do not treat these as a substitute for full sensor definition fields. |
| `MaxRange` | Installed sensor's supplied range attribute | Preserve as supplied. CMO sensor reference semantics distinguish instrumented range from guaranteed detection range; do **not** map this directly to `Entity.radar_range_nm` or an ESM detection radius. |
| `Arc` | Fit coverage restriction | Preserve original string. Do not parse or normalize sector codes until their encoding is verified. |

The CMO-inspector sensor attributes (type, role, generation, min/max instrumented range, altitude limits, scan interval, resolution, contact limits, radar/sonar parameters, capabilities, frequencies, and codes) remain the reference inventory for a future full sensor-definition import. Most are not present in these platform fit objects.

### Mounts, mount loads, and magazines

| Supplied field | Logical destination | Mapping rule |
|---|---|---|
| Mount `ComponentID` | Installed mount instance ID | Preserve per platform mount collection. |
| Mount `MountID` | Mount definition reference | Preserve typed ID; no independent mount-definition catalog supplied. |
| Mount `Name`, `Arc` | Fit label and coverage | Preserve verbatim; arc interpretation pending. |
| Mount child `WeaponID` | Weapon definition reference | Resolve against weapon lookup by ID. |
| Mount child `Quantity` | `MountWeaponLoad.loaded_quantity` | Preserve as mounted/ready load for that instance; do not add to magazine quantity. |
| `MagazineID`, `Name` | Magazine definition/fit reference and label | Preserve; no independent magazine catalog or installation location supplied. |
| Magazine child `WeaponID` | Weapon definition reference | Resolve against weapon lookup. |
| Magazine child `Quantity` | `MagazineWeaponStock.quantity` | Preserve as magazine stock, separate from mount load. |

The current Entity model has generic ammo counters, not mount-specific loadouts and magazine inventories. These source quantities must not be squeezed into one counter until the runtime inventory model can represent their distinct locations and roles.

### Propulsion, signatures, facilities, and communications

| Supplied field(s) | Logical destination | Mapping rule |
|---|---|---|
| Propulsion `EngineID`, `Name` | Propulsion definition/reference | Preserve; no independent engine catalog supplied. |
| Speed band `Throttle`, `Speed`, `FuelConsumption` | Propulsion performance point | Preserve each band as a separate point. Do not infer endurance without fuel capacity and consumption units. |
| Signature `Type`, `Front`, `Side`, `Rear` | Typed aspect signature | Preserve all values by signature type and aspect. Do not combine radar, visual, IR, and acoustic signatures. |
| Facility `FacilityID`, `Name`, `Capacity`, `MaxAircraftSize` | Aircraft facility fit | Preserve; no current runtime representation. Empty array means none listed in this record. |
| Comms `CommID`, `Name` | Installed communications/datalink fit | Preserve; no independent communications definition catalog supplied. |

### Weapon fields

| Supplied field(s) | Logical destination | Mapping rule |
|---|---|---|
| `ID`, `Name`, `Comments` | Weapon source identity and descriptive data | Preserve; resolve platform references by typed WeaponID. |
| `Type`, `Generation` | Weapon classification | Preserve enum/code values; resolve only with matching enum definitions. |
| `Length`, `Span`, `Diameter`, `Weight`, `BurnoutWeight` | Physical characteristics | Preserve raw values; units are not declared in this JSON. |
| `CruiseAltitude` | Flight profile attribute | Preserve; unit and datum need confirmation before use. |
| `CEPSurface`, `CEPLand` | Accuracy attributes | Preserve; do not infer other CEP domains. |
| `AirPoK`, `SurfacePoK`, `LandPoK`, `SubsurfacePoK` | Probability-of-kill attributes by target domain | Preserve independently; do not convert to hit probability or damage without a Harpoon rule mapping. |
| `MinRange*`, `MaxRange*` | Range envelope by target domain | Preserve each domain separately. Do not treat as a guaranteed detection range or a complete release solution. |
| `MaxFlightTime`, `MaxSpeed`, `Guidance` | Weapon flight/guidance attributes | Preserve; units and detailed guidance behavior require validation before runtime use. |
| `Warheads[]` | Weapon-warhead relationship | Preserve each warhead ID, name, damage value, count, and type. |
| `Sensors[]` | Weapon seeker/sensor relationship | Preserve as seeker associations, not platform-installed sensors. |
| `Datalinks[]` | Weapon communications relationship | Preserve as weapon datalink associations, not platform comm fits. |

The CMO reference inventory for weapon fields must be verified independently before claiming every JSON weapon field has a one-to-one CMO attribute. The current supplied weapon file is the immediate source structure; the CMO inspector reviewed to date does not implement a weapon inspector.

## 5. Mapping into the current C++ runtime

The current `shared/sim_core.hpp` `Entity` is a compact scenario entity, not yet a data-driven platform/equipment model. It currently contains:

- Platform-ish values: `name`, `max_speed_kts`, `base_max_speed_kts`, `dp`, `max_dp`.
- Generic sensor placeholders: `radar_active`, `radar_range_nm`, `esm_range_nm`.
- Fixed gun fields: `gun_name`, `gun_range_nm`, `gun_damage_dp`, `gun_reload_sec`, `gun_ammo`.
- Two generic missile slots: `weapon_name`, `weapon_range_nm`, `weapon_speed_kts`, `weapon_damage_dp`, `ammo`, plus `alt_weapon_*` and `alt_ammo`.
- A separate `chaff_count` counter.

The SQLite `platforms` table and its seed rows in `Simulation::load_scenario()` are also hard-coded around one generic radar range, one ESM range, one primary weapon, and a small number of legacy sample values. The loader does not currently import the supplied nested JSON.

### Safe first mapping

- Platform name → `Entity.name` (subject to expanding the current 32-byte display buffer or retaining a separate full source name).
- Platform maximum speed → `max_speed_kts` only after confirming the source unit is knots.
- Platform damage points → `max_dp` only after confirming source DP semantics match the runtime's damage-point scale.
- Weapon identity and selected weapon attributes → future `WeaponDefinition`; do not map all weapons into the current primary/alternate slots.
- Sensor fits → future `SensorFit` records; do not set the current generic radar/ESM detection ranges from fit `MaxRange`.
- Mount and magazine child quantities → separate load and stock records; do not sum them into `ammo`.
- Weapon warhead damage points → retain as source warhead data; do not directly assign to `weapon_damage_dp` without a Harpoon damage rule.

All other source fields remain available in the imported source model even when not currently consumed by simulation.

## 6. Sample-specific integrity observations

These are data observations, not automatic corrections:

1. **All 14 referenced weapon definitions resolve.** The Perry and Krivak weapon references are covered by the third file.
2. **Repeated sensor definition:** Krivak SensorID 1240 appears in two distinct installed fits (ComponentID 3 and 4). Preserve both.
3. **Repeated mount definitions:** Krivak MountIDs 1082, 1215, 1520, and 1645 each occur in two installed fits with distinct ComponentIDs. Preserve each instance and its own arc/load.
4. **Perry torpedo tubes:** MountID 1610 occurs twice with separate ComponentIDs and port/starboard arcs. Preserve both installations.
5. **Arc duplicate:** Krivak's second Osa-M mount has source Arc string `"PS2, SB2, PMA2, SMA2"`; the first Osa-M mount has `"PB1, SB1, PS1, SB1"`, where `SB1` is repeated. Preserve and flag; do not silently repair.
6. **Empty collections:** Krivak `AircraftFacilities: []` and weapon definitions with empty `Warheads`, `Sensors`, or `Datalinks` must remain empty arrays, not be changed to null or omitted.
7. **Same numeric ID in different domains:** Perry SensorID 1410 and WeaponID 1410 are separate typed references. IDs must be namespaced by record type.
8. **Denormalized labels:** Fit-level names/roles duplicate human-readable labels alongside IDs. Preserve them for auditing, but resolve identity through typed IDs rather than string matching.
9. **No provenance fields in the sample objects:** The records do not carry per-field URLs, citations, confidence, conflict notes, or explicit units. The importer must not invent those metadata. The data pipeline should support sidecar provenance when supplied later.
10. **No independent catalogs supplied for sensors, mounts, magazines, propulsion, facilities, or comms.** The sample only contains fit-level details and references. Their full definitions cannot be reconstructed from these three files.

## 7. Import contract and validation requirements

The builder reads the supplied JSON structure and writes only the selected normalized fields to SQLite. Original JSON files remain external source inputs; the database does not duplicate the full source payload. Source IDs, relationships, and selected raw numeric values are preserved without unit conversion.

Minimum validation:
- Parse numeric JSON object keys and confirm they match each weapon object's `ID`.
- Enforce typed ID namespaces (PlatformID, SensorID, MountID, WeaponID, MagazineID, WarheadID, CommID, EngineID, FacilityID).
- Resolve every platform mount-load and magazine-stock WeaponID against the weapon lookup; report unresolved references.
- Preserve ComponentID as collection-scoped installed-instance identity; do not assume global uniqueness.
- Preserve array order and empty arrays.
- Report duplicate sector tokens without rewriting the original arc.
- Validate that platform and weapon references are not accidentally joined across ID namespaces.
- Record unknown units and unresolved enum codes as validation warnings, not guessed conversions.
- Keep mount load and magazine stock separate.
- Keep source payload, normalized source values, and Harpoon-derived runtime values separate.

## 8. Next implementation sequence

1. Add an importer/source-record layer that loads these exact JSON structures and preserves the raw source payload.
2. Add typed domain records for platforms, sensor fits, mount fits, mount weapon loads, magazine stocks, propulsion performance, signatures, comm fits, weapon definitions, warheads, weapon seeker associations, and weapon datalink associations.
3. Add referential-integrity and source-shape tests using these two platforms and all 14 weapons.
4. Only after import validation, design the Harpoon rules adapter that maps supported source attributes to runtime fields and calculates game effects separately.
5. Expand the sensor/equipment runtime so multiple fitted systems can be represented; retire the single generic range placeholders only after equivalent behavior is implemented and tested.

## 9. Known limits

- This mapping covers two supplied ship records and one weapon lookup file, not the complete owner's dataset.
- Units are not explicit in the JSON snippets. Preserve raw values and do not convert until the dataset's unit convention is documented.
- The supplied platform records do not include full sensor definitions or independent mount/magazine definitions.
- The CMO inspector evidence available in the project currently confirms sensor and aircraft query fields/relationships, not the complete ship or weapon database schema.
- The current runtime does not yet have the data-driven records needed to consume these structures.
- No code import, runtime mapping, build, or test is claimed complete by this documentation change.

## 10. Related documentation

- [Data sources, reference fields, and abbreviated logical schema](DATA_SOURCES_AND_SCHEMA.md)
- [Harpoon MP 2.1 development plan](SENSOR_MODEL_IMPLEMENTATION_PLAN.md)


## 11. Implemented import subset (Harpoon MP 2.1)

The first importer is intentionally narrower than the full source mapping above. It is implemented in `shared/platform_import.hpp` and exposed through `harpoon::data::import_files()`.

Fields currently imported:
- Platform: `ID`, `Name`, `MaxSpeed`, `DamagePoints`.
- Installed sensor fits: `ComponentID`, `SensorID`, `Name`, `Role`, `MaxRange`, `Arc`.
- Installed mount fits: `ComponentID`, `MountID`, `Name`, `Arc`.
- Mount weapon loads: `WeaponID`, `Name`, `Quantity`.
- Magazine stock: `MagazineID`, `Name`, and each stock row's `WeaponID`, `Name`, `Quantity`.
- Weapon definition: `ID`, `Name`, `Type`, target-domain maximum ranges, `MaxSpeed`, `Guidance`, and aggregate warhead damage from `DamagePoints × NumberOfWarheads`.

The importer deliberately does not import hull dimensions, cost, service dates, armor, OODA cycles, signatures, propulsion, comms, facilities, full sensor definitions, or full mount/magazine definitions. They are not required by the current implementation increment.

The importer preserves mount and magazine quantities in separate structures. It resolves weapon references by typed WeaponID and reports unresolved references. It does not map sensor `MaxRange` to detection radius. It does not convert units or apply Harpoon rules.

The focused importer is used by `database/build_database.py` to create `database/harpoon.db3`. The server opens that database automatically and loads the source ship records, weapon definitions, and unique sensor definitions into typed runtime catalogs. Installed sensor fits, mount instances, mount weapon loads, and magazine stock are preserved in their separate relationships. `scenario_slots` assigns Perry (2104) to BLUE and Krivak (1842) to RED. The runtime applies source ship identity and DamagePoints through the `scenario_runtime` view. The separate `harpoon_runtime_profiles` table retains temporary game-tuning values for the current two-slot combat engine; those values are not presented as source data. Sensor `MaxRange` and weapon ranges/speeds remain source attributes until their units and Harpoon rules mappings are verified. Build/CTest execution has not yet been confirmed.


## 12. SQLite starter database

The starter normalized database is documented in [`database/README.md`](../database/README.md). It imports two ships, all 14 supplied weapon definitions, 14 unique sensor IDs, and the installed sensor/mount/magazine relationships. The database builder uses the owner's Perry and weapon JSON files plus the focused Krivak fixture in `database/source/`. The fixture must be checked against the original Krivak record before it is treated as canonical. The `scenario_runtime` view is a temporary compatibility adapter; the `harpoon_runtime_profiles` table keeps current Harpoon MP test tuning separate from source attributes. Automatic database catalog loading is implemented, but combat still uses the transitional profile until mount-aware weapon and sensor runtime work is completed.
