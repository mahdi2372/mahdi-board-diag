#pragma once

#include "db/SessionRepository.hpp"
#include "hal/IMeasurementPod.hpp"
#include <string>

namespace mahdi::engines {

struct CalibrationCheckResult {
    bool passed = false;
    double abs_error = 0.0;
    double rel_error_pct = 0.0;
    std::string message;
};

class CalibrationEngine {
public:
    static CalibrationCheckResult VerifyReferenceStandard(
        hal::IMeasurementPod* pod,
        core::QuantityType quantity,
        double reference_nominal,
        double max_allowed_rel_pct = 0.5);

    static bool PerformZeroCompensation(hal::IMeasurementPod* pod, uint8_t mode_code, std::string& out_msg);

    static db::CalibrationRecord BuildRecordFromIdentity(
        const hal::PodIdentity& id,
        double ambient_temp_c);
};

} // namespace mahdi::engines
