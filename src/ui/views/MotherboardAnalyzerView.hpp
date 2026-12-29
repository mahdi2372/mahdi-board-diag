#pragma once

#include "ui/views/IView.hpp"
#include "ui/widgets/PcbCanvasWidget.hpp"
#include <d3d11.h>
#include <string>

namespace mahdi::ui::views {

class MotherboardAnalyzerView final : public IView {
public:
    ~MotherboardAnalyzerView() override;
    const char* Title() const override { return "Motherboard Analyzer"; }
    void Render(UiRenderContext& ctx) override;

private:
    void ReleaseTextures();

    widgets::PcbCanvasWidget canvas_;
    ID3D11Texture2D* board_tex_ = nullptr;
    ID3D11ShaderResourceView* board_srv_ = nullptr;
    ID3D11Texture2D* therm_tex_ = nullptr;
    ID3D11ShaderResourceView* therm_srv_ = nullptr;

    int board_w_ = 0;
    int board_h_ = 0;
    std::string loaded_sha_;
    bool use_live_microscope_ = false;
    bool show_thermal_overlay_ = true;
    float thermal_alpha_ = 0.45f;
    float ai_conf_thresh_ = 0.45f;

    int selected_comp_idx_ = -1;
    bool add_component_mode_ = false;
    char new_desig_[32] = "C1001";
    int new_comp_type_idx_ = 0;
    char new_val_[48] = "";
    std::string status_msg_;
};

} // namespace mahdi::ui::views
