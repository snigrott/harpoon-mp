-- Harpoon MP 2.2
-- Master reference schema: surface ships and their surface-combat systems.
-- SQLite 3.35+
--
-- This database is static reference data. The game must open it read-only.
-- Scenario/runtime state belongs in the scenario database, never here.
-- Unknown required simulation values are NULL; zero means a known zero.
--
-- Source IDs are retained as primary keys within each entity table. source_system
-- records the originating catalogue (CMO by default); numeric IDs are not globally
-- unique across entity types. A second source with colliding IDs needs a separate
-- import namespace or a future surrogate-key migration.
-- Enable foreign keys on EVERY connection:
--   PRAGMA foreign_keys = ON;
--
-- Distances: ship dimensions=m; radar/missile ranges=NM;
-- gun ranges=yd; torpedo ranges=kyd; maneuvering distances=yd.
-- Speeds=knots. Weapon penetration and armor are Harpoon rating values,
-- not physical lengths; compare only values expressed on the same rule scale.
-- Convert physical distances centrally in the reference-data loader.

PRAGMA foreign_keys = ON;

CREATE TABLE ships (
    ship_id                 INTEGER PRIMARY KEY,
    source_system           TEXT NOT NULL DEFAULT 'CMO',
    name                    TEXT NOT NULL,
    hull_number             TEXT,
    class_name              TEXT,
    ship_type               TEXT,
    operator_country        TEXT,
    commissioned_year       INTEGER,
    decommissioned_year     INTEGER,

    displacement_standard_t INTEGER CHECK (displacement_standard_t IS NULL OR displacement_standard_t >= 0),
    displacement_full_t     INTEGER CHECK (displacement_full_t IS NULL OR displacement_full_t >= 0),
    length_m                REAL CHECK (length_m IS NULL OR length_m >= 0),
    beam_m                  REAL CHECK (beam_m IS NULL OR beam_m >= 0),
    draft_m                 REAL CHECK (draft_m IS NULL OR draft_m >= 0),

    propulsion              TEXT,
    max_speed_kts           REAL CHECK (max_speed_kts IS NULL OR max_speed_kts >= 0),
    damage_points           INTEGER CHECK (damage_points IS NULL OR damage_points > 0),
    source_damage_points    REAL CHECK (source_damage_points IS NULL OR source_damage_points >= 0),
    belt_armor              INTEGER CHECK (belt_armor IS NULL OR belt_armor >= 0),
    deck_armor              INTEGER CHECK (deck_armor IS NULL OR deck_armor >= 0),

    radar_target_class      TEXT CHECK (
        radar_target_class IS NULL OR
        radar_target_class IN ('large', 'medium', 'small', 'very_small', 'stealthy')
    ),

    notes                   TEXT,
    UNIQUE(name, hull_number)
);

-- Prevent duplicate records for a ship whose hull number is unknown.
CREATE UNIQUE INDEX idx_ships_name_without_hull
    ON ships(name) WHERE hull_number IS NULL;

CREATE TABLE ship_maneuvering (
    ship_id                         INTEGER PRIMARY KEY
                                    REFERENCES ships(ship_id) ON DELETE CASCADE,
    standard_turn_rate_deg_min      REAL CHECK (standard_turn_rate_deg_min IS NULL OR standard_turn_rate_deg_min >= 0),
    hard_turn_rate_deg_min          REAL CHECK (hard_turn_rate_deg_min IS NULL OR hard_turn_rate_deg_min >= 0),
    standard_turn_advance_yd         REAL CHECK (standard_turn_advance_yd IS NULL OR standard_turn_advance_yd >= 0),
    hard_turn_advance_yd             REAL CHECK (hard_turn_advance_yd IS NULL OR hard_turn_advance_yd >= 0),
    speed_loss_per_45_deg_kts       REAL CHECK (speed_loss_per_45_deg_kts IS NULL OR speed_loss_per_45_deg_kts >= 0),
    acceleration_to_75_percent_max_min REAL CHECK (acceleration_to_75_percent_max_min IS NULL OR acceleration_to_75_percent_max_min >= 0),
    acceleration_over_75_percent_max_min REAL CHECK (acceleration_over_75_percent_max_min IS NULL OR acceleration_over_75_percent_max_min >= 0),
    deceleration_kts_min            REAL CHECK (deceleration_kts_min IS NULL OR deceleration_kts_min >= 0),
    restricted_turn                 INTEGER CHECK (restricted_turn IS NULL OR restricted_turn IN (0,1)),
    single_prop                     INTEGER CHECK (single_prop IS NULL OR single_prop IN (0,1)),
    notes                           TEXT
);

