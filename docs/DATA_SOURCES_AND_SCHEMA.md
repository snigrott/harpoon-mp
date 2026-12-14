# Harpoon MP 2.1 — Data Sources, Field Inventory, and Abbreviated Schema

**Status:** Reference and mapping notes; not a native CMO schema specification.  
**Applies to:** `version-2.1`  
**Purpose:** Record which external sources support the data fields we intend to use, what the reference implementation actually queries, and the provisional domain schema Harpoon MP 2.1 should consume.

## 1. Data-source policy

Harpoon MP 2.1 consumes the project owner's assembled structured records. Those records were compiled by reverse-engineering and merging online CMO-related sources. They are **not** a verified export from a local CMO installation, and the project does not currently have a verified `DB3000.db3` file.

Keep these information classes separate:

1. **Source facts:** values and identifiers copied from a cited source or supplied record.
2. **Harpoon rule inputs and calculations:** values used by a documented Harpoon rule or a Harpoon MP implementation of one.
3. **Simulation approximations:** deliberate simplifications where source/rule detail is absent or beyond the selected fidelity.

Never present a derived value as a source fact. Preserve source IDs, variants, relationships, units, URLs/references, and per-field provenance/confidence/conflict notes whenever supplied. Unknown or conflicting values stay unknown or conflicting; do not fill them by guesswork.

## 2. Sources consulted

### 2.1 CMO DB Inspector

