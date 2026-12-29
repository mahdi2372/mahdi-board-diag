#pragma once
#include "ui/views/IView.hpp"
#include <string>

namespace mahdi::ui::views {

class LiveMonitoringView final : public IView {
public:
    const char* Title() const override { return "Live Monitoring"; }
    void Render(UiRenderContext& ctx) override;

private:
    float inject_v_ = 3.85f;
    float inject_i_ = 1.50f;
    float spike_thresh_a_ = 2.00f;
    bool thermal_override_ = false;
    std::string action_msg_;
};

} // namespace mahdi::ui::views
