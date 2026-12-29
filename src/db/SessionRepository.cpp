#include "db/SessionRepository.hpp"
#include <nlohmann/json.hpp>
#include <sqlite3.h>

namespace mahdi::db {

namespace {
std::string ColText(sqlite3_stmt* st, int col) {
    const unsigned char* txt = sqlite3_column_text(st, col);
    return txt ? reinterpret_cast<const char*>(txt) : "";
}
} // namespace

int64_t SessionRepository::RecordCalibration(const CalibrationRecord& cal) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return 0;
    const char* sql =
        "INSERT INTO calibration_records (instrument_uid, instrument_name, firmware_ver, cal_crc32, ambient_temp_c, status) "
        "VALUES (?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_text(st, 1, cal.instrument_uid.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, cal.instrument_name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, cal.firmware_ver.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, cal.cal_crc32.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(st, 5, cal.ambient_temp_c);
    sqlite3_bind_text(st, 6, cal.status.c_str(), -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return (rc == SQLITE_DONE) ? sqlite3_last_insert_rowid(db_.Handle()) : 0;
}

std::vector<CalibrationRecord> SessionRepository::ListCalibrations(int limit) {
    std::vector<CalibrationRecord> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(),
                           "SELECT id, instrument_uid, instrument_name, firmware_ver, cal_crc32, ambient_temp_c, status, verified_at_utc "
                           "FROM calibration_records ORDER BY id DESC LIMIT ?;", -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int(st, 1, limit);
        while (sqlite3_step(st) == SQLITE_ROW) {
            CalibrationRecord c;
            c.id = sqlite3_column_int64(st, 0);
            c.instrument_uid = ColText(st, 1);
            c.instrument_name = ColText(st, 2);
            c.firmware_ver = ColText(st, 3);
            c.cal_crc32 = ColText(st, 4);
            c.ambient_temp_c = sqlite3_column_double(st, 5);
            c.status = ColText(st, 6);
            c.verified_at_utc = ColText(st, 7);
            out.push_back(std::move(c));
        }
        sqlite3_finalize(st);
    }
    return out;
}

int64_t SessionRepository::CreateSession(const DiagnosticSessionRecord& s) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return 0;
    const char* sql =
        "INSERT INTO diagnostic_sessions (session_uuid, board_rev_id, calibration_id, technician_name, customer_ref, reported_symptom, test_mode) "
        "VALUES (?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_text(st, 1, s.session_uuid.c_str(), -1, SQLITE_TRANSIENT);
    if (s.board_rev_id > 0) sqlite3_bind_int64(st, 2, s.board_rev_id); else sqlite3_bind_null(st, 2);
    if (s.calibration_id > 0) sqlite3_bind_int64(st, 3, s.calibration_id); else sqlite3_bind_null(st, 3);
    sqlite3_bind_text(st, 4, s.technician_name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 5, s.customer_ref.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 6, s.reported_symptom.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 7, s.test_mode.c_str(), -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return (rc == SQLITE_DONE) ? sqlite3_last_insert_rowid(db_.Handle()) : 0;
}

bool SessionRepository::CompleteSession(int64_t session_id) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return false;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), "UPDATE diagnostic_sessions SET completed_at_utc=datetime('now') WHERE id=?;", -1, &st, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_int64(st, 1, session_id);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return rc == SQLITE_DONE;
}

bool SessionRepository::IncrementSafetyEvents(int64_t session_id) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return false;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), "UPDATE diagnostic_sessions SET safety_events_count=safety_events_count+1 WHERE id=?;", -1, &st, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_int64(st, 1, session_id);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return rc == SQLITE_DONE;
}

std::vector<DiagnosticSessionRecord> SessionRepository::ListRecentSessions(int limit) {
    std::vector<DiagnosticSessionRecord> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;
    sqlite3_stmt* st = nullptr;
    const char* sql =
        "SELECT id, session_uuid, board_rev_id, calibration_id, technician_name, customer_ref, reported_symptom, test_mode, safety_events_count, started_at_utc, completed_at_utc "
        "FROM diagnostic_sessions ORDER BY id DESC LIMIT ?;";
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int(st, 1, limit);
        while (sqlite3_step(st) == SQLITE_ROW) {
            DiagnosticSessionRecord s;
            s.id = sqlite3_column_int64(st, 0);
            s.session_uuid = ColText(st, 1);
            s.board_rev_id = sqlite3_column_int64(st, 2);
            s.calibration_id = sqlite3_column_int64(st, 3);
            s.technician_name = ColText(st, 4);
            s.customer_ref = ColText(st, 5);
            s.reported_symptom = ColText(st, 6);
            s.test_mode = ColText(st, 7);
            s.safety_events_count = sqlite3_column_int(st, 8);
            s.started_at_utc = ColText(st, 9);
            s.completed_at_utc = ColText(st, 10);
            out.push_back(std::move(s));
        }
        sqlite3_finalize(st);
    }
    return out;
}

