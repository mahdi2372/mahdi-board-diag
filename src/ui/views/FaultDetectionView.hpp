#pragma once
#include "ui/views/IView.hpp"

namespace mahdi::ui::views {

class FaultDetectionView final : public IView {
public:
    const char* Title() const override { return "Fault Detection"; }
    void Render(UiRenderContext& ctx) override;
};

} // namespace mahdi::ui::views
