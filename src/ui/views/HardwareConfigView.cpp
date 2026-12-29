#include "ui/views/HardwareConfigView.hpp"
#include "engines/CalibrationEngine.hpp"
#include "ui/Theme.hpp"
#include <imgui.h>

namespace mahdi::ui::views {

void HardwareConfigView::Render(UiRenderContext& ctx) {
    auto& sess = ctx.session;
    const bool pod_ok = sess.Pod().IsConnected();

    ImGui::BeginChild("hw_cal", ImVec2(0, 220), true);
    ImGui::Text("Metrology Calibration & Zero Compensation");
    ImGui::Separator();

    ImGui::BeginDisabled(!pod_ok);
    if (ImGui::Button("Zero 4-Wire Short Bar")) {
        engines::CalibrationEngine::PerformZeroCompensation(&sess.Pod(), 0x01, cal_status_msg_);
    }
    ImGui::SameLine();
    if (ImGui::Button("Compensate LCR Open Tweezers")) {
        engines::CalibrationEngine::PerformZeroCompensation(&sess.Pod(), 0x02, cal_status_msg_);
    }
    ImGui::SameLine();
    if (ImGui::Button("Compensate LCR Short Bar")) {
        engines::CalibrationEngine::PerformZeroCompensation(&sess.Pod(), 0x03, cal_status_msg_);
    }

    ImGui::Spacing();
    static const char* kCalQtys[] = {"DC Voltage (V)", "4-Wire Resistor (Ohm)", "Diode Reference (V)"};
    ImGui::SetNextItemWidth(180);
    ImGui::Combo("Standard Type", &std_qty_idx_, kCalQtys, 3);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130);
    ImGui::InputDouble("Std Nominal", &std_nominal_, 0.0, 0.0, "%.4f");
    ImGui::SameLine();
    if (ImGui::Button("Verify Calibration Standard")) {
        const auto q = (std_qty_idx_ == 0) ? core::QuantityType::DcVoltage
                     : (std_qty_idx_ == 1) ? core::QuantityType::Resistance4W
                                           : core::QuantityType::DiodeVf;
        auto res = engines::CalibrationEngine::VerifyReferenceStandard(&sess.Pod(), q, std_nominal_, 0.5);
        cal_status_msg_ = res.message;
    }
    ImGui::EndDisabled();

    if (!pod_ok) {
        ImGui::TextColored(LabPalette::TextMuted, "Connect MAHDI Diag Pod V1 to calibrate or verify reference standards.");
    }
    if (!cal_status_msg_.empty()) {
        ImGui::TextColored(LabPalette::MeasuredTeal, "%s", cal_status_msg_.c_str());
    }
    ImGui::EndChild();
    ImGui::Spacing();

    // Safety Interlock Recovery
    ImGui::BeginChild("hw_safety_clear", ImVec2(0, 120), true);
    ImGui::Text("Safety Fault Latch & Limits");
    ImGui::Separator();
    const auto& lim = sess.Config().SafetyLimits();
    ImGui::Text("Hard OVP Ceiling: %.2f V | Thermal Cutoff: %.1f C | Heartbeat Watchdog: %d ms",
                lim.vbat_hard_ovp_v, lim.thermal_emergency_cutoff_c, lim.heartbeat_timeout_ms);
    if (sess.Safety().State() == core::SafetyState::TrippedFault) {
        ImGui::TextColored(LabPalette::CriticalRed, "TRIPPED: %s", sess.Safety().LastTripReason().c_str());
        ImGui::Checkbox("I confirm the physical short / E-Stop fault has been cleared", &phys_cleared_ack_);
        ImGui::SameLine();
        if (ImGui::Button("Clear Safety Latch")) {
            auto tr = sess.Safety().ClearFaultAndLockSafe(pod_ok || sess.Psu().IsConnected(), phys_cleared_ack_);
            cal_status_msg_ = tr.reason;
            phys_cleared_ack_ = false;
        }
    }
    ImGui::EndChild();
    ImGui::Spacing();

    // SCPI Raw Console
    ImGui::BeginChild("scpi_raw", ImVec2(0, 0), true);
    ImGui::Text("SCPI Bench PSU Raw Command Console");
    ImGui::Separator();
    ImGui::BeginDisabled(!sess.Psu().IsConnected());
    ImGui::SetNextItemWidth(340);
    ImGui::InputText("##scpi_in", scpi_cmd_buf_, sizeof(scpi_cmd_buf_));
    ImGui::SameLine();
    if (ImGui::Button("Send SCPI")) {
        sess.Psu().SendRawCommand(scpi_cmd_buf_, scpi_reply_);
    }
    ImGui::EndDisabled();
    if (!scpi_reply_.empty()) {
        ImGui::Text("Reply: %s", scpi_reply_.c_str());
    }
    ImGui::EndChild();
}

} // namespace mahdi::ui::views
