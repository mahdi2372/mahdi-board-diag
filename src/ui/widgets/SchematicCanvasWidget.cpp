#include "ui/widgets/SchematicCanvasWidget.hpp"
#include <algorithm>
#include <cmath>

namespace mahdi::ui::widgets {

void SchematicCanvasWidget::Render(const char* id,
                                   ImVec2 size,
                                   vision::SchematicBuilder& builder,
                                   int& io_selected_node_idx) {
    ImGui::BeginChild(id, size, true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    ImGui::InvisibleButton("##sch_canvas", avail,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();

    if (hovered) {
        const float wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0.0f) {
            zoom_ = std::clamp(zoom_ * (wheel > 0.0f ? 1.12f : 0.89f), 0.3f, 3.0f);
        }
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Right) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
            pan_.x += ImGui::GetIO().MouseDelta.x;
            pan_.y += ImGui::GetIO().MouseDelta.y;
        }
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(p0, ImVec2(p0.x + avail.x, p0.y + avail.y), true);
    dl->AddRectFilled(p0, ImVec2(p0.x + avail.x, p0.y + avail.y), IM_COL32(11, 15, 20, 255));

    const float step = 28.0f * zoom_;
    for (float x = fmodf(pan_.x, step); x < avail.x; x += step) {
        dl->AddLine(ImVec2(p0.x + x, p0.y), ImVec2(p0.x + x, p0.y + avail.y), IM_COL32(25, 34, 46, 140));
    }
    for (float y = fmodf(pan_.y, step); y < avail.y; y += step) {
        dl->AddLine(ImVec2(p0.x, p0.y + y), ImVec2(p0.x + avail.x, p0.y + y), IM_COL32(25, 34, 46, 140));
    }

    auto to_screen = [&](float wx, float wy) -> ImVec2 {
        return ImVec2(p0.x + pan_.x + wx * zoom_, p0.y + pan_.y + wy * zoom_);
    };

    auto& nodes = builder.MutableNodes();
    const auto& wires = builder.Wires();

    auto pin_screen_pos = [&](size_t ni, size_t pi) -> ImVec2 {
        if (ni >= nodes.size()) return p0;
        const auto& n = nodes[ni];
        const float px = n.x + n.width;
        const float py = n.y + 34.0f + static_cast<float>(pi) * 18.0f;
        return to_screen(px, py);
    };

    // Orthogonal Manhattan wire routing with epistemic styling
    for (const auto& w : wires) {
        const ImVec2 a = pin_screen_pos(w.node_a_idx, w.pin_a_idx);
        const ImVec2 b = pin_screen_pos(w.node_b_idx, w.pin_b_idx);
        const float mid_x = (a.x + b.x) * 0.5f;

        ImU32 wcol = IM_COL32(100, 116, 139, 220);
        if (w.tier == core::EpistemicTier::Verified) wcol = IM_COL32(59, 130, 246, 235);
        else if (w.tier == core::EpistemicTier::Inferred) wcol = IM_COL32(245, 158, 11, 220);
        else if (w.tier == core::EpistemicTier::Measured) wcol = IM_COL32(0, 210, 160, 235);

        if (w.tier == core::EpistemicTier::Verified || w.tier == core::EpistemicTier::Measured) {
            dl->AddLine(a, ImVec2(mid_x, a.y), wcol, 2.0f);
            dl->AddLine(ImVec2(mid_x, a.y), ImVec2(mid_x, b.y), wcol, 2.0f);
            dl->AddLine(ImVec2(mid_x, b.y), b, wcol, 2.0f);
        } else {
            // Dashed representation for INFERRED / UNKNOWN connections
            const int segs = 12;
            for (int s = 0; s < segs; s += 2) {
                const float t0 = static_cast<float>(s) / segs;
                const float t1 = static_cast<float>(s + 1) / segs;
                dl->AddLine(ImVec2(a.x + (b.x - a.x) * t0, a.y + (b.y - a.y) * t0),
                            ImVec2(a.x + (b.x - a.x) * t1, a.y + (b.y - a.y) * t1),
                            wcol, 1.5f);
            }
        }
        dl->AddText(ImVec2(mid_x + 4, (a.y + b.y) * 0.5f - 12), wcol, w.net_name.c_str());
    }

    const ImVec2 mp = ImGui::GetMousePos();
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        dragging_node_ = -1;
    }

    for (size_t i = 0; i < nodes.size(); ++i) {
        auto& n = nodes[i];
        const ImVec2 np0 = to_screen(n.x, n.y);
        const ImVec2 np1 = to_screen(n.x + n.width, n.y + n.height);

        const bool selected = (static_cast<int>(i) == io_selected_node_idx);
        const ImU32 border = selected ? IM_COL32(0, 210, 160, 255)
            : (n.tier == core::EpistemicTier::Verified ? IM_COL32(59, 130, 246, 255) : IM_COL32(100, 116, 139, 255));

        dl->AddRectFilled(np0, np1, IM_COL32(19, 26, 34, 245), 4.0f);
        dl->AddRectFilled(np0, ImVec2(np1.x, np0.y + 22.0f * zoom_), IM_COL32(28, 39, 53, 255), 4.0f);
        dl->AddRect(np0, np1, border, 4.0f, 0, selected ? 2.2f : 1.2f);
        dl->AddText(ImVec2(np0.x + 6, np0.y + 4), IM_COL32(230, 237, 243, 255), n.designator.c_str());

        for (size_t pi = 0; pi < n.pins.size(); ++pi) {
            const auto& pin = n.pins[pi];
            const ImVec2 pp = pin_screen_pos(i, pi);
            const bool unmapped = (pin.net_id == 0 && pin.net_name.empty());
            const ImU32 pcol = unmapped ? IM_COL32(245, 158, 11, 255) : IM_COL32(0, 210, 160, 255);
            dl->AddCircleFilled(pp, 4.0f * zoom_, pcol);
            dl->AddText(ImVec2(np0.x + 8, pp.y - 7), IM_COL32(180, 195, 215, 255),
                        (pin.pin_number + (pin.net_name.empty() ? " [UNK]" : (" " + pin.net_name))).c_str());
        }

        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
            mp.x >= np0.x && mp.x <= np1.x && mp.y >= np0.y && mp.y <= np1.y) {
            io_selected_node_idx = static_cast<int>(i);
            dragging_node_ = static_cast<int>(i);
        }
    }

    if (dragging_node_ >= 0 && static_cast<size_t>(dragging_node_) < nodes.size() &&
        ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        const ImVec2 d = ImGui::GetIO().MouseDelta;
        nodes[static_cast<size_t>(dragging_node_)].x += d.x / zoom_;
        nodes[static_cast<size_t>(dragging_node_)].y += d.y / zoom_;
    }

    dl->PopClipRect();
    ImGui::EndChild();
}

} // namespace mahdi::ui::widgets
