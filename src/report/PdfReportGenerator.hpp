#pragma once

#include "core/EpistemicTypes.hpp"
#include "db/SessionRepository.hpp"
#include "engines/MeasurementEngine.hpp"
#include "vision/ImageIo.hpp"
#include <filesystem>
#include <string>
#include <vector>

namespace mahdi::report {

struct DiagnosticReportRequest {
    std::string device_manufacturer;
    std::string device_model;
    std::string board_revision;
    std::string technician_name;
    std::string customer_ref;
    std::string reported_symptom;
    std::string calibration_summary;
    std::string ai_summary_note;

    bool include_measurements = true;
    bool include_waveform_chart = true;
    bool include_thermal_image = true;
    bool include_findings = true;

    std::vector<db::MeasuredSampleDbRecord> samples;
    std::vector<engines::TelemetryPoint> timeline;
    std::vector<core::DiagnosticFinding> findings;
    vision::ImageBuffer optional_thermal_img;
    vision::ImageBuffer optional_board_img;
};

class PdfReportGenerator {
public:
    static bool ExportPdf(const std::filesystem::path& output_pdf,
                          const DiagnosticReportRequest& req,
                          std::string& out_sha256_hex,
                          std::string& out_err);

    static vision::ImageBuffer RenderTelemetryChartImage(
        const std::vector<engines::TelemetryPoint>& timeline,
        int width = 900,
        int height = 320);
};

} // namespace mahdi::report
