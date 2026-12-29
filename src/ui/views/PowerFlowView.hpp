#pragma once
#include "ui/views/IView.hpp"

namespace mahdi::ui::views {

class PowerFlowView final : public IView {
public:
    const char* Title() const override { return "Power Flow"; }
    void Render(UiRenderContext& ctx) override;

private:
    char rail_name_buf_[48] = "VPH_PWR";
    double manual_ohm_ = 0.0;
};

} // namespace mahdi::ui::views
