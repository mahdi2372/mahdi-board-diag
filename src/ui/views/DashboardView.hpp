#pragma once
#include "ui/views/IView.hpp"

namespace mahdi::ui::views {

class DashboardView final : public IView {
public:
    const char* Title() const override { return "Dashboard"; }
    void Render(UiRenderContext& ctx) override;
};

} // namespace mahdi::ui::views
