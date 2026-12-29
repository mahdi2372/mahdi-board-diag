#pragma once
#include "engines/ComponentTestEngine.hpp"
#include "ui/views/IView.hpp"

namespace mahdi::ui::views {

class ComponentTestingView final : public IView {
public:
    const char* Title() const override { return "Component Testing"; }
    void Render(UiRenderContext& ctx) override;

private:
    int selected_module_idx_ = 0;
    bool in_circuit_ = true;
    int channel_ = 0;
    bool has_ref_ = false;
    double nominal_val_ = 10.0;
    double tol_pct_ = 10.0;
    engines::ComponentTestResult last_result_{};
    bool has_result_ = false;
};

} // namespace mahdi::ui::views