int64_t SessionRepository::InsertMeasuredSample(const MeasuredSampleDbRecord& m) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return 0;
    const char* sql =
        "INSERT INTO measured_samples (session_id, power_rail_id, component_id, quantity_type, measured_value, uncertainty_abs, unit, range_used, instrument_uid, cal_valid, epistemic_tier) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 'MEASURED');";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_int64(st, 1, m.session_id);
    if (m.power_rail_id > 0) sqlite3_bind_int64(st, 2, m.power_rail_id); else sqlite3_bind_null(st, 2);
    if (m.component_id > 0) sqlite3_bind_int64(st, 3, m.component_id); else sqlite3_bind_null(st, 3);
    sqlite3_bind_text(st, 4, m.quantity_type.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(st, 5, m.measured_value);
    sqlite3_bind_double(st, 6, m.uncertainty_abs);
    sqlite3_bind_text(st, 7, m.unit.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 8, m.range_used.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 9, m.instrument_uid.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 10, m.cal_valid ? 1 : 0);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return (rc == SQLITE_DONE) ? sqlite3_last_insert_rowid(db_.Handle()) : 0;
}

std::vector<MeasuredSampleDbRecord> SessionRepository::ListMeasuredSamples(int64_t session_id) {
    std::vector<MeasuredSampleDbRecord> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;
    sqlite3_stmt* st = nullptr;
    const char* sql =
        "SELECT id, session_id, power_rail_id, component_id, quantity_type, measured_value, uncertainty_abs, unit, range_used, instrument_uid, cal_valid, recorded_at_utc "
        "FROM measured_samples WHERE session_id=? ORDER BY id DESC;";
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, session_id);
        while (sqlite3_step(st) == SQLITE_ROW) {
            MeasuredSampleDbRecord m;
            m.id = sqlite3_column_int64(st, 0);
            m.session_id = sqlite3_column_int64(st, 1);
            m.power_rail_id = sqlite3_column_int64(st, 2);
            m.component_id = sqlite3_column_int64(st, 3);
            m.quantity_type = ColText(st, 4);
            m.measured_value = sqlite3_column_double(st, 5);
            m.uncertainty_abs = sqlite3_column_double(st, 6);
            m.unit = ColText(st, 7);
            m.range_used = ColText(st, 8);
            m.instrument_uid = ColText(st, 9);
            m.cal_valid = (sqlite3_column_int(st, 10) != 0);
            m.recorded_at_utc = ColText(st, 11);
            out.push_back(std::move(m));
        }
        sqlite3_finalize(st);
    }
    return out;
}

int64_t SessionRepository::InsertThermalCapture(const ThermalCaptureDbRecord& tc) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return 0;
    const char* sql =
        "INSERT INTO thermal_captures (session_id, board_side, raw_matrix_path, preview_png_path, min_temp_c, max_temp_c, hotspot_norm_x, hotspot_norm_y, bias_voltage_v, bias_current_a) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_int64(st, 1, tc.session_id);
    sqlite3_bind_text(st, 2, tc.board_side.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, tc.raw_matrix_path.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, tc.preview_png_path.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(st, 5, tc.min_temp_c);
    sqlite3_bind_double(st, 6, tc.max_temp_c);
    sqlite3_bind_double(st, 7, tc.hotspot_norm_x);
    sqlite3_bind_double(st, 8, tc.hotspot_norm_y);
    sqlite3_bind_double(st, 9, tc.bias_voltage_v);
    sqlite3_bind_double(st, 10, tc.bias_current_a);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return (rc == SQLITE_DONE) ? sqlite3_last_insert_rowid(db_.Handle()) : 0;
}

std::vector<ThermalCaptureDbRecord> SessionRepository::ListThermalCaptures(int64_t session_id) {
    std::vector<ThermalCaptureDbRecord> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(),
                           "SELECT id, session_id, board_side, raw_matrix_path, preview_png_path, min_temp_c, max_temp_c, hotspot_norm_x, hotspot_norm_y, bias_voltage_v, bias_current_a, captured_at_utc "
                           "FROM thermal_captures WHERE session_id=? ORDER BY id DESC;", -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, session_id);
        while (sqlite3_step(st) == SQLITE_ROW) {
            ThermalCaptureDbRecord tc;
            tc.id = sqlite3_column_int64(st, 0);
            tc.session_id = sqlite3_column_int64(st, 1);
            tc.board_side = ColText(st, 2);
            tc.raw_matrix_path = ColText(st, 3);
            tc.preview_png_path = ColText(st, 4);
            tc.min_temp_c = sqlite3_column_double(st, 5);
            tc.max_temp_c = sqlite3_column_double(st, 6);
            tc.hotspot_norm_x = sqlite3_column_double(st, 7);
            tc.hotspot_norm_y = sqlite3_column_double(st, 8);
            tc.bias_voltage_v = sqlite3_column_double(st, 9);
            tc.bias_current_a = sqlite3_column_double(st, 10);
            tc.captured_at_utc = ColText(st, 11);
            out.push_back(std::move(tc));
        }
        sqlite3_finalize(st);
    }
    return out;
}

