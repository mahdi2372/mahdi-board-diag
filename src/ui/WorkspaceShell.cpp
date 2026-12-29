#include "ui/WorkspaceShell.hpp"
#include "ui/Theme.hpp"
#include "ui/widgets/EpistemicBadge.hpp"

#include "ui/views/DashboardView.hpp"
#include "ui/views/DeviceConnectionView.hpp"
#include "ui/views/LiveMonitoringView.hpp"
#include "ui/views/MotherboardAnalyzerView.hpp"
#include "ui/views/SchematicGeneratorView.hpp"
#include "ui/views/ComponentTestingView.hpp"
#include "ui/views/PowerFlowView.hpp"
#include "ui/views/FaultDetectionView.hpp"
#include "ui/views/AiAssistantView.hpp"
#include "ui/views/DeviceDatabaseView.hpp"
#include "ui/views/DiagnosticReportsView.hpp"
#include "ui/views/HardwareConfigView.hpp"
#include "ui/views/SettingsView.hpp"

#include <imgui.h>
#include <algorithm>
#include <cstdio>

namespace mahdi::ui {

WorkspaceShell::WorkspaceShell() {
    views_[0]  = std::make_unique<views::DashboardView>();
    views_[1]  = std::make_unique<views::DeviceConnectionView>();
    views_[2]  = std::make_unique<views::LiveMonitoringView>();
    views_[3]  = std::make_unique<views::MotherboardAnalyzerView>();
    views_[4]  = std::make_unique<views::SchematicGeneratorView>();
    views_[5]  = std::make_unique<views::ComponentTestingView>();
    views_[6]  = std::make_unique<views::PowerFlowView>();
    views_[7]  = std::make_unique<views::FaultDetectionView>();
    views_[8]  = std::make_unique<views::AiAssistantView>();
    views_[9]  = std::make_unique<views::DeviceDatabaseView>();
    views_[10] = std::make_unique<views::DiagnosticReportsView>();
    views_[11] = std::make_unique<views::HardwareConfigView>();
    views_[12] = std::make_unique<views::SettingsView>();
}

void WorkspaceShell::SetActiveNavIndex(int idx) {
    if (idx >= 0 && idx < static_cast<int>(views_.size())) {
        active_nav_ = idx;
    }
}

void WorkspaceShell::Render(core::DiagnosticSession& session, ID3D11Device* d3d_dev, ID3D11DeviceContext* d3d_ctx) {
    // Global F12 Emergency Cutoff Shortcut
    if (ImGui::IsKeyPressed(ImGuiKey_F12, false)) {
        session.EmergencyStopAll("Operator triggered F12 Emergency Power Stop");
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::SetNextWindowViewport(vp->ID);

    ImGuiWindowFlags root_flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                                  ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                  ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 8));
    ImGui::Begin("##MahdiRootWorkspace", nullptr, root_flags);
    ImGui::PopStyleVar();

    // Persistent Top Safety & Hardware Telemetry Strip
    ImGui::BeginChild("top_safety_bar", ImVec2(0, 44), true, ImGuiWindowFlags_NoScrollbar);
    ImGui::TextColored(LabPalette::VerifiedBlue, "MAHDI BOARD DIAG");
    ImGui::SameLine();
    ImGui::TextColored(LabPalette::TextMuted, "| %s (%s)",
                       session.ActiveDeviceDisplay().c_str(),
                       session.ActiveBoardRevDisplay().c_str());
    ImGui::SameLine();
    widgets::DrawSafetyStatePill(session.Safety().State());

    const auto frame = session.Measurements().LatestFrame();
    ImGui::SameLine();
    ImGui::PushFont(Theme::MonoFont());
    if (frame.pod_valid || frame.psu_valid) {
        ImGui::TextColored(LabPalette::MeasuredTeal, " %.3fV  %.3fA", frame.vbat_v, frame.current_a);
    } else {
        ImGui::TextColored(LabPalette::UnknownSlate, " --.--V  -.---A");
    }
    ImGui::PopFont();

    // Right-aligned Emergency Stop Button
    const float btn_w = 185.0f;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 12.0f, ImGui::GetWindowWidth() - btn_w - 14.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, LabPalette::CriticalRed);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 0.35f, 0.35f, 1.0f));
    if (ImGui::Button("EMERGENCY STOP (F12)", ImVec2(btn_w, 26))) {
        session.EmergencyStopAll("Operator clicked EMERGENCY STOP");
    }
    ImGui::PopStyleColor(2);
    ImGui::EndChild();

    // Main Split: Left 13-View Navigation Rail + Content Canvas
    ImGui::BeginChild("left_nav_rail", ImVec2(215, 0), true);
    ImGui::TextColored(LabPalette::TextMuted, "DIAGNOSTIC WORKFLOW");
    ImGui::Separator();

    const size_t n_findings = session.Findings().size();
    for (int i = 0; i < static_cast<int>(views_.size()); ++i) {
        const bool selected = (i == active_nav_);
        if (selected) {
            ImGui::PushStyleColor(ImGuiCol_Button, LabPalette::VerifiedBlue);
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        }

        char label[64]{};
        if (i == 7 && n_findings > 0) {
            snprintf(label, sizeof(label), "%s (%zu)", views_[i]->Title(), n_findings);
        } else {
            snprintf(label, sizeof(label), "%s", views_[i]->Title());
        }

        if (ImGui::Button(label, ImVec2(-1, 30))) {
            active_nav_ = i;
        }
        ImGui::PopStyleColor();
    }
    ImGui::EndChild();

    ImGui::SameLine();

    ImGui::BeginChild("active_view_host", ImVec2(0, 0), false);
    views::UiRenderContext rctx{session, d3d_dev, d3d_ctx, &active_nav_};
    views_[static_cast<size_t>(active_nav_)]->Render(rctx);
    ImGui::EndChild();

    ImGui::End();
}

} // namespace mahdi::ui
