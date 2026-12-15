-- Harpoon MP 2.2
-- Master reference schema: surface ships only.
-- SQLite 3.35+
--
-- This database is static reference data. The game must open it read-only.
-- Scenario/runtime state belongs in the scenario database, never here.
-- Unknown required simulation values are NULL; zero means a known zero.
--
-- Enable foreign keys on every connection:
--   PRAGMA foreign_keys = ON;
--
-- Validation queries for missing required values are maintained separately
-- from the schema so incomplete reference records remain loadable for testing.

PRAGMA foreign_keys = ON;

CREATE TABLE ships (
    ship_id                 INTEGER PRIMARY KEY,
    name                    TEXT NOT NULL,
    hull_number             TEXT,
    class_name              TEXT,
    ship_type               TEXT,
    operator_country        TEXT,
    commissioned_year       INTEGER,
    decommissioned_year     INTEGER,

    displacement_standard_t INTEGER,
    displacement_full_t     INTEGER,
    length_m                REAL,
    beam_m                  REAL,
    draft_m                 REAL,

    propulsion              TEXT,
    max_speed_kts           REAL,
    damage_points           INTEGER,
    armor_rating            INTEGER,

    -- Harpoon surface-target size/signature category used by radar Annex J.
    radar_target_class       TEXT CHECK (
        radar_target_class IS NULL OR
        radar_target_class IN ('large', 'medium', 'small', 'very_small', 'stealthy')
    ),

    notes                   TEXT,
    UNIQUE(name, hull_number)
);

-- Harpoon ship maneuvering inputs. Values are nullable until verified.
CREATE TABLE ship_maneuvering (
    ship_id                     INTEGER PRIMARY KEY
                                REFERENCES ships(ship_id) ON DELETE CASCADE,
    standard_turn_rate_deg_min  REAL,
    hard_turn_rate_deg_min      REAL,
    standard_turn_advance_yd    REAL,
    hard_turn_advance_yd        REAL,
    speed_loss_per_45_deg_kts   REAL,
    acceleration_to_75_kts_min  REAL,
    acceleration_over_75_kts_min REAL,
    deceleration_kts_min        REAL,
    restricted_turn             INTEGER CHECK (restricted_turn IS NULL OR restricted_turn IN (0,1)),
    single_prop                 INTEGER CHECK (single_prop IS NULL OR single_prop IN (0,1)),
    notes                       TEXT
);

-- Speed degradation at the damage thresholds used by the ship damage model.
-- One row per threshold per ship; speed_percent is the remaining speed percentage.
CREATE TABLE ship_damage_effects (
    ship_id             INTEGER NOT NULL
                        REFERENCES ships(ship_id) ON DELETE CASCADE,
    damage_percent      INTEGER NOT NULL CHECK (damage_percent IN (0,25,50,75,90,100)),
    speed_percent       REAL,
    notes               TEXT,
    PRIMARY KEY (ship_id, damage_percent)
);

CREATE TABLE radars (
    radar_id                INTEGER PRIMARY KEY,
    name                    TEXT NOT NULL UNIQUE,
    function                TEXT,
    generation              INTEGER,
    range_large_nm          REAL,
    range_medium_nm         REAL,
    range_small_nm          REAL,
    range_very_small_nm     REAL,
    range_stealthy_nm       REAL,
    notes                   TEXT
);

CREATE TABLE ship_radars (
    ship_radar_id   INTEGER PRIMARY KEY,
    ship_id         INTEGER NOT NULL REFERENCES ships(ship_id) ON DELETE CASCADE,
    radar_id        INTEGER NOT NULL REFERENCES radars(radar_id),
    quantity        INTEGER,
    notes           TEXT,
    UNIQUE(ship_id, radar_id)
);

CREATE TABLE esm_systems (
    esm_id              INTEGER PRIMARY KEY,
    name                TEXT NOT NULL UNIQUE,
    generation          INTEGER,
    frequency_bands     TEXT,
    bearing_accuracy_deg REAL,
    notes               TEXT
);

CREATE TABLE ship_esm (
    ship_esm_id INTEGER PRIMARY KEY,
    ship_id     INTEGER NOT NULL REFERENCES ships(ship_id) ON DELETE CASCADE,
    esm_id      INTEGER NOT NULL REFERENCES esm_systems(esm_id),
    quantity    INTEGER,
    notes       TEXT,
    UNIQUE(ship_id, esm_id)
);