int64_t SessionRepository::InsertFaultFinding(int64_t session_id, const core::DiagnosticFinding& f) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return 0;

    nlohmann::json ev;
    ev["rail"] = f.rail_name;
    ev["component"] = f.component_designator;
    ev["summary"] = f.evidence_summary;

    nlohmann::json chk = f.confirmation_steps;

    const char* cls_str = (f.finding_class == core::FindingClass::ConfirmedAbnormality)
        ? "CONFIRMED_ABNORMALITY" : "SUSPECTED_FAULT";
    const char* tier_str = (f.finding_class == core::FindingClass::ConfirmedAbnormality)
        ? "MEASURED" : "INFERRED";
    const char* sev_str = "MEDIUM";
    switch (f.severity) {
    case core::FindingSeverity::Critical: sev_str = "CRITICAL"; break;
    case core::FindingSeverity::High:     sev_str = "HIGH"; break;
    case core::FindingSeverity::Medium:   sev_str = "MEDIUM"; break;
    case core::FindingSeverity::Low:      sev_str = "LOW"; break;
    }

    const char* sql =
        "INSERT INTO fault_findings (session_id, finding_class, epistemic_tier, severity, title, evidence_json, confidence_pct, confirmation_checklist, resolved_state) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_int64(st, 1, session_id);
    sqlite3_bind_text(st, 2, cls_str, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 3, tier_str, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 4, sev_str, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 5, f.title.c_str(), -1, SQLITE_TRANSIENT);
    const std::string ev_str = ev.dump();
    const std::string chk_str = chk.dump();
    sqlite3_bind_text(st, 6, ev_str.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(st, 7, f.confidence_pct);
    sqlite3_bind_text(st, 8, chk_str.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 9, f.resolved_state.c_str(), -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return (rc == SQLITE_DONE) ? sqlite3_last_insert_rowid(db_.Handle()) : 0;
}

std::vector<core::DiagnosticFinding> SessionRepository::ListFaultFindings(int64_t session_id) {
    std::vector<core::DiagnosticFinding> out;
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return out;
    sqlite3_stmt* st = nullptr;
    const char* sql =
        "SELECT id, finding_class, severity, title, evidence_json, confidence_pct, confirmation_checklist, resolved_state "
        "FROM fault_findings WHERE session_id=? ORDER BY id;";
    if (sqlite3_prepare_v2(db_.Handle(), sql, -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, session_id);
        while (sqlite3_step(st) == SQLITE_ROW) {
            core::DiagnosticFinding f;
            f.db_id = sqlite3_column_int64(st, 0);
            const std::string cls = ColText(st, 1);
            f.finding_class = (cls == "CONFIRMED_ABNORMALITY")
                ? core::FindingClass::ConfirmedAbnormality
                : core::FindingClass::SuspectedFault;
            f.tier = (f.finding_class == core::FindingClass::ConfirmedAbnormality)
                ? core::EpistemicTier::Measured
                : core::EpistemicTier::Inferred;
            const std::string sev = ColText(st, 2);
            if (sev == "CRITICAL") f.severity = core::FindingSeverity::Critical;
            else if (sev == "HIGH") f.severity = core::FindingSeverity::High;
            else if (sev == "LOW") f.severity = core::FindingSeverity::Low;
            else f.severity = core::FindingSeverity::Medium;
            f.title = ColText(st, 3);
            try {
                auto ev = nlohmann::json::parse(ColText(st, 4));
                f.rail_name = ev.value("rail", "");
                f.component_designator = ev.value("component", "");
                f.evidence_summary = ev.value("summary", "");
            } catch (...) {}
            f.confidence_pct = sqlite3_column_double(st, 5);
            try {
                auto chk = nlohmann::json::parse(ColText(st, 6));
                if (chk.is_array()) {
                    for (const auto& item : chk) {
                        if (item.is_string()) f.confirmation_steps.push_back(item.get<std::string>());
                    }
                }
            } catch (...) {}
            f.resolved_state = ColText(st, 7);
            out.push_back(std::move(f));
        }
        sqlite3_finalize(st);
    }
    return out;
}

bool SessionRepository::UpdateFindingResolution(int64_t finding_id, const std::string& resolved_state) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    if (!db_.Handle()) return false;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_.Handle(), "UPDATE fault_findings SET resolved_state=? WHERE id=?;", -1, &st, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_text(st, 1, resolved_state.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 2, finding_id);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return rc == SQLITE_DONE;
}

} // namespace mahdi::db