-- One row per Harpoon damage threshold. speed_percent is the remaining fraction
-- of the ship's undamaged maximum speed. The provisional calculated curve is
-- 100, 75, 50, 25, 0, 0 at 0, 25, 50, 75, 90, 100 percent damage.
-- Apply database/seed_doyle_damage.sql to populate missing/unknown curve rows.
-- The runtime loader rejects an incomplete six-threshold ship record.
CREATE TABLE ship_damage_effects (
    ship_id         INTEGER NOT NULL
                    REFERENCES ships(ship_id) ON DELETE CASCADE,
    damage_percent  INTEGER NOT NULL CHECK (damage_percent IN (0,25,50,75,90,100)),
    speed_percent   REAL CHECK (speed_percent IS NULL OR (speed_percent >= 0 AND speed_percent <= 100)),
    source_system   TEXT NOT NULL DEFAULT 'Harpoon V',
    source_reference TEXT,
    notes           TEXT,
    PRIMARY KEY (ship_id, damage_percent)
);

CREATE TABLE radars (
    radar_id            INTEGER PRIMARY KEY,
    source_system       TEXT NOT NULL DEFAULT 'CMO',
    name                TEXT NOT NULL UNIQUE,
    function            TEXT,
    generation          INTEGER CHECK (generation IS NULL OR generation >= 0),
    range_large_nm      REAL CHECK (range_large_nm IS NULL OR range_large_nm >= 0),
    range_medium_nm     REAL CHECK (range_medium_nm IS NULL OR range_medium_nm >= 0),
    range_small_nm      REAL CHECK (range_small_nm IS NULL OR range_small_nm >= 0),
    range_very_small_nm REAL CHECK (range_very_small_nm IS NULL OR range_very_small_nm >= 0),
    range_stealthy_nm   REAL CHECK (range_stealthy_nm IS NULL OR range_stealthy_nm >= 0),
    source_max_range_nm REAL CHECK (source_max_range_nm IS NULL OR source_max_range_nm >= 0),
    notes               TEXT
);

CREATE TABLE ship_radars (
    ship_radar_id   INTEGER PRIMARY KEY,
    ship_id         INTEGER NOT NULL REFERENCES ships(ship_id) ON DELETE CASCADE,
    radar_id        INTEGER NOT NULL REFERENCES radars(radar_id) ON DELETE RESTRICT,
    quantity        INTEGER CHECK (quantity IS NULL OR quantity > 0),
    firing_arc      TEXT,
    source_system   TEXT NOT NULL DEFAULT 'CMO',
    source_component_id TEXT,
    notes           TEXT,
    UNIQUE(ship_id, radar_id)
);
CREATE INDEX idx_ship_radars_radar ON ship_radars(radar_id);

CREATE TABLE esm_systems (
    esm_id               INTEGER PRIMARY KEY,
    source_system        TEXT NOT NULL DEFAULT 'CMO',
    name                 TEXT NOT NULL UNIQUE,
    generation           INTEGER CHECK (generation IS NULL OR generation >= 0),
    frequency_bands      TEXT,
    bearing_accuracy_deg REAL CHECK (bearing_accuracy_deg IS NULL OR bearing_accuracy_deg >= 0),
    notes                TEXT
);

CREATE TABLE ship_esm (
    ship_esm_id INTEGER PRIMARY KEY,
    ship_id     INTEGER NOT NULL REFERENCES ships(ship_id) ON DELETE CASCADE,
    esm_id      INTEGER NOT NULL REFERENCES esm_systems(esm_id) ON DELETE RESTRICT,
    quantity    INTEGER CHECK (quantity IS NULL OR quantity > 0),
    firing_arc  TEXT,
    source_system TEXT NOT NULL DEFAULT 'CMO',
    source_component_id TEXT,
    notes       TEXT,
    UNIQUE(ship_id, esm_id)
);
CREATE INDEX idx_ship_esm_esm ON ship_esm(esm_id);

CREATE TABLE missiles (
    missile_id          INTEGER PRIMARY KEY,
    source_system       TEXT NOT NULL DEFAULT 'CMO',
    name                TEXT NOT NULL UNIQUE,
    guidance_type       TEXT,
    seeker_type         TEXT,
    seeker_generation   INTEGER CHECK (seeker_generation IS NULL OR seeker_generation >= 0),
    speed_kts           REAL CHECK (speed_kts IS NULL OR speed_kts >= 0),
    minimum_range_nm    REAL CHECK (minimum_range_nm IS NULL OR minimum_range_nm >= 0),
    maximum_range_nm    REAL CHECK (maximum_range_nm IS NULL OR maximum_range_nm >= 0),
    warhead_damage      REAL CHECK (warhead_damage IS NULL OR warhead_damage >= 0),
    armor_penetration   REAL CHECK (armor_penetration IS NULL OR armor_penetration >= 0),
    notes               TEXT
);

