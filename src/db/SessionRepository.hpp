#pragma once

#include "core/EpistemicTypes.hpp"
#include "db/DatabaseManager.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace mahdi::db {

struct CalibrationRecord {
    int64_t id = 0;
    std::string instrument_uid;
    std::string instrument_name;
    std::string firmware_ver;
    std::string cal_crc32;
    double ambient_temp_c = 25.0;
    std::string status = "CAL_VALID";
    std::string verified_at_utc;
};

struct DiagnosticSessionRecord {
    int64_t id = 0;
    std::string session_uuid;
    int64_t board_rev_id = 0;
    int64_t calibration_id = 0;
    std::string technician_name;
    std::string customer_ref;
    std::string reported_symptom;
    std::string test_mode = "MANUAL_ASSISTED";
    int safety_events_count = 0;
    std::string started_at_utc;
    std::string completed_at_utc;
};

struct MeasuredSampleDbRecord {
    int64_t id = 0;
    int64_t session_id = 0;
    int64_t power_rail_id = 0;
    int64_t component_id = 0;
    std::string quantity_type;
    double measured_value = 0.0;
    double uncertainty_abs = 0.0;
    std::string unit;
    std::string range_used;
    std::string instrument_uid;
    bool cal_valid = false;
    std::string recorded_at_utc;
};

struct ThermalCaptureDbRecord {
    int64_t id = 0;
    int64_t session_id = 0;
    std::string board_side = "TOP";
    std::string raw_matrix_path;
    std::string preview_png_path;
    double min_temp_c = 0.0;
    double max_temp_c = 0.0;
    double hotspot_norm_x = 0.0;
    double hotspot_norm_y = 0.0;
    double bias_voltage_v = 0.0;
    double bias_current_a = 0.0;
    std::string captured_at_utc;
};

class SessionRepository {
public:
    explicit SessionRepository(DatabaseManager& db) : db_(db) {}

    int64_t RecordCalibration(const CalibrationRecord& cal);
    std::vector<CalibrationRecord> ListCalibrations(int limit = 50);

    int64_t CreateSession(const DiagnosticSessionRecord& s);
    bool CompleteSession(int64_t session_id);
    bool IncrementSafetyEvents(int64_t session_id);
    std::vector<DiagnosticSessionRecord> ListRecentSessions(int limit = 50);

    int64_t InsertMeasuredSample(const MeasuredSampleDbRecord& m);
    std::vector<MeasuredSampleDbRecord> ListMeasuredSamples(int64_t session_id);

    int64_t InsertThermalCapture(const ThermalCaptureDbRecord& tc);
    std::vector<ThermalCaptureDbRecord> ListThermalCaptures(int64_t session_id);

    int64_t InsertFaultFinding(int64_t session_id, const core::DiagnosticFinding& f);
    std::vector<core::DiagnosticFinding> ListFaultFindings(int64_t session_id);
    bool UpdateFindingResolution(int64_t finding_id, const std::string& resolved_state);

private:
    DatabaseManager& db_;
};

} // namespace mahdi::db
