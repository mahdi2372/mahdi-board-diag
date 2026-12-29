#pragma once

#include "core/EpistemicTypes.hpp"
#include "db/DeviceRepository.hpp"
#include "db/SessionRepository.hpp"
#include <vector>

namespace mahdi::engines {

struct FaultAnalysisInput {
    std::vector<db::PowerRailRecord> rails;
    std::vector<db::ReferenceMeasurementRecord> references;
    std::vector<db::KnownFaultRecord> known_faults;
    std::vector<db::MeasuredSampleDbRecord> measured_samples;
    std::vector<db::ThermalCaptureDbRecord> thermal_captures;
    double thermal_alert_delta_c = 18.0;
};

// Generates strictly segregated Confirmed Electrical Abnormalities (MEASURED vs VERIFIED)
// and Suspected Root Causes (INFERRED <= 95% confidence + confirmation steps).
class FaultDetectionEngine {
public:
    static std::vector<core::DiagnosticFinding> Analyze(const FaultAnalysisInput& input);
};

} // namespace mahdi::engines
