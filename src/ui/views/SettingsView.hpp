#pragma once
#include "ui/views/IView.hpp"
#include <string>

namespace mahdi::ui::views {

class SettingsView final : public IView {
public:
    const char* Title() const override { return "Settings"; }
    void Render(UiRenderContext& ctx) override;

private:
    std::string status_msg_;
};

} // namespace mahdi::ui::views
