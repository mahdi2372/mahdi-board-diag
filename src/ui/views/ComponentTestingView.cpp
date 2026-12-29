#include "ui/views/ComponentTestingView.hpp"
#include "ui/Theme.hpp"
#include "ui/widgets/EpistemicBadge.hpp"
#include <imgui.h>
#include <algorithm>

namespace mahdi::ui::views {

void ComponentTestingView::Render(UiRenderContext& ctx) {
    const auto& profiles = engines::ComponentTestEngine::AllProfiles();
    ImGui::Columns(2, "comp_test_cols", true);
    ImGui::SetColumnWidth(0, 290.0f);

    ImGui::BeginChild("comp_mod_list", ImVec2(0, 0), true);
    ImGui::Text("10 Diagnostic Test Modules");
    ImGui::Separator();
    for (int i = 0; i < static_cast<int>(profiles.size()); ++i) {
        if (ImGui::Selectable(profiles[i].name, i == selected_module_idx_)) {
            selected_module_idx_ = i;
            has_result_ = false;
        }
    }
    ImGui::EndChild();
    ImGui::NextColumn();

    const auto& prof = profiles[static_cast<size_t>(selected_module_idx_)];
    ImGui::BeginChild("comp_detail", ImVec2(0, 0), true);
    ImGui::TextColored(LabPalette::VerifiedBlue, "%s", prof.name);
    ImGui::Separator();

    ImGui::TextWrapped("Required Instrument: %s", prof.required_instrument);
    ImGui::TextWrapped("Testing Method: %s", prof.testing_method);
    ImGui::TextWrapped("Measurement Range: %s", prof.measurement_range);
    ImGui::TextWrapped("Calibration Req: %s", prof.calibration_reqs);
    ImGui::PushStyleColor(ImGuiCol_Text, LabPalette::InferredAmber);
    ImGui::TextWrapped("In-Circuit Limitation: %s", prof.in_circuit_limitations);
    ImGui::PopStyleColor();
    ImGui::TextWrapped("Out-of-Circuit Req: %s", prof.out_of_circuit_reqs);
    ImGui::Separator();

    ImGui::Checkbox("In-Circuit Mode (On Motherboard)", &in_circuit_);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110);
    ImGui::InputInt("Pod Channel", &channel_);
    ImGui::Checkbox("Compare Against Verified Nominal", &has_ref_);
    if (has_ref_) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(120);
        ImGui::InputDouble("Nominal", &nominal_val_, 0.0, 0.0, "%.4g");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(100);
        ImGui::InputDouble("Tol %", &tol_pct_, 0.0, 0.0, "%.1f");
    }

    const bool pod_ok = ctx.session.Pod().IsConnected();
    if (!pod_ok) {
        ImGui::TextColored(LabPalette::CriticalRed,
            "Hardware Required: Connect MAHDI Diag Pod V1 to execute physical measurement.");
    }
    ImGui::BeginDisabled(!pod_ok);
    if (ImGui::Button("Run Hardware Component Test", ImVec2(240, 32))) {
        ctx.session.RunComponentTest(
            prof.module, in_circuit_, static_cast<uint16_t>(std::max(0, channel_)),
            nominal_val_, tol_pct_, has_ref_, last_result_);
        has_result_ = true;
    }
    ImGui::EndDisabled();

    if (has_result_) {
        ImGui::Spacing();
        ImGui::Separator();
        widgets::DrawEpistemicBadge(last_result_.epistemic_tier);
        ImGui::SameLine();
        ImGui::Text("Confidence: %.0f%%", last_result_.confidence_pct);
        ImGui::TextWrapped("Result: %s", last_result_.summary.c_str());
        if (!last_result_.confirmation_note.empty()) {
            ImGui::TextColored(LabPalette::InferredAmber, "Confirmation Action: %s",
                               last_result_.confirmation_note.c_str());
        }
    }

    ImGui::EndChild();
    ImGui::Columns(1);
}

} // namespace mahdi::ui::views
