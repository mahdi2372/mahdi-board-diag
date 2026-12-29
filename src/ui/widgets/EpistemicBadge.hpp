#pragma once

#include "core/EpistemicTypes.hpp"
#include "ui/Theme.hpp"
#include <cstdio>
#include <imgui.h>

namespace mahdi::ui::widgets {

inline ImVec4 TierColor(core::EpistemicTier tier) {
    switch (tier) {
    case core::EpistemicTier::Measured: return LabPalette::MeasuredTeal;
    case core::EpistemicTier::Verified: return LabPalette::VerifiedBlue;
    case core::EpistemicTier::Inferred: return LabPalette::InferredAmber;
    case core::EpistemicTier::Unknown:  return LabPalette::UnknownSlate;
    }
    return LabPalette::UnknownSlate;
}

inline void DrawEpistemicBadge(core::EpistemicTier tier, const char* custom_suffix = nullptr) {
    const ImVec4 col = TierColor(tier);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(col.x, col.y, col.z, 0.18f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(col.x, col.y, col.z, 0.25f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(col.x, col.y, col.z, 0.25f));
    ImGui::PushStyleColor(ImGuiCol_Border, col);
    ImGui::PushStyleColor(ImGuiCol_Text, col);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 2.0f));
    char label[64]{};
    if (custom_suffix) {
        snprintf(label, sizeof(label), "%s | %s", core::EpistemicLabel(tier), custom_suffix);
    } else {
        snprintf(label, sizeof(label), "%s", core::EpistemicLabel(tier));
    }
    ImGui::SmallButton(label);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(5);
}

inline void DrawSafetyStatePill(core::SafetyState st) {
    ImVec4 col = LabPalette::UnknownSlate;
    switch (st) {
    case core::SafetyState::Disconnected: col = LabPalette::UnknownSlate; break;
    case core::SafetyState::LockedSafe:   col = LabPalette::VerifiedBlue; break;
    case core::SafetyState::ColdTestOnly: col = LabPalette::MeasuredTeal; break;
    case core::SafetyState::HotArmed:     col = LabPalette::InferredAmber; break;
    case core::SafetyState::TrippedFault: col = LabPalette::CriticalRed; break;
    }
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(col.x, col.y, col.z, 0.22f));
    ImGui::PushStyleColor(ImGuiCol_Border, col);
    ImGui::PushStyleColor(ImGuiCol_Text, col);
    ImGui::Button(core::SafetyStateLabel(st));
    ImGui::PopStyleColor(3);
}

} // namespace mahdi::ui::widgets
