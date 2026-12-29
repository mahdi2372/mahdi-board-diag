#pragma once

namespace mahdi::db {

inline constexpr const char* kInitialSchemaSql = R"SQL(
PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS manufacturers (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    name            TEXT NOT NULL UNIQUE,
    country         TEXT,
    created_at_utc  TEXT NOT NULL DEFAULT (datetime('now'))
);

INSERT OR IGNORE INTO manufacturers (name) VALUES
('Samsung'), ('Xiaomi'), ('Redmi'), ('POCO'),
('Vivo'), ('OPPO'), ('Realme'), ('OnePlus'), ('Generic / Other');

CREATE TABLE IF NOT EXISTS device_models (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    manufacturer_id INTEGER NOT NULL REFERENCES manufacturers(id) ON DELETE RESTRICT,
    marketing_name  TEXT NOT NULL,
    model_code      TEXT NOT NULL,
    soc_platform    TEXT,
    pmic_family     TEXT,
    notes           TEXT,
    UNIQUE(manufacturer_id, model_code)
);

CREATE TABLE IF NOT EXISTS board_revisions (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    device_model_id INTEGER NOT NULL REFERENCES device_models(id) ON DELETE CASCADE,
    revision_code   TEXT NOT NULL,
    pcb_silkscreen  TEXT,
    board_width_mm  REAL,
    board_height_mm REAL,
    layer_count     INTEGER,
    epistemic_tier  TEXT NOT NULL CHECK (epistemic_tier IN ('VERIFIED','INFERRED','UNKNOWN')),
    source_doc_ref  TEXT,
    created_at_utc  TEXT NOT NULL DEFAULT (datetime('now')),
    UNIQUE(device_model_id, revision_code)
);

CREATE TABLE IF NOT EXISTS board_images (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    board_rev_id    INTEGER NOT NULL REFERENCES board_revisions(id) ON DELETE CASCADE,
    side            TEXT NOT NULL CHECK (side IN ('TOP','BOTTOM','SHIELD_REMOVED_TOP','SHIELD_REMOVED_BOTTOM')),
    image_rel_path  TEXT NOT NULL,
    width_px        INTEGER NOT NULL,
    height_px       INTEGER NOT NULL,
    px_per_mm       REAL,
    sha256          TEXT NOT NULL,
    epistemic_tier  TEXT NOT NULL CHECK (epistemic_tier IN ('VERIFIED','INFERRED','UNKNOWN'))
);

CREATE TABLE IF NOT EXISTS power_rails (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    board_rev_id    INTEGER NOT NULL REFERENCES board_revisions(id) ON DELETE CASCADE,
    rail_name       TEXT NOT NULL,
    rail_category   TEXT NOT NULL CHECK (rail_category IN (
                        'PRIMARY_BATT','VBUS','SYSTEM_PWR','BUCK_CORE','LDO_IO','DISPLAY_CAM','RF','UNKNOWN')),
    nominal_v       REAL,
    min_v           REAL,
    max_v           REAL,
    max_safe_inj_v  REAL,
    max_safe_inj_a  REAL,
    source_ic       TEXT,
    epistemic_tier  TEXT NOT NULL CHECK (epistemic_tier IN ('VERIFIED','INFERRED','UNKNOWN')),
    source_doc_ref  TEXT,
    UNIQUE(board_rev_id, rail_name)
);

CREATE TABLE IF NOT EXISTS nets (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    board_rev_id    INTEGER NOT NULL REFERENCES board_revisions(id) ON DELETE CASCADE,
    net_name        TEXT NOT NULL,
    power_rail_id   INTEGER REFERENCES power_rails(id) ON DELETE SET NULL,
    epistemic_tier  TEXT NOT NULL CHECK (epistemic_tier IN ('VERIFIED','INFERRED','UNKNOWN')),
    source_doc_ref  TEXT,
    UNIQUE(board_rev_id, net_name)
);

CREATE TABLE IF NOT EXISTS components (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    board_rev_id    INTEGER NOT NULL REFERENCES board_revisions(id) ON DELETE CASCADE,
    designator      TEXT NOT NULL,
    comp_type       TEXT NOT NULL CHECK (comp_type IN (
                        'CAPACITOR','RESISTOR','DIODE','INDUCTOR','MOSFET',
                        'TRANSISTOR','FUSE','CONNECTOR','IC_PMIC','IC_CPU_RAM','IC_OTHER','TEST_POINT','UNKNOWN')),
    package_code    TEXT,
    nominal_value   TEXT,
    side            TEXT NOT NULL CHECK (side IN ('TOP','BOTTOM')),
    bbox_x          REAL NOT NULL,
    bbox_y          REAL NOT NULL,
    bbox_w          REAL NOT NULL,
    bbox_h          REAL NOT NULL,
    rotation_deg    REAL DEFAULT 0.0,
    epistemic_tier  TEXT NOT NULL CHECK (epistemic_tier IN ('VERIFIED','INFERRED','UNKNOWN')),
    confidence      REAL,
    source_doc_ref  TEXT,
    UNIQUE(board_rev_id, designator)
);

CREATE TABLE IF NOT EXISTS component_pins (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    component_id    INTEGER NOT NULL REFERENCES components(id) ON DELETE CASCADE,
    pin_number      TEXT NOT NULL,
    pin_name        TEXT,
    net_id          INTEGER REFERENCES nets(id) ON DELETE SET NULL,
    norm_x          REAL NOT NULL,
    norm_y          REAL NOT NULL,
    epistemic_tier  TEXT NOT NULL CHECK (epistemic_tier IN ('VERIFIED','INFERRED','UNKNOWN')),
    UNIQUE(component_id, pin_number)
);

CREATE TABLE IF NOT EXISTS reference_measurements (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    board_rev_id    INTEGER NOT NULL REFERENCES board_revisions(id) ON DELETE CASCADE,
    target_kind     TEXT NOT NULL CHECK (target_kind IN ('RAIL','COMPONENT_PIN','COMPONENT_ACROSS')),
    power_rail_id   INTEGER REFERENCES power_rails(id) ON DELETE CASCADE,
    component_pin_id INTEGER REFERENCES component_pins(id) ON DELETE CASCADE,
    component_id    INTEGER REFERENCES components(id) ON DELETE CASCADE,
    quantity_type   TEXT NOT NULL CHECK (quantity_type IN ('OHM_4W','DIODE_VF','VOLT_DC','CURR_MA','CAP_F','IND_H','ESR_OHM')),
    stimulus_desc   TEXT NOT NULL,
    normal_min      REAL NOT NULL,
    normal_typical  REAL,
    normal_max      REAL NOT NULL,
    unit            TEXT NOT NULL,
    epistemic_tier  TEXT NOT NULL CHECK (epistemic_tier IN ('VERIFIED','INFERRED','UNKNOWN')),
    source_doc_ref  TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS known_faults (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    board_rev_id    INTEGER NOT NULL REFERENCES board_revisions(id) ON DELETE CASCADE,
    fault_title     TEXT NOT NULL,
    symptom_summary TEXT NOT NULL,
    affected_rail_id INTEGER REFERENCES power_rails(id) ON DELETE SET NULL,
    primary_comp_id INTEGER REFERENCES components(id) ON DELETE SET NULL,
    typical_reading TEXT,
    confirmation_steps TEXT NOT NULL,
    repair_notes    TEXT,
    source_ref      TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS calibration_records (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    instrument_uid  TEXT NOT NULL,
    instrument_name TEXT NOT NULL,
    firmware_ver    TEXT NOT NULL,
    cal_crc32       TEXT NOT NULL,
    ambient_temp_c  REAL,
    status          TEXT NOT NULL CHECK (status IN ('CAL_VALID','CAL_EXPIRED','CAL_FAILED')),
    verified_at_utc TEXT NOT NULL DEFAULT (datetime('now'))
);

CREATE TABLE IF NOT EXISTS diagnostic_sessions (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    session_uuid    TEXT NOT NULL UNIQUE,
    board_rev_id    INTEGER REFERENCES board_revisions(id) ON DELETE SET NULL,
    calibration_id  INTEGER REFERENCES calibration_records(id) ON DELETE SET NULL,
    technician_name TEXT,
    customer_ref    TEXT,
    reported_symptom TEXT,
    test_mode       TEXT NOT NULL CHECK (test_mode IN ('AUTO_FIXTURE','MANUAL_ASSISTED')),
    safety_events_count INTEGER NOT NULL DEFAULT 0,
    started_at_utc  TEXT NOT NULL DEFAULT (datetime('now')),
    completed_at_utc TEXT
);

CREATE TABLE IF NOT EXISTS measured_samples (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    session_id      INTEGER NOT NULL REFERENCES diagnostic_sessions(id) ON DELETE CASCADE,
    power_rail_id   INTEGER REFERENCES power_rails(id) ON DELETE SET NULL,
    component_id    INTEGER REFERENCES components(id) ON DELETE SET NULL,
    component_pin_id INTEGER REFERENCES component_pins(id) ON DELETE SET NULL,
    quantity_type   TEXT NOT NULL,
    measured_value  REAL NOT NULL,
    uncertainty_abs REAL NOT NULL,
    unit            TEXT NOT NULL,
    range_used      TEXT NOT NULL,
    instrument_uid  TEXT NOT NULL,
    cal_valid       INTEGER NOT NULL CHECK (cal_valid IN (0,1)),
    epistemic_tier  TEXT NOT NULL CHECK (epistemic_tier = 'MEASURED'),
    recorded_at_utc TEXT NOT NULL DEFAULT (datetime('now'))
);

CREATE TABLE IF NOT EXISTS thermal_captures (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    session_id      INTEGER NOT NULL REFERENCES diagnostic_sessions(id) ON DELETE CASCADE,
    board_side      TEXT NOT NULL CHECK (board_side IN ('TOP','BOTTOM')),
    raw_matrix_path TEXT NOT NULL,
    preview_png_path TEXT NOT NULL,
    min_temp_c      REAL NOT NULL,
    max_temp_c      REAL NOT NULL,
    hotspot_norm_x  REAL,
    hotspot_norm_y  REAL,
    bias_voltage_v  REAL,
    bias_current_a  REAL,
    captured_at_utc TEXT NOT NULL DEFAULT (datetime('now'))
);

CREATE TABLE IF NOT EXISTS fault_findings (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    session_id      INTEGER NOT NULL REFERENCES diagnostic_sessions(id) ON DELETE CASCADE,
    finding_class   TEXT NOT NULL CHECK (finding_class IN ('CONFIRMED_ABNORMALITY','SUSPECTED_FAULT')),
    epistemic_tier  TEXT NOT NULL CHECK (epistemic_tier IN ('MEASURED','INFERRED')),
    severity        TEXT NOT NULL CHECK (severity IN ('CRITICAL','HIGH','MEDIUM','LOW')),
    power_rail_id   INTEGER REFERENCES power_rails(id) ON DELETE SET NULL,
    component_id    INTEGER REFERENCES components(id) ON DELETE SET NULL,
    title           TEXT NOT NULL,
    evidence_json   TEXT NOT NULL,
    confidence_pct  REAL,
    confirmation_checklist TEXT NOT NULL,
    resolved_state  TEXT NOT NULL DEFAULT 'OPEN' CHECK (resolved_state IN ('OPEN','CONFIRMED_BY_LIFT','DISMISSED','REPAIRED'))
);

CREATE INDEX IF NOT EXISTS idx_comp_board ON components(board_rev_id);
CREATE INDEX IF NOT EXISTS idx_meas_session ON measured_samples(session_id);
CREATE INDEX IF NOT EXISTS idx_findings_session ON fault_findings(session_id);

CREATE VIRTUAL TABLE IF NOT EXISTS fts_device_search USING fts5(
    model_id UNINDEXED,
    manufacturer,
    marketing_name,
    model_code,
    soc_platform
);
)SQL";

} // namespace mahdi::db
