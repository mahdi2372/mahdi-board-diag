#pragma once
#include "ui/views/IView.hpp"
#include <string>
#include <vector>

namespace mahdi::ui::views {

class AiAssistantView final : public IView {
public:
    const char* Title() const override { return "AI Assistant"; }
    void Render(UiRenderContext& ctx) override;

private:
    void GenerateGroundedGuidance(UiRenderContext& ctx, const std::string& prompt);

    char query_buf_[512] = "";
    std::vector<std::string> transcript_;
};

} // namespace mahdi::ui::views
