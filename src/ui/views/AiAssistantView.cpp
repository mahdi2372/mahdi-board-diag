#include "ui/views/AiAssistantView.hpp"
#include "ui/Theme.hpp"
#include "ui/widgets/EpistemicBadge.hpp"
#include <imgui.h>
#include <algorithm>
#include <sstream>

namespace mahdi::ui::views {

void AiAssistantView::GenerateGroundedGuidance(UiRenderContext& ctx, const std::string& prompt) {
    auto& sess = ctx.session;
    const auto frame = sess.Measurements().LatestFrame();
    const auto findings = sess.Findings();
    const auto ort_status = sess.Onnx().Status();

    std::ostringstream oss;
    oss << "[GROUNDED ANALYSIS | " << sess.ActiveDeviceDisplay() << " | " << sess.ActiveBoardRevDisplay() << "]\n";
    oss << "Query: " << prompt << "\n";
    oss << "ONNX Vision Engine: " << ort_status.status_message << "\n";

    if (frame.pod_valid || frame.psu_valid) {
        oss << "Live Hardware Reading (MEASURED): V=" << frame.vbat_v << " V, I=" << frame.current_a
            << " A, Temp=" << (frame.thermal_valid ? std::to_string(frame.board_max_temp_c) + " C" : "N/A") << "\n";
    } else {
        oss << "Live Hardware Reading: UNKNOWN (No Pod or SCPI PSU connected — cannot measure board electrically).\n";
    }

    if (findings.empty()) {
        oss << "Recommended Next Workflow Step:\n"
            << "  1. Confirm ESD board mount & connect MAHDI Diag Pod V1.\n"
            << "  2. Run Cold Primary Short Check (dry-circuit <=0.45V) before applying any VBAT/VPH_PWR bias.\n"
            << "  3. Import verified boardview/rail ranges in Device Database if reference thresholds are missing.\n";
    } else {
        oss << "Active Session Findings (" << findings.size() << "):\n";
        for (const auto& f : findings) {
            oss << "  - [" << core::EpistemicLabel(f.tier) << "] " << f.title << "\n";
            if (!f.confirmation_steps.empty()) {
                oss << "    Next confirmation: " << f.confirmation_steps.front() << "\n";
            }
        }
    }

    if (sess.ActiveBoardRevId() > 0) {
        const auto kfs = sess.Devices().ListKnownFaults(sess.ActiveBoardRevId());
        if (!kfs.empty()) {
            oss << "Matching Known Repair Cases in DB (" << kfs.size() << "):\n";
            for (size_t i = 0; i < std::min<size_t>(kfs.size(), 3); ++i) {
                oss << "  * " << kfs[i].fault_title << " -> " << kfs[i].confirmation_steps << "\n";
            }
        }
    }

    transcript_.push_back(oss.str());
}

void AiAssistantView::Render(UiRenderContext& ctx) {
    const auto ort = ctx.session.Onnx().Status();
    ImGui::BeginChild("ai_hdr", ImVec2(0, 72), true);
    ImGui::Text("Offline Grounded Diagnostic Assistant & ONNX Vision Inspector");
    widgets::DrawEpistemicBadge(core::EpistemicTier::Inferred, "NEVER FABRICATES MEASUREMENTS");
    ImGui::SameLine();
    ImGui::TextColored(ort.model_loaded ? LabPalette::MeasuredTeal : LabPalette::InferredAmber,
                       "ONNX: %s", ort.status_message.c_str());
    ImGui::EndChild();
    ImGui::Spacing();

    ImGui::BeginChild("ai_chat", ImVec2(0, -64), true);
    if (transcript_.empty()) {
        ImGui::TextColored(LabPalette::TextMuted,
            "Ask a diagnostic question or trigger grounded session guidance below.\n"
            "All answers cite only active MEASURED telemetry, VERIFIED database specs, and ONNX inferences.");
    }
    for (const auto& msg : transcript_) {
        ImGui::TextWrapped("%s", msg.c_str());
        ImGui::Separator();
    }
    ImGui::EndChild();

    ImGui::SetNextItemWidth(-210.0f);
    bool submit = ImGui::InputText("##ai_q", query_buf_, sizeof(query_buf_), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button("Analyze Session", ImVec2(130, 0)) || submit) {
        std::string q = query_buf_[0] ? query_buf_ : "Summarize active session state and next confirmation steps.";
        GenerateGroundedGuidance(ctx, q);
        query_buf_[0] = '\0';
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear", ImVec2(65, 0))) {
        transcript_.clear();
    }
}

} // namespace mahdi::ui::views
