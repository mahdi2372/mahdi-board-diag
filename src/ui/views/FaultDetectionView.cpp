#include "ui/views/FaultDetectionView.hpp"
#include "ui/Theme.hpp"
#include "ui/widgets/EpistemicBadge.hpp"
#include <cstdio>
#include <imgui.h>

namespace mahdi::ui::views {

void FaultDetectionView::Render(UiRenderContext& ctx) {
    auto& sess = ctx.session;
    if (ImGui::Button("Run Multi-Modal Fault Correlation")) {
        sess.RunFaultAnalysis();
    }
    ImGui::SameLine();
    ImGui::TextColored(LabPalette::TextMuted,
        "Strict Rule: Confirmed Abnormalities require calibrated hardware vs verified specs; AI hypotheses always require confirmation.");
    ImGui::Separator();

    const auto findings = sess.Findings();

    ImGui::Columns(2, "fault_cols", true);

    // Left Column: Confirmed Abnormalities
    ImGui::BeginChild("col_confirmed", ImVec2(0, 0), true);
    ImGui::TextColored(LabPalette::CriticalRed, "CONFIRMED ELECTRICAL ABNORMALITIES (MEASURED vs VERIFIED)");
    ImGui::Separator();
    int conf_cnt = 0;
    for (const auto& f : findings) {
        if (f.finding_class != core::FindingClass::ConfirmedAbnormality) continue;
        ++conf_cnt;
        ImGui::PushID(static_cast<int>(f.db_id + conf_cnt * 100));
        ImGui::TextColored(LabPalette::CriticalRed, "%s", f.title.c_str());
        widgets::DrawEpistemicBadge(core::EpistemicTier::Measured, "100% FACT");
        ImGui::TextWrapped("%s", f.evidence_summary.c_str());
        ImGui::Separator();
        ImGui::PopID();
    }
    if (conf_cnt == 0) {
        ImGui::TextColored(LabPalette::TextMuted,
            "No confirmed out-of-tolerance hardware measurements compared against verified device references.");
    }
    ImGui::EndChild();
    ImGui::NextColumn();

    // Right Column: Suspected Root Causes
    ImGui::BeginChild("col_suspected", ImVec2(0, 0), true);
    ImGui::TextColored(LabPalette::InferredAmber, "SUSPECTED ROOT CAUSES & CONFIRMATION TESTS (INFERRED)");
    ImGui::Separator();
    int susp_cnt = 0;
    for (const auto& f : findings) {
        if (f.finding_class != core::FindingClass::SuspectedFault) continue;
        ++susp_cnt;
        ImGui::PushID(static_cast<int>(f.db_id + susp_cnt * 1000));
        ImGui::TextColored(LabPalette::InferredAmber, "%s", f.title.c_str());
        char pct[32]{};
        snprintf(pct, sizeof(pct), "%.0f%% LIKELIHOOD", f.confidence_pct);
        widgets::DrawEpistemicBadge(core::EpistemicTier::Inferred, pct);
        ImGui::ProgressBar(static_cast<float>(f.confidence_pct / 100.0), ImVec2(-1, 10));
        ImGui::TextWrapped("%s", f.evidence_summary.c_str());
        ImGui::TextColored(LabPalette::TextMuted, "Mandatory Confirmation Checklist:");
        for (const auto& step : f.confirmation_steps) {
            ImGui::BulletText("%s", step.c_str());
        }
        if (f.db_id > 0) {
            if (ImGui::SmallButton("Mark Confirmed by Lift")) {
                sess.Sessions().UpdateFindingResolution(f.db_id, "CONFIRMED_BY_LIFT");
                sess.RunFaultAnalysis();
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Mark Repaired")) {
                sess.Sessions().UpdateFindingResolution(f.db_id, "REPAIRED");
            }
        }
        ImGui::Separator();
        ImGui::PopID();
    }
    if (susp_cnt == 0) {
        ImGui::TextColored(LabPalette::TextMuted,
            "No inferred fault candidates generated yet.");
    }
    ImGui::EndChild();
    ImGui::Columns(1);
}

} // namespace mahdi::ui::views
