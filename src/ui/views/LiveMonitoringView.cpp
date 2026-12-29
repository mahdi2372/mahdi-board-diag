#include "ui/views/LiveMonitoringView.hpp"
#include "ui/Theme.hpp"
#include <imgui.h>
#include <implot.h>
#include <vector>

namespace mahdi::ui::views {

void LiveMonitoringView::Render(UiRenderContext& ctx) {
    auto& sess = ctx.session;
    const auto timeline = sess.Measurements().SnapshotTimeline(3600);

    ImGui::BeginChild("live_ctrl", ImVec2(0, 115), true);
    ImGui::Text("Controlled Power Injection & Trigger Guard");
    ImGui::Separator();

    ImGui::SetNextItemWidth(130);
    ImGui::InputFloat("Voltage (V)", &inject_v_, 0.05f, 0.2f, "%.2f");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130);
    ImGui::InputFloat("Current Limit (A)", &inject_i_, 0.05f, 0.2f, "%.2f");
    ImGui::SameLine();
    ImGui::Checkbox("Thermal-Tracer Short Override (<=1.0V)", &thermal_override_);

    if (!sess.Safety().CanInjectPower()) {
        if (ImGui::Button("ARM & ENABLE POWER")) {
            sess.ArmPowerOutput(inject_v_, inject_i_, thermal_override_, action_msg_);
        }
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, LabPalette::CriticalRed);
        if (ImGui::Button("DISABLE POWER OUTPUT")) {
            sess.DisarmPowerOutput();
            action_msg_ = "Power output safely disabled.";
        }
        ImGui::PopStyleColor();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130);
    if (ImGui::InputFloat("Spike Trigger (A)", &spike_thresh_a_, 0.1f, 0.5f, "%.2f")) {
        sess.Measurements().SetSpikeTriggerCurrentA(spike_thresh_a_);
    }
    ImGui::SameLine();
    if (ImGui::Button("Export CSV Trace")) {
        const auto csv = sess.Config().ReportsDir() / "live_telemetry_trace.csv";
        if (sess.Measurements().ExportTimelineCsv(csv)) {
            action_msg_ = "Saved CSV: " + csv.u8string();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear Buffers")) {
        sess.Measurements().ClearHistory();
    }
    if (!action_msg_.empty()) {
        ImGui::TextColored(LabPalette::InferredAmber, "%s", action_msg_.c_str());
    }
    ImGui::EndChild();
    ImGui::Spacing();

    std::vector<double> ts, vs, is, ps, temps;
    ts.reserve(timeline.size());
    vs.reserve(timeline.size());
    is.reserve(timeline.size());
    ps.reserve(timeline.size());
    temps.reserve(timeline.size());
    for (const auto& pt : timeline) {
        ts.push_back(pt.time_s);
        vs.push_back(pt.voltage_v);
        is.push_back(pt.current_a);
        ps.push_back(pt.power_w);
        temps.push_back(pt.temp_c);
    }

    if (ImPlot::BeginPlot("Voltage (V) & Current (A) Oscilloscope Trace", ImVec2(-1, 260))) {
        ImPlot::SetupAxes("Time (s)", "V / A");
        if (!ts.empty()) {
            ImPlot::PlotLine("Voltage (V)", ts.data(), vs.data(), static_cast<int>(ts.size()));
            ImPlot::PlotLine("Current (A)", ts.data(), is.data(), static_cast<int>(ts.size()));
        }
        ImPlot::EndPlot();
    }
    ImGui::Spacing();

    if (ImPlot::BeginPlot("Power (W) & Peak Thermal (C)", ImVec2(-1, 220))) {
        ImPlot::SetupAxes("Time (s)", "W / C");
        if (!ts.empty()) {
            ImPlot::PlotLine("Power (W)", ts.data(), ps.data(), static_cast<int>(ts.size()));
            ImPlot::PlotLine("Max Temp (C)", ts.data(), temps.data(), static_cast<int>(ts.size()));
        }
        ImPlot::EndPlot();
    }
}

} // namespace mahdi::ui::views
