#include "app/Application.hpp"
#include "core/Logger.hpp"
#include "ui/Theme.hpp"

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <implot.h>
#include <filesystem>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace mahdi::app {

namespace {
Application* g_app_instance = nullptr;
UINT g_resize_w = 0;
UINT g_resize_h = 0;

std::filesystem::path GetExeDir() {
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return std::filesystem::path(buf).parent_path();
}
} // namespace

Application::~Application() {
    CleanupD3D11();
}

LRESULT WINAPI Application::WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) {
        return true;
    }

    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) return 0;
        g_resize_w = static_cast<UINT>(LOWORD(lParam));
        g_resize_h = static_cast<UINT>(HIWORD(lParam));
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

bool Application::InitWindow(HINSTANCE hInstance, int nCmdShow, bool hidden) {
    wc_.cbSize = sizeof(WNDCLASSEXW);
    wc_.style = CS_CLASSDC;
    wc_.lpfnWndProc = WndProc;
    wc_.hInstance = hInstance;
    wc_.lpszClassName = L"MAHDI_BOARD_DIAG_WND";
    RegisterClassExW(&wc_);

    const DWORD style = WS_OVERLAPPEDWINDOW;
    hwnd_ = CreateWindowW(
        wc_.lpszClassName,
        L"MAHDI BOARD DIAG - Mobile Motherboard Diagnostic Workstation",
        style,
        CW_USEDEFAULT, CW_USEDEFAULT, 1440, 900,
        nullptr, nullptr, wc_.hInstance, nullptr);

    if (!hwnd_) return false;
    if (!hidden) {
        ShowWindow(hwnd_, nCmdShow);
        UpdateWindow(hwnd_);
    }
    return true;
}

bool Application::InitD3D11() {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd_;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL feat_lvl;
    const D3D_FEATURE_LEVEL levels[2] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2,
        D3D11_SDK_VERSION, &sd, &swap_chain_, &d3d_device_, &feat_lvl, &d3d_context_);

    if (hr != S_OK) {
        // Fallback to WARP software rasterizer for headless VMs / CI smoke verification
        hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 2,
            D3D11_SDK_VERSION, &sd, &swap_chain_, &d3d_device_, &feat_lvl, &d3d_context_);
    }
    if (hr != S_OK) return false;

    CreateRenderTarget();
    return true;
}

void Application::CreateRenderTarget() {
    ID3D11Texture2D* back_buf = nullptr;
    if (SUCCEEDED(swap_chain_->GetBuffer(0, IID_PPV_ARGS(&back_buf))) && back_buf) {
        d3d_device_->CreateRenderTargetView(back_buf, nullptr, &main_rtv_);
        back_buf->Release();
    }
}

void Application::CleanupRenderTarget() {
    if (main_rtv_) { main_rtv_->Release(); main_rtv_ = nullptr; }
}

void Application::CleanupD3D11() {
    CleanupRenderTarget();
    if (swap_chain_) { swap_chain_->Release(); swap_chain_ = nullptr; }
    if (d3d_context_) { d3d_context_->Release(); d3d_context_ = nullptr; }
    if (d3d_device_) { d3d_device_->Release(); d3d_device_ = nullptr; }
}

int Application::Run(HINSTANCE hInstance, int nCmdShow, bool smoke_test_mode) {
    g_app_instance = this;
    const auto exe_dir = GetExeDir();
    config_.LoadFromExeDir(exe_dir);
    core::Logger::Instance().Initialize(config_.LogsDir());
    core::Logger::Instance().Log(core::LogLevel::Info, "App", "Starting MAHDI BOARD DIAG");

    if (!InitWindow(hInstance, nCmdShow, smoke_test_mode)) {
        return 1;
    }
    if (!InitD3D11()) {
        DestroyWindow(hwnd_);
        UnregisterClassW(wc_.lpszClassName, wc_.hInstance);
        return 2;
    }

    session_ = std::make_unique<core::DiagnosticSession>(config_);
    if (!session_->Initialize()) {
        CleanupD3D11();
        DestroyWindow(hwnd_);
        UnregisterClassW(wc_.lpszClassName, wc_.hInstance);
        return 3;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr; // Avoid polluting working dir

    ui::Theme::LoadLabFonts(config_.Settings().ui_scale);
    ui::Theme::ApplyLabTheme(config_.Settings().ui_scale);

    ImGui_ImplWin32_Init(hwnd_);
    ImGui_ImplDX11_Init(d3d_device_, d3d_context_);

    shell_ = std::make_unique<ui::WorkspaceShell>();

    bool done = false;
    int smoke_frames = 0;
    const float clear_col[4] = {0.043f, 0.059f, 0.078f, 1.0f};

    while (!done) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;

        if (g_resize_w != 0 && g_resize_h != 0) {
            CleanupRenderTarget();
            swap_chain_->ResizeBuffers(0, g_resize_w, g_resize_h, DXGI_FORMAT_UNKNOWN, 0);
            g_resize_w = g_resize_h = 0;
            CreateRenderTarget();
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        if (smoke_test_mode) {
            // Exercise every single one of the 13 UI views cleanly in headless CI smoke verification
            shell_->SetActiveNavIndex(smoke_frames % 13);
        }
        shell_->Render(*session_, d3d_device_, d3d_context_);

        ImGui::Render();
        d3d_context_->OMSetRenderTargets(1, &main_rtv_, nullptr);
        d3d_context_->ClearRenderTargetView(main_rtv_, clear_col);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        swap_chain_->Present(smoke_test_mode ? 0 : 1, 0);

        if (smoke_test_mode && ++smoke_frames >= 13) {
            done = true;
        }
    }

    shell_.reset();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImPlot::DestroyContext();
    ImGui::DestroyContext();

    session_->Shutdown();
    session_.reset();

    CleanupD3D11();
    DestroyWindow(hwnd_);
    UnregisterClassW(wc_.lpszClassName, wc_.hInstance);
    core::Logger::Instance().Shutdown();
    (void)g_app_instance;
    return 0;
}

} // namespace mahdi::app
