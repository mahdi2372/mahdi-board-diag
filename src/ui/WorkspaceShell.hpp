#pragma once

#include "ui/views/IView.hpp"
#include <array>
#include <memory>

namespace mahdi::ui {

class WorkspaceShell {
public:
    WorkspaceShell();
    void Render(core::DiagnosticSession& session, ID3D11Device* d3d_dev, ID3D11DeviceContext* d3d_ctx);
    int ActiveNavIndex() const { return active_nav_; }
    void SetActiveNavIndex(int idx);

private:
    int active_nav_ = 0;
    std::array<std::unique_ptr<views::IView>, 13> views_;
};

} // namespace mahdi::ui
