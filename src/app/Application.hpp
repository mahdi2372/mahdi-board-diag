#pragma once

#include "app/AppConfig.hpp"
#include "core/DiagnosticSession.hpp"
#include "ui/WorkspaceShell.hpp"

#include <Windows.h>
#include <d3d11.h>
#include <memory>

namespace mahdi::app {

class Application {
public:
    ~Application();
    int Run(HINSTANCE hInstance, int nCmdShow, bool smoke_test_mode);

private:
    bool InitWindow(HINSTANCE hInstance, int nCmdShow, bool hidden);
    bool InitD3D11();
    void CleanupD3D11();
    void CreateRenderTarget();
    void CleanupRenderTarget();

    static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

    HWND hwnd_ = nullptr;
    WNDCLASSEXW wc_{};
    ID3D11Device* d3d_device_ = nullptr;
    ID3D11DeviceContext* d3d_context_ = nullptr;
    IDXGISwapChain* swap_chain_ = nullptr;
    ID3D11RenderTargetView* main_rtv_ = nullptr;

    AppConfig config_;
    std::unique_ptr<core::DiagnosticSession> session_;
    std::unique_ptr<ui::WorkspaceShell> shell_;
};

} // namespace mahdi::app