Repository: [yiyuezhuo/cmo_db_inspector](https://github.com/yiyuezhuo/cmo_db_inspector)

Relevant implementation files inspected:

- [sensor.py](https://github.com/yiyuezhuo/cmo_db_inspector/blob/master/cmo_db_inspector/sensor.py) — reads `DataSensor`, sensor role/type/generation, capabilities, frequency, and code relationships.
- [aircraft.py](https://github.com/yiyuezhuo/cmo_db_inspector/blob/master/cmo_db_inspector/aircraft.py) — reads aircraft core data, signatures, propulsion performance, loadouts, sensors, communications, and codes.
- [selector.py](https://github.com/yiyuezhuo/cmo_db_inspector/blob/master/cmo_db_inspector/selector.py) — shows the inspector's supported Aircraft and Sensor selectors.
- [radar_equation.py](https://github.com/yiyuezhuo/cmo_db_inspector/blob/master/cmo_db_inspector/radar_equation.py) and [radar_equation_tab.py](https://github.com/yiyuezhuo/cmo_db_inspector/blob/master/cmo_db_inspector/radar_equation_tab.py) — implement an explicitly approximate radar-range calculation.
- [README](https://github.com/yiyuezhuo/cmo_db_inspector) — explains the tool's goals, assumptions, and requirement for a user-supplied CMO database folder.

**What this source establishes:** The listed tables, columns, and joins are used by this particular inspector against a real CMO database supplied at runtime. It is useful evidence for those queried fields and relationships.

**What it does not establish:** It is not a complete CMO database schema or authoritative definition of every table. The inspector dynamically reads all columns for raw `DataSensor` and `DataAircraft` views using `PRAGMA table_info`; therefore its source alone does not enumerate every column in those tables. Its selector currently supports Aircraft and Sensor, not the full ship, mount, magazine, or weapon data model.

### 2.2 CMO DB request template — sensor

[CMO DB Requests: New Sensor issue template](https://github.com/PygmalionOfCyprus/cmo-db-requests/blob/main/.github/ISSUE_TEMPLATE/21_NEW-SENSOR.yml)

This is a community CMO database request template, useful for field semantics and expected evidence. It is not a database DDL dump.

Important semantic guidance:

- Sensor **Range** is instrumented range, not a guaranteed detection range. Detection performance notes (for example, range against a stated target RCS) belong in comments or separately sourced performance data.
- Horizontal and vertical arcs describe coverage limitations.
- Frequency entries can have lower and upper bounds in Hz.
- Scan interval describes how often a radar scans a section of sky; the template gives rotating-radar RPM as a way to derive it.
- Target altitude distinguishes AGL and ASL.
- Radar fields include beamwidth, system noise, processing gain/loss, peak power, pulse width, blind time, and PRF.
- Sonar fields include source level, pulse length, and towed-array/VDS characteristics.
- Requests are expected to include sources; unsupported data may be changed or discarded.

### 2.3 Harpoon rules and project-owned assembled data

The latest accessible Harpoon V rules and official errata remain the gameplay authority, subject to recording the exact printing/errata actually consulted. This document does not assert that the CMO sources define Harpoon rules.

The project owner's supplied JSON/structured records remain the immediate data contract. The exact supplied format and each record's field inventory must be captured from the actual supplied files before an importer is finalized.

## 3. Inspector-confirmed sensor field inventory

The inspector's primary sensor query explicitly selects these `DataSensor` fields:

| Field | Use / meaning in inspector | Evidence status |
|---|---|---|
| `ID` | Sensor record identifier and relationship key | Queried directly |
| `Name`, `Comments` | Display and notes | Queried directly |
| `Type` | Joined through `EnumSensorType` | Queried directly |
| `Role` | Joined through `EnumSensorRole` | Queried directly |
| `Generation` | Joined through `EnumSensorGeneration` | Queried directly |
| `RangeMin`, `RangeMax` | Instrumented range limits | Queried directly; not detection guarantee |
| `AltitudeMin`, `AltitudeMax` | Target altitude limits | Queried directly |
| `AltitudeMin_ASL`, `AltitudeMax_ASL` | ASL altitude limits | Queried directly |
| `ScanInterval` | Scan timing | Queried directly |
| `ResolutionRange`, `ResolutionHeight`, `ResolutionAngle` | Sensor resolution | Queried directly |
| `DirectionFindingAccuracy` | Direction-finding accuracy | Queried directly |
| `MaxContactsAir`, `MaxContactsSurface`, `MaxContactsSubmarine` | Contact capacity by domain | Queried directly |
| `RadarHorizontalBeamwidth`, `RadarVerticalBeamwidth` | Radar beamwidth | Queried directly |
| `RadarSystemNoiseLevel` | Radar system noise | Queried directly |
| `RadarProcessingGainLoss` | Radar processing gain/loss | Queried directly |
| `RadarPeakPower` | Radar peak power | Queried directly |
| `RadarPulseWidth` | Radar pulse width | Queried directly |
| `RadarBlindTime` | Radar blind time | Queried directly |
| `RadarPRF` | Pulse repetition frequency | Queried directly |

Other sensor-related tables and joins explicitly used:

| Table | Fields / relationship observed | Purpose |
|---|---|---|
| `EnumSensorType` | `DataSensor.Type` → enum `ID` | Sensor type description |
| `EnumSensorRole` | `DataSensor.Role` → enum `ID` | Sensor role description |
| `EnumSensorGeneration` | `DataSensor.Generation` → enum `ID` | Generation description |
| `DataSensorCapabilities` | `ID` links to sensor; `CodeID` links to capability enum | Capability membership |
| `EnumSensorCapability` | `DataSensorCapabilities.CodeID` → `ID` | Capability description |
| `DataSensorFrequencySearchAndTrack` | `ID` links to sensor; `Frequency` links to frequency enum | Search/track frequency membership |
| `EnumSensorFrequency` | `Frequency` → `ID`; `Description` used by inspector | Frequency band/description |
| `DataSensorCodes` | `ID` links to sensor; `CodeID` links to code enum | Sensor code membership |
| `EnumSensorCode` | `DataSensorCodes.CodeID` → `ID` | Code description |

The inspector selects the minimum parsed frequency from the sensor's frequency descriptions for its radar calculation. That is the inspector author's choice, not a general rule that Harpoon MP must use the lowest frequency.

### Radar calculation caveat

The inspector's radar equation is an experimental approximation, not evidence of CMO's internal detection algorithm and not a Harpoon rule. It uses peak power, frequency, target RCS, beamwidth-derived antenna gain, PRF-limited range, and correction terms for noise and processing gain/loss. Its README states an assumed minimum detectable power of (10^{-15}) W. Treat all of those assumptions as that project's model choices.

Harpoon MP must not silently adopt this equation as authoritative. Any future use must be isolated as a named approximation, parameterized, tested, and documented separately from source values and Harpoon rules.

## 4. Inspector-confirmed aircraft family

The inspector's aircraft view explicitly queries these `DataAircraft` fields:

- Identity/display: `ID`, `Name`, `Comments`
- Classification: aircraft type via `EnumAircraftType`; operator country via `EnumOperatorCountry`
- Service: `YearCommissioned`
- Performance/dimensions: `Agility`, `ClimbRate`, `Length`, `Span`, `Height`, `WeightEmpty`, `WeightMax`
- Durability: `DamagePoints`

Additional relationships queried:

| Table | Fields / relationship observed |
|---|---|
| `DataAircraftSignatures` | `Type` → `EnumSignatureType.ID`; selects `Description`, `Front`, `Side`, `Rear`, `Top` |
| `DataAircraftPropulsion` | `ComponentID` links aircraft propulsion component |
| `DataPropulsionPerformance` | Selects `AltitudeBand`, `Throttle`, `Speed`, `AltitudeMin`, `AltitudeMax`, `Consumption` |
| `DataAircraftLoadouts` | Joins to `DataLoadout` |
| `DataAircraftSensors` | Joins to `DataSensor` |
| `DataAircraftComms` | Joins to `DataComm` |
| `DataAircraftCodes` | Joins to `EnumAircraftCode` |

The inspector's selector and aircraft implementation demonstrate an Aircraft family. They do **not** prove that ship records use identical fields or relationship tables. Keep aircraft and ship platform families distinct until the supplied data and reliable source evidence justify a shared abstraction.

## 5. Abbreviated Harpoon MP 2.1 domain schema

This is a **logical, abbreviated domain model** for the fields and relationships the project expects to preserve or use. It is not a transcription of CMO's native schema and does not assert that every listed entity is already present in the owner's files or implemented in code.

### Core records

| Entity | Abbreviated fields | Notes |
|---|---|---|
| `Platform` | `source_id`, `source_name`, `variant`, `platform_family`, `name`, `operator`, `commissioned_year`, `decommissioned_year`, `length`, `beam/span`, `height`, `displacement/weight`, `max_speed`, `damage_points`, `source_refs` | Logical platform concept. Ship and aircraft retain family-specific fields. |
| `SensorDefinition` | `source_id`, `name`, `comments`, `type`, `role`, `generation`, `range_min/max`, `altitude_min/max`, `scan_interval`, `resolution`, `DF_accuracy`, `contact_limits`, `radar_parameters`, `sonar_parameters`, `capabilities`, `frequencies`, `codes` | Sensor/equipment definition, not a fitted instance. |
| `WeaponDefinition` | `source_id`, `name`, `type`, `generation`, `dimensions`, `weight`, `warhead_ref`, `propulsion_ref`, `sensor_refs`, `comm_refs`, `range_by_target_domain`, `speed`, `altitude_limits`, `flight_time`, `CEP/PoK` | Keep source performance separate from Harpoon-derived engagement values. |
| `MountDefinition` | `source_id`, `name`, `capacity/limits`, `weapon_refs` | A mount is a physical/functional installation point. |
| `MagazineDefinition` | `source_id`, `name`, `capacity`, `weapon_refs` | A magazine is storage; not interchangeable with mount capacity. |
| `WarheadDefinition` | `source_id`, `type`, `weight`, `effect/characteristics` | Only retain fields present in supplied sources. |
| `PropulsionDefinition` | `source_id`, `type`, `performance_points` | Performance may be altitude/throttle dependent. |
| `CommDefinition` | `source_id`, `name`, `type`, `frequency/capabilities` | Communications equipment definition. |
| `SignatureSet` | `source_id`, `signature_type`, `front`, `side`, `rear`, `top` | Preserve signature type and aspect; do not assume all platforms have the same signature dimensions. |

### Relationships and installed instances

| Relationship / instance | Abbreviated contents | Constraint |
|---|---|---|
| `PlatformSensorFit` | `platform_ref`, `sensor_ref`, optional `quantity/location/notes` | Installed fit references a reusable definition. |
| `PlatformMountFit` | `platform_ref`, `mount_ref`, `location/quantity` | Mount installation is separate from weapons loaded. |
| `PlatformMagazineFit` | `platform_ref`, `magazine_ref`, `location/capacity` | Magazine installation is separate from current inventory. |
| `MountWeaponLoad` | `mount_fit_ref`, `weapon_ref`, `loaded_quantity` | Do not merge with magazine stock. |
| `MagazineWeaponStock` | `magazine_fit_ref`, `weapon_ref`, `quantity` | Preserve quantity and source context. |
| `PlatformPropulsionFit` | `platform_ref`, `propulsion_ref`, optional `component_id` | Preserve source component identity. |
| `PlatformSignature` | `platform_ref`, `signature_ref` | Keep aspect and signature category. |
| `PlatformCommFit` | `platform_ref`, `comm_ref` | Installed communications fit. |
| `WeaponWarhead`, `WeaponSensor`, `WeaponComm` | weapon-to-component references | Preserve supported relationships without assuming every weapon has each component. |
| `SensorCapability`, `SensorFrequency`, `SensorCode` | sensor-to-enum/reference relationships | Multi-valued relationships, not single scalar fields. |

### Provenance metadata

For every imported source record and, where possible, every field, retain:

- `source_system` / source database identity (when known)
- `source_record_id`
- `source_url` or citation/reference
- `source_field` (when mapped from a differently named field)
- `observed_value` and `unit`
- `confidence/status` (for example confirmed, inferred, conflicting, unknown)
- `variant_scope`
- `notes` and conflict resolution history

Do not collapse multiple source observations into one value without retaining the evidence and the chosen resolution.

## 6. Mapping and interpretation rules

1. **Instrumented range is not detection range.** Preserve source range fields as instrumented limits. Detection must be calculated by a separate sensor/target/rules model.
2. **Sensor type and role matter.** Do not treat every radar as a universal air-and-surface search sensor.
3. **Frequency is multi-valued.** Preserve all frequency entries and bounds. Do not discard them because one external tool chooses a single representative frequency for its approximation.
4. **Arcs and sectors require source verification.** Do not assume string/sector encodings or convert labels such as port/starboard beam/quarter sectors until the supplied record format and source semantics are inspected.
5. **Equipment definitions differ from installed fits.** A sensor or weapon definition is not itself proof that a platform carries it.
6. **Mounts and magazines are distinct.** Mount capacity, mounted/ready weapons, and magazine inventory must remain separate.
7. **Aircraft and ships are not interchangeable schema families.** Reuse logical concepts only behind an explicit mapping layer.
8. **No invented native DDL.** The abbreviated schema above is a project domain model, not a claim about CMO's physical tables.
9. **No hidden-truth leakage.** Source data and scenario truth must not be exposed to a side through observations that its sensors/rules have not justified.

## 7. Evidence and implementation status

| Area | Current evidence | Status for 2.1 |
|---|---|---|
| Sensor core fields | Explicitly selected in inspector source | Reference-confirmed; owner-data mapping still pending |
| Sensor type/role/generation enums | Explicit inspector joins | Reference-confirmed; map actual supplied values |
| Sensor capability/frequency/code relationships | Explicit inspector queries | Reference-confirmed; map actual supplied values |
| Aircraft core/signature/propulsion relationships | Explicit inspector queries | Reference-confirmed for aircraft family |
| Ship core schema and ship fit relationships | Two supplied ship JSON records inspected | Sample structure documented; broader dataset and semantics still require validation |
| Weapon/mount/magazine/warhead schema | Supplied weapon lookup and ship fit relationships inspected | 14 weapon definitions resolve; independent mount/magazine catalogs not supplied |
| Detection range model | Inspector's experimental radar equation plus CMO request-template semantics | Not authoritative; implement only as separately documented approximation or rules-derived behavior |
| Exact owner JSON/structured input contract | Must be recovered from actual supplied files | Pending; do not finalize importer before inspection |

## 8. Next validation work

- [x] Inspect the three supplied sample records/files and document their observed keys, nesting, types, identifiers, and relationships.
- [x] Create the initial field-by-field mapping matrix for Perry Long Hull (source record ID 2104), Krivak I / Project 1135 (source record ID 1842), and all 14 referenced weapon definitions.
- [ ] Validate unit conventions and per-field provenance against the complete assembled dataset; the supplied samples do not contain explicit units or per-field citations.
- Mark each field as source-confirmed, mapped, derived, conflicting, missing, or not used.
- Add validation for duplicate IDs, unresolved references, variant mismatches, units, and inconsistent mount/magazine quantities.
- Only then finalize the importer and runtime domain structs.

## 9. Source links

- CMO DB Inspector repository: https://github.com/yiyuezhuo/cmo_db_inspector
- Inspector sensor implementation: https://github.com/yiyuezhuo/cmo_db_inspector/blob/master/cmo_db_inspector/sensor.py
- Inspector aircraft implementation: https://github.com/yiyuezhuo/cmo_db_inspector/blob/master/cmo_db_inspector/aircraft.py
- Inspector selector: https://github.com/yiyuezhuo/cmo_db_inspector/blob/master/cmo_db_inspector/selector.py
- Inspector radar approximation: https://github.com/yiyuezhuo/cmo_db_inspector/blob/master/cmo_db_inspector/radar_equation.py
- CMO DB new sensor request template: https://github.com/PygmalionOfCyprus/cmo-db-requests/blob/main/.github/ISSUE_TEMPLATE/21_NEW-SENSOR.yml


## 10. Owner-supplied sample mapping

The actual supplied sample structure and the initial field-by-field mapping are documented in [OWNER_DATA_TO_HARPOON_MAPPING.md](OWNER_DATA_TO_HARPOON_MAPPING.md). It covers Perry Long Hull (2104), Krivak I / Project 1135 (1842), and the 14 weapon definitions referenced by those platforms.

Important limits discovered during inspection:

- Platform records contain installed sensor and mount fits, not complete sensor or mount definitions.
- Magazine records are embedded fits; no separate magazine definition catalog was supplied.
- All referenced weapon IDs resolve in the supplied weapon lookup.
- Source units and per-field provenance are not embedded in the supplied sample JSON.
- Fit `MaxRange` must not be mapped directly to a detection radius; preserve the source value and use the CMO reference semantics that distinguish instrumented range from detection performance.
- Current Harpoon runtime structs remain simplified. The server now loads the normalized ship, weapon, sensor, and installed-fit catalogs from SQLite, but those source records do not yet drive sensor detection or mount-aware weapon employment. The mapping document identifies fields that must remain source-only until units and rules mappings are verified.


The first code increment is intentionally a focused import subset, not a complete source-schema mirror. See [OWNER_DATA_TO_HARPOON_MAPPING.md](OWNER_DATA_TO_HARPOON_MAPPING.md) section 11 for the exact fields imported and the fields intentionally deferred. The normalized SQLite database is now the runtime source catalog. The server opens `database/harpoon.db3` by default and loads source ships, weapons, and sensor definitions into typed C++ catalogs; selected source fields are normalized into SQLite; the original JSON remains the external input to the builder. Installed sensor fits, mount instances/loads, and magazine stock remain separate relationships. The `scenario_runtime` view applies platform identity and DamagePoints while a separate `harpoon_runtime_profiles` table preserves temporary combat tuning. The sensor and weapon catalogs are loaded but do not yet drive combat behavior. Unit-sensitive source values remain unconverted.


## 11. SQLite starter database

The starter database schema, table purposes, import counts, regeneration command, and runtime-loading boundary are documented in [`database/README.md`](../database/README.md). The database is a Harpoon MP logical schema informed by the CMO attribute/relationship concepts reviewed in this project; it is not a native DB3000 schema. Its initial source set is Perry 2104, Krivak I 1842, and 14 weapon definitions. The Krivak JSON fixture is reconstructed from the owner-provided record details and must be compared with the original source file. The database builder validates foreign-key references and keeps installed fits, mount loads, and magazine stock distinct.