CREATE TABLE launchers (
    launcher_id INTEGER PRIMARY KEY,
    source_system TEXT NOT NULL DEFAULT 'CMO',
    name        TEXT NOT NULL UNIQUE,
    launcher_type TEXT,
    capacity    INTEGER CHECK (capacity IS NULL OR capacity >= 0),
    reloadable  INTEGER CHECK (reloadable IS NULL OR reloadable IN (0,1)),
    notes       TEXT
);

CREATE TABLE launcher_missiles (
    launcher_id INTEGER NOT NULL REFERENCES launchers(launcher_id) ON DELETE CASCADE,
    missile_id  INTEGER NOT NULL REFERENCES missiles(missile_id) ON DELETE RESTRICT,
    PRIMARY KEY (launcher_id, missile_id)
);

CREATE TABLE ship_launchers (
    ship_launcher_id INTEGER PRIMARY KEY,
    source_system    TEXT NOT NULL DEFAULT 'CMO',
    source_component_id TEXT,
    ship_id          INTEGER NOT NULL REFERENCES ships(ship_id) ON DELETE CASCADE,
    launcher_id      INTEGER NOT NULL REFERENCES launchers(launcher_id) ON DELETE RESTRICT,
    mount_count      INTEGER CHECK (mount_count IS NULL OR mount_count > 0),
    firing_arc       TEXT,
    cells_per_mount  INTEGER CHECK (cells_per_mount IS NULL OR cells_per_mount >= 0),
    notes            TEXT,
    UNIQUE(ship_id, launcher_id, firing_arc),
    UNIQUE(ship_launcher_id, launcher_id)
);
CREATE UNIQUE INDEX idx_ship_launchers_null_arc
    ON ship_launchers(ship_id, launcher_id) WHERE firing_arc IS NULL;
CREATE INDEX idx_ship_launchers_launcher ON ship_launchers(launcher_id);

CREATE TABLE guns (
    gun_id           INTEGER PRIMARY KEY,
    source_system    TEXT NOT NULL DEFAULT 'CMO',
    name             TEXT NOT NULL UNIQUE,
    caliber_mm       REAL CHECK (caliber_mm IS NULL OR caliber_mm >= 0),
    barrels          INTEGER CHECK (barrels IS NULL OR barrels > 0),
    rate_of_fire_rpm REAL CHECK (rate_of_fire_rpm IS NULL OR rate_of_fire_rpm >= 0),
    notes            TEXT
);

-- Penetration is recorded by range band because gun penetration may vary by range.
CREATE TABLE gun_ammunition (
    ammunition_id       INTEGER PRIMARY KEY,
    source_system       TEXT NOT NULL DEFAULT 'CMO',
    gun_id              INTEGER NOT NULL REFERENCES guns(gun_id) ON DELETE CASCADE,
    name                TEXT NOT NULL,
    range_short_yd      REAL CHECK (range_short_yd IS NULL OR range_short_yd >= 0),
    range_medium_yd     REAL CHECK (range_medium_yd IS NULL OR range_medium_yd >= 0),
    range_long_yd       REAL CHECK (range_long_yd IS NULL OR range_long_yd >= 0),
    penetration_short   REAL CHECK (penetration_short IS NULL OR penetration_short >= 0),
    penetration_medium  REAL CHECK (penetration_medium IS NULL OR penetration_medium >= 0),
    penetration_long    REAL CHECK (penetration_long IS NULL OR penetration_long >= 0),
    damage              REAL CHECK (damage IS NULL OR damage >= 0),
    notes               TEXT,
    UNIQUE(gun_id, name)
);

CREATE TABLE ship_guns (
    ship_gun_id INTEGER PRIMARY KEY,
    source_system TEXT NOT NULL DEFAULT 'CMO',
    source_component_id TEXT,
    ship_id     INTEGER NOT NULL REFERENCES ships(ship_id) ON DELETE CASCADE,
    gun_id      INTEGER NOT NULL REFERENCES guns(gun_id) ON DELETE RESTRICT,
    mount_count INTEGER CHECK (mount_count IS NULL OR mount_count > 0),
    firing_arc  TEXT,
    notes       TEXT,
    UNIQUE(ship_id, gun_id, firing_arc)
);
CREATE UNIQUE INDEX idx_ship_guns_null_arc
    ON ship_guns(ship_id, gun_id) WHERE firing_arc IS NULL;
CREATE INDEX idx_ship_guns_gun ON ship_guns(gun_id);