CREATE TABLE missiles (
    missile_id          INTEGER PRIMARY KEY,
    name                TEXT NOT NULL UNIQUE,
    guidance_type       TEXT,
    seeker_type         TEXT,
    seeker_generation   INTEGER,
    speed_kts           REAL,
    minimum_range_nm    REAL,
    maximum_range_nm    REAL,
    warhead_damage      REAL,
    notes               TEXT
);

-- A launcher is a physical launch system, separate from the missile it can fire.
CREATE TABLE launchers (
    launcher_id         INTEGER PRIMARY KEY,
    name                TEXT NOT NULL UNIQUE,
    launcher_type       TEXT,
    capacity            INTEGER,
    reloadable          INTEGER CHECK (reloadable IS NULL OR reloadable IN (0,1)),
    notes               TEXT
);

CREATE TABLE launcher_missiles (
    launcher_id INTEGER NOT NULL REFERENCES launchers(launcher_id) ON DELETE CASCADE,
    missile_id  INTEGER NOT NULL REFERENCES missiles(missile_id),
    PRIMARY KEY (launcher_id, missile_id)
);

CREATE TABLE ship_launchers (
    ship_launcher_id    INTEGER PRIMARY KEY,
    ship_id             INTEGER NOT NULL REFERENCES ships(ship_id) ON DELETE CASCADE,
    launcher_id         INTEGER NOT NULL REFERENCES launchers(launcher_id),
    mount_count         INTEGER,
    firing_arc          TEXT,
    cells_per_mount     INTEGER,
    notes               TEXT,
    UNIQUE(ship_id, launcher_id, firing_arc)
);

CREATE TABLE guns (
    gun_id          INTEGER PRIMARY KEY,
    name            TEXT NOT NULL UNIQUE,
    caliber_mm      REAL,
    barrels         INTEGER,
    rate_of_fire_rpm REAL,
    notes           TEXT
);

CREATE TABLE gun_ammunition (
    ammunition_id       INTEGER PRIMARY KEY,
    gun_id              INTEGER NOT NULL REFERENCES guns(gun_id) ON DELETE CASCADE,
    name                TEXT NOT NULL,
    range_short_yd      REAL,
    range_medium_yd     REAL,
    range_long_yd       REAL,
    penetration         REAL,
    damage              REAL,
    notes               TEXT,
    UNIQUE(gun_id, name)
);

CREATE TABLE ship_guns (
    ship_gun_id    INTEGER PRIMARY KEY,
    ship_id        INTEGER NOT NULL REFERENCES ships(ship_id) ON DELETE CASCADE,
    gun_id         INTEGER NOT NULL REFERENCES guns(gun_id),
    mount_count    INTEGER,
    firing_arc     TEXT,
    notes          TEXT,
    UNIQUE(ship_id, gun_id, firing_arc)
);

-- Ammunition carried for each fitted gun. rounds may be NULL if not yet known.
CREATE TABLE ship_gun_ammunition (
    ship_gun_id     INTEGER NOT NULL REFERENCES ship_guns(ship_gun_id) ON DELETE CASCADE,
    ammunition_id   INTEGER NOT NULL REFERENCES gun_ammunition(ammunition_id),
    rounds          INTEGER,
    PRIMARY KEY (ship_gun_id, ammunition_id)
);

-- Useful indexes for reference lookups.
CREATE INDEX idx_ships_name ON ships(name);
CREATE INDEX idx_ship_radars_ship ON ship_radars(ship_id);
CREATE INDEX idx_ship_esm_ship ON ship_esm(ship_id);
CREATE INDEX idx_ship_launchers_ship ON ship_launchers(ship_id);
CREATE INDEX idx_ship_guns_ship ON ship_guns(ship_id);

-- Example completeness checks (run by the application or validation script):
-- SELECT ship_id, name FROM ships WHERE max_speed_kts IS NULL OR damage_points IS NULL;
-- SELECT ship_id FROM ship_maneuvering
--   WHERE standard_turn_rate_deg_min IS NULL OR hard_turn_rate_deg_min IS NULL;
