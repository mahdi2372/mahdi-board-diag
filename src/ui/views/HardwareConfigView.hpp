#pragma once
#include "ui/views/IView.hpp"
#include <string>

namespace mahdi::ui::views {

class HardwareConfigView final : public IView {
public:
    const char* Title() const override { return "Hardware Configuration"; }
    void Render(UiRenderContext& ctx) override;

private:
    double std_nominal_ = 10.0;
    int std_qty_idx_ = 1; // 0=Volt, 1=Ohm, 2=Diode
    char scpi_cmd_buf_[128] = "*IDN?";
    std::string scpi_reply_;
    std::string cal_status_msg_;
    bool phys_cleared_ack_ = false;
};

} // namespace mahdi::ui::views
