#include "ui/widgets/PcbCanvasWidget.hpp"
#include "ui/Theme.hpp"
#include <algorithm>
#include <cstdio>

namespace mahdi::ui::widgets {

void PcbCanvasWidget::Render(const char* id,
                             ImVec2 size,
                             ID3D11ShaderResourceView* board_srv,
                             int img_w,
                             int img_h,
                             ID3D11ShaderResourceView* thermal_srv,
                             float thermal_alpha,
                             const std::vector<db::ComponentRecord>& verified_comps,
                             const std::vector<vision::DetectedSmdComponent>& ai_dets,
                             int& io_selected_comp_idx,
                             bool& out_clicked_norm_pt,
                             ImVec2& out_norm_pt) {
    out_clicked_norm_pt = false;
    ImGui::BeginChild(id, size, true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    const ImVec2 canvas_p0 = ImGui::GetCursorScreenPos();
    const ImVec2 canvas_sz = ImGui::GetContentRegionAvail();
    ImGui::InvisibleButton("##pcb_canvas_hit", canvas_sz,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();

    if (hovered) {
        const float wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0.0f) {
            zoom_ = std::clamp(zoom_ * (wheel > 0.0f ? 1.15f : 0.87f), 0.25f, 12.0f);
        }
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Right) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
            const ImVec2 delta = ImGui::GetIO().MouseDelta;
            pan_.x += delta.x;
            pan_.y += delta.y;
        }
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(canvas_p0, ImVec2(canvas_p0.x + canvas_sz.x, canvas_p0.y + canvas_sz.y), true);
    dl->AddRectFilled(canvas_p0, ImVec2(canvas_p0.x + canvas_sz.x, canvas_p0.y + canvas_sz.y),
                      IM_COL32(10, 14, 20, 255));

    // Subtle engineering grid
    for (float gx = 0; gx < canvas_sz.x; gx += 32.0f) {
        dl->AddLine(ImVec2(canvas_p0.x + gx, canvas_p0.y),
                    ImVec2(canvas_p0.x + gx, canvas_p0.y + canvas_sz.y),
                    IM_COL32(28, 38, 52, 120));
    }
    for (float gy = 0; gy < canvas_sz.y; gy += 32.0f) {
        dl->AddLine(ImVec2(canvas_p0.x, canvas_p0.y + gy),
                    ImVec2(canvas_p0.x + canvas_sz.x, canvas_p0.y + gy),
                    IM_COL32(28, 38, 52, 120));
    }

    const float base_w = (img_w > 0 && img_h > 0) ? static_cast<float>(img_w) : 800.0f;
    const float base_h = (img_w > 0 && img_h > 0) ? static_cast<float>(img_h) : 500.0f;
    const float fit_scale = std::min(canvas_sz.x / base_w, canvas_sz.y / base_h) * 0.92f * zoom_;
    const float draw_w = base_w * fit_scale;
    const float draw_h = base_h * fit_scale;

    const ImVec2 img_p0(canvas_p0.x + (canvas_sz.x - draw_w) * 0.5f + pan_.x,
                        canvas_p0.y + (canvas_sz.y - draw_h) * 0.5f + pan_.y);
    const ImVec2 img_p1(img_p0.x + draw_w, img_p0.y + draw_h);

    if (board_srv) {
        dl->AddImage(reinterpret_cast<ImTextureID>(board_srv), img_p0, img_p1);
    } else {
        dl->AddRect(img_p0, img_p1, IM_COL32(60, 80, 105, 255), 4.0f, 0, 1.5f);
        dl->AddText(ImVec2(img_p0.x + 20, img_p0.y + 20), IM_COL32(140, 160, 185, 255),
                    "No motherboard image imported yet.\nUse 'Import Board Photo' or open Live Microscope.");
    }

    if (thermal_srv && thermal_alpha > 0.01f) {
        const ImU32 tint = IM_COL32(255, 255, 255, static_cast<int>(std::clamp(thermal_alpha, 0.0f, 1.0f) * 255.0f));
        dl->AddImage(reinterpret_cast<ImTextureID>(thermal_srv), img_p0, img_p1, ImVec2(0, 0), ImVec2(1, 1), tint);
    }

    // Verified / DB Components (Solid Blue)
    for (size_t i = 0; i < verified_comps.size(); ++i) {
        const auto& c = verified_comps[i];
        const ImVec2 b0(img_p0.x + static_cast<float>(c.bbox_x) * draw_w,
                        img_p0.y + static_cast<float>(c.bbox_y) * draw_h);
        const ImVec2 b1(b0.x + std::max(8.0f, static_cast<float>(c.bbox_w) * draw_w),
                        b0.y + std::max(8.0f, static_cast<float>(c.bbox_h) * draw_h));
        const bool sel = (static_cast<int>(i) == io_selected_comp_idx);
        const ImU32 col = (c.epistemic_tier == core::EpistemicTier::Verified)
            ? IM_COL32(59, 130, 246, 255)
            : IM_COL32(100, 116, 139, 255);
        dl->AddRect(b0, b1, sel ? IM_COL32(0, 210, 160, 255) : col, 2.0f, 0, sel ? 2.5f : 1.5f);
        dl->AddText(ImVec2(b0.x, b0.y - 14.0f), col, c.designator.c_str());

        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            const ImVec2 mp = ImGui::GetMousePos();
            if (mp.x >= b0.x && mp.x <= b1.x && mp.y >= b0.y && mp.y <= b1.y) {
                io_selected_comp_idx = static_cast<int>(i);
            }
        }
    }

    // AI Inferred Detections (Amber with confidence %)
    for (const auto& d : ai_dets) {
        const ImVec2 b0(img_p0.x + d.norm_x * draw_w, img_p0.y + d.norm_y * draw_h);
        const ImVec2 b1(b0.x + std::max(6.0f, d.norm_w * draw_w), b0.y + std::max(6.0f, d.norm_h * draw_h));
        dl->AddRect(b0, b1, IM_COL32(245, 158, 11, 230), 1.0f, 0, 1.5f);
        char lbl[48]{};
        snprintf(lbl, sizeof(lbl), "%s %.0f%%", d.temp_id.c_str(), d.confidence * 100.0f);
        dl->AddText(ImVec2(b0.x, b1.y + 1.0f), IM_COL32(245, 158, 11, 255), lbl);
    }

    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && draw_w > 1.0f && draw_h > 1.0f) {
        const ImVec2 mp = ImGui::GetMousePos();
        if (mp.x >= img_p0.x && mp.x <= img_p1.x && mp.y >= img_p0.y && mp.y <= img_p1.y) {
            out_clicked_norm_pt = true;
            out_norm_pt.x = (mp.x - img_p0.x) / draw_w;
            out_norm_pt.y = (mp.y - img_p0.y) / draw_h;
        }
    }

    dl->PopClipRect();
    ImGui::EndChild();
}

} // namespace mahdi::ui::widgets
