#include "engines/CalibrationEngine.hpp"
#include <cmath>
#include <cstdio>
#include <sstream>

namespace mahdi::engines {

CalibrationCheckResult CalibrationEngine::VerifyReferenceStandard(
    hal::IMeasurementPod* pod,
    core::QuantityType quantity,
    double reference_nominal,
    double max_allowed_rel_pct) {

    CalibrationCheckResult res;
    if (!pod || !pod->IsConnected()) {
        res.message = "Measurement Pod not connected.";
        return res;
    }
    if (reference_nominal <= 0.0) {
        res.message = "Reference standard nominal value must be > 0.";
        return res;
    }

    core::MeasurementSample sample{};
    bool ok = false;
    if (quantity == core::QuantityType::DcVoltage) {
        pod->SetMeasurementMode(hal::PodMode::VoltageMonitor);
        ok = pod->ReadDcVoltage(0, sample);
    } else if (quantity == core::QuantityType::Resistance4W) {
        pod->SetMeasurementMode(hal::PodMode::ColdResistance4W);
        ok = pod->ReadResistance4W(0, sample);
    } else if (quantity == core::QuantityType::DiodeVf) {
        pod->SetMeasurementMode(hal::PodMode::DiodeSweep, 1.0);
        ok = pod->ReadDiodeDrop(0, 1.0, sample);
    }

    if (!ok) {
        res.message = "Failed reading calibration standard: " + pod->LastError();
        return res;
    }

    res.abs_error = std::abs(sample.value - reference_nominal);
    res.rel_error_pct = (res.abs_error / reference_nominal) * 100.0;
    res.passed = (!sample.is_open_limit) && (res.rel_error_pct <= max_allowed_rel_pct);

    std::ostringstream oss;
    oss << "Measured " << sample.value << " vs Std " << reference_nominal
        << " (" << res.rel_error_pct << "% err) -> " << (res.passed ? "PASS" : "OUT OF TOLERANCE");
    res.message = oss.str();
    return res;
}

bool CalibrationEngine::PerformZeroCompensation(hal::IMeasurementPod* pod, uint8_t mode_code, std::string& out_msg) {
    if (!pod || !pod->IsConnected()) {
        out_msg = "Pod disconnected.";
        return false;
    }
    if (!pod->WriteCalibrationZero(mode_code)) {
        out_msg = "Zero calibration failed: " + pod->LastError();
        return false;
    }
    out_msg = "Zero/Open compensation stored in Pod flash.";
    return true;
}

db::CalibrationRecord CalibrationEngine::BuildRecordFromIdentity(
    const hal::PodIdentity& id,
    double ambient_temp_c) {
    db::CalibrationRecord rec;
    rec.instrument_uid = id.hardware_uid;
    rec.instrument_name = "MAHDI Diag Pod V1";
    rec.firmware_ver = id.firmware_version;
    char crc_hex[16]{};
    snprintf(crc_hex, sizeof(crc_hex), "0x%08X", id.calibration_crc32);
    rec.cal_crc32 = crc_hex;
    rec.ambient_temp_c = ambient_temp_c;
    rec.status = id.calibration_valid ? "CAL_VALID" : "CAL_FAILED";
    return rec;
}

} // namespace mahdi::engines
