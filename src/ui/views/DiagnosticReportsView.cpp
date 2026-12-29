#include "ui/views/DiagnosticReportsView.hpp"
#include "report/PdfReportGenerator.hpp"
#include "ui/Theme.hpp"

#include <Windows.h>
#include <shellapi.h>
#include <cstdio>
#include <cstring>
#include <imgui.h>

namespace mahdi::ui::views {

void DiagnosticReportsView::Render(UiRenderContext& ctx) {
    auto& sess = ctx.session;
    if (!synced_init_) {
        snprintf(tech_buf_, sizeof(tech_buf_), "%s", sess.TechnicianName().c_str());
        synced_init_ = true;
    }

    ImGui::BeginChild("rep_form", ImVec2(0, 320), true);
    ImGui::Text("Professional PDF Diagnostic Report Generator");
    ImGui::Separator();

    ImGui::Text("Active Board: %s | Revision: %s",
                sess.ActiveDeviceDisplay().c_str(), sess.ActiveBoardRevDisplay().c_str());
    if (ImGui::InputText("Technician Name", tech_buf_, sizeof(tech_buf_))) sess.SetTechnicianName(tech_buf_);
    if (ImGui::InputText("Work Order / Customer Ref", cust_buf_, sizeof(cust_buf_))) sess.SetCustomerRef(cust_buf_);
    if (ImGui::InputText("Reported Symptom", symp_buf_, sizeof(symp_buf_))) sess.SetReportedSymptom(symp_buf_);
    ImGui::InputText("PDF Filename", filename_buf_, sizeof(filename_buf_));

    ImGui::Checkbox("Include Measured Samples Table", &inc_meas_);
    ImGui::SameLine();
    ImGui::Checkbox("Include Live V/I Waveform Graph", &inc_charts_);
    ImGui::Checkbox("Include Latest Thermal Snapshot", &inc_therm_);
    ImGui::SameLine();
    ImGui::Checkbox("Include Segregated Findings & Confirmation Checklists", &inc_findings_);

    ImGui::Spacing();
    if (ImGui::Button("Generate PDF Report", ImVec2(220, 34))) {
        report::DiagnosticReportRequest req;
        req.device_manufacturer = sess.ActiveDeviceDisplay();
        req.device_model = "";
        req.board_revision = sess.ActiveBoardRevDisplay();
        req.technician_name = tech_buf_;
        req.customer_ref = cust_buf_;
        req.reported_symptom = symp_buf_;

        if (sess.Pod().IsConnected()) {
            const auto id = sess.PodId();
            req.calibration_summary = "Pod UID " + id.hardware_uid +
                (id.calibration_valid ? " | CAL_VALID" : " | CAL_WARN");
        } else {
            req.calibration_summary = "Pod disconnected (no pod calibration certificate active)";
        }

        req.include_measurements = inc_meas_;
        req.include_waveform_chart = inc_charts_;
        req.include_thermal_image = inc_therm_;
        req.include_findings = inc_findings_;

        if (sess.ActiveDbSessionId() > 0) {
            req.samples = sess.Sessions().ListMeasuredSamples(sess.ActiveDbSessionId());
        }
        req.timeline = sess.Measurements().SnapshotTimeline(1200);
        req.findings = sess.Findings();

        hal::ThermalMatrixFrame tf;
        if (inc_therm_ && sess.CopyLatestThermalFrame(tf)) {
            req.optional_thermal_img.width = tf.width;
            req.optional_thermal_img.height = tf.height;
            req.optional_thermal_img.rgba = std::move(tf.colorized_rgba);
        }

        const auto pdf_path = sess.Config().ReportsDir() / filename_buf_;
        std::string sha, err;
        if (report::PdfReportGenerator::ExportPdf(pdf_path, req, sha, err)) {
            export_status_ = "Exported PDF: " + pdf_path.u8string() + "\nSHA-256: " + sha;
        } else {
            export_status_ = "PDF export failed: " + err;
        }
    }

    ImGui::SameLine();
    if (ImGui::Button("Open Reports Folder", ImVec2(180, 34))) {
        ShellExecuteW(nullptr, L"open", sess.Config().ReportsDir().wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    ImGui::EndChild();

    if (!export_status_.empty()) {
        ImGui::Spacing();
        ImGui::BeginChild("rep_stat", ImVec2(0, 90), true);
        ImGui::TextColored(LabPalette::MeasuredTeal, "%s", export_status_.c_str());
        ImGui::EndChild();
    }
}

} // namespace mahdi::ui::views
