#include "ui/views/DashboardView.hpp"
#include "ui/Theme.hpp"
#include "ui/widgets/EpistemicBadge.hpp"
#include <imgui.h>
#include <implot.h>
#include <vector>

namespace mahdi::ui::views {

void DashboardView::Render(UiRenderContext& ctx) {
    auto& sess = ctx.session;
    const auto frame = sess.Measurements().LatestFrame();
    const bool has_hw = sess.Pod().IsConnected() || sess.Psu().IsConnected();
    const auto timeline = sess.Measurements().SnapshotTimeline(600);
    const auto recent_samples = sess.Measurements().SnapshotRecentSamples(25);
    const auto findings = sess.Findings();

    // Top KPI strip
    ImGui::Columns(5, "dash_kpi", false);

    ImGui::BeginChild("kpi_hw", ImVec2(0, 96), true);
    ImGui::TextColored(LabPalette::TextMuted, "HARDWARE LINK");
    if (sess.Pod().IsConnected()) {
        ImGui::TextColored(LabPalette::MeasuredTeal, "POD CONNECTED");
        ImGui::Text("UID: %s", sess.PodId().hardware_uid.c_str());
    } else if (sess.Psu().IsConnected()) {
        ImGui::TextColored(LabPalette::MeasuredTeal, "SCPI PSU ONLY");
        ImGui::TextUnformatted(sess.Psu().Identification().c_str());
    } else {
        ImGui::TextColored(LabPalette::UnknownSlate, "DISCONNECTED");
        if (ImGui::SmallButton("Open Connection")) {
            if (ctx.active_nav_index) *ctx.active_nav_index = 1;
        }
    }
    ImGui::EndChild();
    ImGui::NextColumn();

    auto draw_metric_card = [&](const char* id, const char* label, bool valid, double val, const char* unit) {
        ImGui::BeginChild(id, ImVec2(0, 96), true);
        ImGui::TextColored(LabPalette::TextMuted, "%s", label);
        ImGui::PushFont(Theme::MonoFont());
        if (valid) {
            ImGui::TextColored(LabPalette::MeasuredTeal, "%.3f %s", val, unit);
        } else {
            ImGui::TextColored(LabPalette::UnknownSlate, "--.-- %s", unit);
        }
        ImGui::PopFont();
        widgets::DrawEpistemicBadge(valid ? core::EpistemicTier::Measured : core::EpistemicTier::Unknown);
        ImGui::EndChild();
        ImGui::NextColumn();
    };

    draw_metric_card("kpi_v", "PRIMARY VOLTAGE", frame.pod_valid || frame.psu_valid, frame.vbat_v, "V");
    draw_metric_card("kpi_i", "CURRENT DRAW", frame.pod_valid || frame.psu_valid, frame.current_a, "A");
    draw_metric_card("kpi_p", "POWER DISSIPATION", frame.pod_valid || frame.psu_valid, frame.power_w, "W");
    draw_metric_card("kpi_t", "MAX BOARD TEMP", frame.thermal_valid, frame.board_max_temp_c, "C");

    ImGui::Columns(1);
    ImGui::Spacing();

    // Workflow quick-actions
    ImGui::BeginChild("wf_bar", ImVec2(0, 48), true);
    ImGui::Text("Active Board: %s | %s", sess.ActiveDeviceDisplay().c_str(), sess.ActiveBoardRevDisplay().c_str());
    ImGui::SameLine();
    bool mounted = sess.IsBoardMounted();
    if (ImGui::Checkbox("Board Mounted (ESD Safe)", &mounted)) sess.SetBoardMounted(mounted);
    ImGui::SameLine();
    bool fix_ok = sess.IsFixtureVerified();
    if (ImGui::Checkbox("Keyed Fixture Verified", &fix_ok)) sess.SetFixtureVerified(fix_ok);
    ImGui::SameLine();
    ImGui::BeginDisabled(!has_hw);
    if (ImGui::Button("Run Cold Short Check")) {
        double ohms = 0.0;
        std::string msg;
        sess.RunColdPrimaryShortCheck(ohms, msg);
    }
    ImGui::EndDisabled();
    ImGui::EndChild();
    ImGui::Spacing();

    // Live Voltage & Current Plot
    if (ImPlot::BeginPlot("Live Telemetry (Measured Hardware Only)", ImVec2(-1, 250))) {
        ImPlot::SetupAxes("Elapsed (s)", "Magnitude");
        if (!timeline.empty()) {
            std::vector<double> ts, vs, is;
            ts.reserve(timeline.size());
            vs.reserve(timeline.size());
            is.reserve(timeline.size());
            for (const auto& pt : timeline) {
                ts.push_back(pt.time_s);
                vs.push_back(pt.voltage_v);
                is.push_back(pt.current_a);
            }
            ImPlot::PlotLine("Voltage (V)", ts.data(), vs.data(), static_cast<int>(ts.size()));
            ImPlot::PlotLine("Current (A)", ts.data(), is.data(), static_cast<int>(ts.size()));
        }
        ImPlot::EndPlot();
    }
    ImGui::Spacing();

    // Bottom split: Recent Measured Samples | Segregated Fault Summary
    ImGui::Columns(2, "dash_bottom", true);

    ImGui::BeginChild("dash_hist", ImVec2(0, 0), true);
    ImGui::Text("Measurement History (Calibrated Hardware Telemetry)");
    ImGui::Separator();
    if (ImGui::BeginTable("meas_hist_tbl", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("Qty");
        ImGui::TableSetupColumn("Value");
        ImGui::TableSetupColumn("Uncertainty");
        ImGui::TableSetupColumn("Cal");
        ImGui::TableHeadersRow();
        for (const auto& s : recent_samples) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(core::QuantityCode(s.quantity));
            ImGui::TableNextColumn();
            if (s.is_open_limit) ImGui::TextUnformatted("OL");
            else ImGui::Text("%.4f %s", s.value, core::QuantityUnit(s.quantity));
            ImGui::TableNextColumn();
            ImGui::Text("+/-%.4f", s.uncertainty_abs);
            ImGui::TableNextColumn();
            ImGui::TextColored(s.calibration_valid ? LabPalette::MeasuredTeal : LabPalette::InferredAmber,
                               s.calibration_valid ? "VALID" : "WARN");
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
    ImGui::NextColumn();

    ImGui::BeginChild("dash_faults", ImVec2(0, 0), true);
    ImGui::Text("Diagnostic Findings (Confirmed vs. Suspected)");
    ImGui::SameLine();
    if (ImGui::SmallButton("Analyze Now")) {
        sess.RunFaultAnalysis();
    }
    ImGui::Separator();
    if (findings.empty()) {
        ImGui::TextColored(LabPalette::TextMuted, "No abnormalities analyzed yet. Capture cold/hot readings and click 'Analyze Now'.");
    } else {
        for (const auto& f : findings) {
            const bool is_conf = (f.finding_class == core::FindingClass::ConfirmedAbnormality);
            ImGui::PushStyleColor(ImGuiCol_Text, is_conf ? LabPalette::CriticalRed : LabPalette::InferredAmber);
            ImGui::BulletText("[%s] %s (%.0f%%)",
                              is_conf ? "CONFIRMED" : "SUSPECTED",
                              f.title.c_str(), f.confidence_pct);
            ImGui::PopStyleColor();
            ImGui::TextWrapped("  %s", f.evidence_summary.c_str());
        }
    }
    ImGui::EndChild();
    ImGui::Columns(1);
}

} // namespace mahdi::ui::views
