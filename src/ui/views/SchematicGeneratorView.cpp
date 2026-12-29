#include "ui/views/SchematicGeneratorView.hpp"
#include "ui/Theme.hpp"
#include "ui/widgets/EpistemicBadge.hpp"
#include <imgui.h>
#include <algorithm>

namespace mahdi::ui::views {

void SchematicGeneratorView::Render(UiRenderContext& ctx) {
    auto& builder = ctx.session.Schematic();

    ImGui::BeginChild("sch_bar", ImVec2(0, 44), true);
    ImGui::Text("Verified Net Graph (%zu nodes, %zu wires, %zu UNKNOWN pins)",
                builder.Nodes().size(), builder.Wires().size(), builder.UnknownPinCount());
    ImGui::SameLine();
    if (ImGui::Button("Reload from Board DB")) {
        ctx.session.RefreshRevisionData();
        status_msg_ = "Rebuilt schematic from verified boardview/continuity data.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset View")) canvas_.ResetView();
    if (!status_msg_.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(LabPalette::MeasuredTeal, " %s", status_msg_.c_str());
    }
    ImGui::EndChild();

    ImGui::Columns(2, "sch_split", true);
    ImGui::SetColumnWidth(0, ImGui::GetWindowWidth() * 0.72f);

    canvas_.Render("sch_canvas_view", ImVec2(0, 0), builder, selected_node_idx_);

    ImGui::NextColumn();
    ImGui::BeginChild("sch_editor", ImVec2(0, 0), true);
    ImGui::Text("Manual Schematic Authoring");
    ImGui::TextWrapped("Notice: Optical photos never reveal inner PCB layers. Only verified continuity or imported boardviews draw solid blue wires.");
    ImGui::Separator();

    ImGui::InputText("Node Desig", new_node_desig_, sizeof(new_node_desig_));
    ImGui::InputText("Node Type", new_node_type_, sizeof(new_node_type_));
    if (ImGui::Button("Add Manual Node")) {
        builder.AddManualNode(new_node_desig_, new_node_type_, 120.0f, 120.0f);
        status_msg_ = std::string("Added node ") + new_node_desig_;
    }

    ImGui::Separator();
    ImGui::Text("Connect Verified / Continuity Wire");
    ImGui::InputInt("Node A Idx", &wire_node_a_);
    ImGui::InputInt("Pin A Idx", &wire_pin_a_);
    ImGui::InputInt("Node B Idx", &wire_node_b_);
    ImGui::InputInt("Pin B Idx", &wire_pin_b_);
    ImGui::InputText("Net Name", wire_net_name_, sizeof(wire_net_name_));
    static const char* kWireTiers[] = {"VERIFIED (Continuity/Doc)", "INFERRED (Suspected Trace)"};
    ImGui::Combo("Wire Tier", &wire_tier_idx_, kWireTiers, 2);
    if (ImGui::Button("Connect Pins")) {
        const auto tier = (wire_tier_idx_ == 0) ? core::EpistemicTier::Verified : core::EpistemicTier::Inferred;
        if (builder.ConnectPinsManual(
                static_cast<size_t>(std::max(0, wire_node_a_)),
                static_cast<size_t>(std::max(0, wire_pin_a_)),
                static_cast<size_t>(std::max(0, wire_node_b_)),
                static_cast<size_t>(std::max(0, wire_pin_b_)),
                wire_net_name_, tier)) {
            status_msg_ = std::string("Connected net ") + wire_net_name_;
        } else {
            status_msg_ = "Invalid node/pin indices for connection.";
        }
    }

    ImGui::Separator();
    if (selected_node_idx_ >= 0 && static_cast<size_t>(selected_node_idx_) < builder.Nodes().size()) {
        const auto& n = builder.Nodes()[static_cast<size_t>(selected_node_idx_)];
        ImGui::Text("Selected Node #%d: %s", selected_node_idx_, n.designator.c_str());
        ImGui::Text("Type: %s | Val: %s", n.comp_type.c_str(), n.nominal_value.c_str());
        widgets::DrawEpistemicBadge(n.tier);
    }

    ImGui::EndChild();
    ImGui::Columns(1);
}

} // namespace mahdi::ui::views
