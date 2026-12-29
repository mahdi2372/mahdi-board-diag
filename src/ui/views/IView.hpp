#pragma once

#include "core/DiagnosticSession.hpp"
#include <d3d11.h>

namespace mahdi::ui::views {

struct UiRenderContext {
    core::DiagnosticSession& session;
    ID3D11Device* d3d_device = nullptr;
    ID3D11DeviceContext* d3d_context = nullptr;
    int* active_nav_index = nullptr;
};

class IView {
public:
    virtual ~IView() = default;
    virtual const char* Title() const = 0;
    virtual void Render(UiRenderContext& ctx) = 0;
};

} // namespace mahdi::ui::views
