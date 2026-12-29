#pragma once

#include "db/DeviceRepository.hpp"
#include "vision/ComponentDetector.hpp"
#include <d3d11.h>
#include <imgui.h>
#include <vector>

namespace mahdi::ui::widgets {

class PcbCanvasWidget {
public:
    void Render(const char* id,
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
                ImVec2& out_norm_pt);

    void ResetView() { zoom_ = 1.0f; pan_ = ImVec2(0.0f, 0.0f); }

private:
    float zoom_ = 1.0f;
    ImVec2 pan_{0.0f, 0.0f};
};

} // namespace mahdi::ui::widgets