CREATE TABLE ship_gun_ammunition (
    ship_gun_id   INTEGER NOT NULL REFERENCES ship_guns(ship_gun_id) ON DELETE CASCADE,
    ammunition_id INTEGER NOT NULL REFERENCES gun_ammunition(ammunition_id) ON DELETE RESTRICT,
    rounds        INTEGER CHECK (rounds IS NULL OR rounds >= 0),
    mount_rounds  INTEGER CHECK (mount_rounds IS NULL OR mount_rounds >= 0),
    ready_service_rounds INTEGER CHECK (ready_service_rounds IS NULL OR ready_service_rounds >= 0),
    CHECK (rounds IS NULL OR mount_rounds IS NULL OR ready_service_rounds IS NULL OR
           rounds = mount_rounds + ready_service_rounds),
    PRIMARY KEY (ship_gun_id, ammunition_id)
);
CREATE INDEX idx_ship_gun_ammunition_ammunition
    ON ship_gun_ammunition(ammunition_id);

-- Surface-capable torpedo reference data. Runtime ammunition expenditure is
-- stored in the scenario database, not here.
CREATE TABLE torpedoes (
    torpedo_id          INTEGER PRIMARY KEY,
    source_system       TEXT NOT NULL DEFAULT 'CMO',
    name                TEXT NOT NULL UNIQUE,
    diameter_mm         REAL CHECK (diameter_mm IS NULL OR diameter_mm > 0),
    guidance_type       TEXT,
    generation          INTEGER CHECK (generation IS NULL OR generation >= 0),
    damage_vs_surface   REAL CHECK (damage_vs_surface IS NULL OR damage_vs_surface >= 0),
    armor_penetration   REAL CHECK (armor_penetration IS NULL OR armor_penetration >= 0),
    notes               TEXT
);

-- Range is in thousands of yards (kyd); speeds are knots.
-- speed_mode supports a single-speed torpedo or high/low selectable modes.
CREATE TABLE torpedo_performance (
    torpedo_id  INTEGER NOT NULL REFERENCES torpedoes(torpedo_id) ON DELETE CASCADE,
    speed_mode  TEXT NOT NULL CHECK (speed_mode IN ('single','high','low')),
    speed_kts   REAL CHECK (speed_kts IS NULL OR speed_kts >= 0),
    range_kyd   REAL CHECK (range_kyd IS NULL OR range_kyd >= 0),
    PRIMARY KEY (torpedo_id, speed_mode)
);

CREATE TABLE launcher_torpedoes (
    launcher_id INTEGER NOT NULL REFERENCES launchers(launcher_id) ON DELETE CASCADE,
    torpedo_id  INTEGER NOT NULL REFERENCES torpedoes(torpedo_id) ON DELETE RESTRICT,
    PRIMARY KEY (launcher_id, torpedo_id)
);

-- Reference load assigned to an installed ship launcher, not current ammo.
CREATE TABLE ship_launcher_torpedoes (
    ship_launcher_id INTEGER NOT NULL,
    launcher_id      INTEGER NOT NULL,
    torpedo_id       INTEGER NOT NULL,
    rounds           INTEGER CHECK (rounds IS NULL OR rounds >= 0),
    PRIMARY KEY (ship_launcher_id, torpedo_id),
    FOREIGN KEY (ship_launcher_id, launcher_id)
        REFERENCES ship_launchers(ship_launcher_id, launcher_id) ON DELETE CASCADE,
    FOREIGN KEY (launcher_id, torpedo_id)
        REFERENCES launcher_torpedoes(launcher_id, torpedo_id) ON DELETE RESTRICT
);
CREATE INDEX idx_ship_launcher_torpedoes_torpedo
    ON ship_launcher_torpedoes(torpedo_id);

-- Missile compatibility is distinct from the reference load actually carried.
-- These rows preserve a ship installation's normal missile load.
CREATE TABLE ship_launcher_missiles (
    ship_launcher_id INTEGER NOT NULL,
    launcher_id      INTEGER NOT NULL,
    missile_id       INTEGER NOT NULL,
    rounds           INTEGER CHECK (rounds IS NULL OR rounds >= 0),
    PRIMARY KEY (ship_launcher_id, missile_id),
    FOREIGN KEY (ship_launcher_id, launcher_id)
        REFERENCES ship_launchers(ship_launcher_id, launcher_id) ON DELETE CASCADE,
    FOREIGN KEY (launcher_id, missile_id)
        REFERENCES launcher_missiles(launcher_id, missile_id) ON DELETE RESTRICT
);
CREATE INDEX idx_ship_launcher_missiles_missile
    ON ship_launcher_missiles(missile_id);

-- Critical-hit tables and installed-equipment condition are scenario/runtime
-- rules state. They are intentionally not duplicated in this master catalog.

-- The application must validate that each ship has exactly one row for each
-- required damage threshold and that every required speed_percent is known.
