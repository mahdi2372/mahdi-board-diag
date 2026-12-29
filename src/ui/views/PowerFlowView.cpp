#include "ui/views/PowerFlowView.hpp"
#include "ui/Theme.hpp"
#include "ui/widgets/EpistemicBadge.hpp"
#include <imgui.h>
#include <cstdio>

namespace mahdi::ui::views {

void PowerFlowView::Render(UiRenderContext& ctx) {
    auto& pf = ctx.session.PowerFlow();
    const auto& nodes = pf.Nodes();
    const auto& edges = pf.Edges();

    ImGui::Text("Power Rail Topology & Live Energy Flow (Model-Specific Docs + Hardware Telemetry)");
    ImGui::Separator();

    // Interactive topological graph canvas
    ImGui::BeginChild("pf_canvas", ImVec2(0, 380), true);
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    auto find_node = [&](const std::string& name) -> const engines::PowerFlowNode* {
        for (const auto& n : nodes) if (n.rail_name == name) return &n;
        return nullptr;
    };

    for (const auto& e : edges) {
        const auto* a = find_node(e.from_rail);
        const auto* b = find_node(e.to_rail);
        if (!a || !b) continue;
        const ImVec2 pa(p0.x + static_cast<float>(a->canvas_x) + 170.0f,
                        p0.y + static_cast<float>(a->canvas_y) + 36.0f);
        const ImVec2 pb(p0.x + static_cast<float>(b->canvas_x),
                        p0.y + static_cast<float>(b->canvas_y) + 36.0f);
        const ImU32 ecol = (e.tier == core::EpistemicTier::Verified)
            ? IM_COL32(59, 130, 246, 230) : IM_COL32(100, 116, 139, 180);
        dl->AddBezierCubic(pa, ImVec2(pa.x + 50, pa.y), ImVec2(pb.x - 50, pb.y), pb, ecol, 2.5f);
    }

    for (const auto& n : nodes) {
        const ImVec2 np0(p0.x + static_cast<float>(n.canvas_x), p0.y + static_cast<float>(n.canvas_y));
        const ImVec2 np1(np0.x + 170.0f, np0.y + 72.0f);

        ImU32 border = IM_COL32(100, 116, 139, 255);
        if (n.health == engines::RailHealthState::Normal) border = IM_COL32(0, 210, 160, 255);
        else if (n.health == engines::RailHealthState::ShortedCold || n.health == engines::RailHealthState::Overvolt)
            border = IM_COL32(239, 68, 68, 255);
        else if (n.health == engines::RailHealthState::Undervolt)
            border = IM_COL32(245, 158, 11, 255);

        dl->AddRectFilled(np0, np1, IM_COL32(19, 26, 34, 245), 6.0f);
        dl->AddRect(np0, np1, border, 6.0f, 0, 2.0f);
        dl->AddText(ImVec2(np0.x + 8, np0.y + 6), IM_COL32(230, 237, 243, 255), n.rail_name.c_str());

        char line1[64]{}, line2[64]{};
        if (n.has_live_voltage) {
            snprintf(line1, sizeof(line1), "%.3f V | %.3f A", n.measured_v, n.measured_i_a);
        } else if (n.has_nominal_v) {
            snprintf(line1, sizeof(line1), "Ref: %.2f V | Unmeasured", n.nominal_v);
        } else {
            snprintf(line1, sizeof(line1), "UNMEASURED");
        }
        snprintf(line2, sizeof(line2), "State: %s", engines::PowerFlowEngine::HealthLabel(n.health));
        dl->AddText(ImVec2(np0.x + 8, np0.y + 26), IM_COL32(170, 190, 210, 255), line1);
        dl->AddText(ImVec2(np0.x + 8, np0.y + 46), border, line2);
    }
    ImGui::EndChild();
    ImGui::Spacing();

    // Rail table
    if (ImGui::BeginTable("pf_tbl", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("Rail Name");
        ImGui::TableSetupColumn("Category");
        ImGui::TableSetupColumn("Doc Tier");
        ImGui::TableSetupColumn("Nominal (V)");
        ImGui::TableSetupColumn("Measured V / Ohm");
        ImGui::TableSetupColumn("Health");
        ImGui::TableHeadersRow();
        for (const auto& n : nodes) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(n.rail_name.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(n.category.c_str());
            ImGui::TableNextColumn(); widgets::DrawEpistemicBadge(n.doc_tier);
            ImGui::TableNextColumn();
            if (n.has_nominal_v) ImGui::Text("%.2f V", n.nominal_v); else ImGui::TextUnformatted("UNKNOWN");
            ImGui::TableNextColumn();
            if (n.has_live_voltage) ImGui::Text("%.3f V", n.measured_v);
            else if (n.has_cold_resistance) ImGui::Text("%.3f Ohm", n.measured_ohms);
            else ImGui::TextUnformatted("UNKNOWN");
            ImGui::TableNextColumn(); ImGui::TextUnformatted(engines::PowerFlowEngine::HealthLabel(n.health));
        }
        ImGui::EndTable();
    }
    (void)rail_name_buf_;
    (void)manual_ohm_;
}

} // namespace mahdi::ui::views
