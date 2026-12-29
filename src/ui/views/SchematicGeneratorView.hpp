#pragma once
#include "ui/views/IView.hpp"
#include "ui/widgets/SchematicCanvasWidget.hpp"
#include <string>

namespace mahdi::ui::views {

class SchematicGeneratorView final : public IView {
public:
    const char* Title() const override { return "Schematic Generator"; }
    void Render(UiRenderContext& ctx) override;

private:
    widgets::SchematicCanvasWidget canvas_;
    int selected_node_idx_ = -1;
    char new_node_desig_[32] = "U100";
    char new_node_type_[32] = "IC_PMIC";
    int wire_node_a_ = 0;
    int wire_pin_a_ = 0;
    int wire_node_b_ = 0;
    int wire_pin_b_ = 0;
    char wire_net_name_[48] = "VPH_PWR";
    int wire_tier_idx_ = 0;
    std::string status_msg_;
};

} // namespace mahdi::ui::views
