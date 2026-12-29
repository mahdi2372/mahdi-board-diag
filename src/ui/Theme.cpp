#include "ui/Theme.hpp"
#include <implot.h>
#include <filesystem>

namespace mahdi::ui {

namespace {
ImFont* g_mono_font = nullptr;
}

ImFont* Theme::MonoFont() {
    return g_mono_font ? g_mono_font : ImGui::GetFont();
}

void Theme::LoadLabFonts(float ui_scale) {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();

    const std::filesystem::path segoe("C:\\Windows\\Fonts\\segoeui.ttf");
    const std::filesystem::path consola("C:\\Windows\\Fonts\\consola.ttf");

    if (std::filesystem::exists(segoe)) {
        io.Fonts->AddFontFromFileTTF(segoe.string().c_str(), 16.0f * ui_scale);
    } else {
        io.Fonts->AddFontDefault();
    }

    if (std::filesystem::exists(consola)) {
        g_mono_font = io.Fonts->AddFontFromFileTTF(consola.string().c_str(), 15.0f * ui_scale);
    } else {
        g_mono_font = io.Fonts->AddFontDefault();
    }
}

void Theme::ApplyLabTheme(float ui_scale) {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 4.0f;
    s.FrameRounding = 4.0f;
    s.ChildRounding = 4.0f;
    s.PopupRounding = 4.0f;
    s.TabRounding = 4.0f;
    s.ScrollbarRounding = 6.0f;
    s.WindowBorderSize = 1.0f;
    s.FrameBorderSize = 1.0f;
    s.ItemSpacing = ImVec2(8.0f * ui_scale, 6.0f * ui_scale);
    s.FramePadding = ImVec2(10.0f * ui_scale, 5.0f * ui_scale);
    s.WindowPadding = ImVec2(10.0f * ui_scale, 10.0f * ui_scale);

    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg]         = LabPalette::BgCanvas;
    c[ImGuiCol_ChildBg]          = LabPalette::BgPanel;
    c[ImGuiCol_PopupBg]          = LabPalette::BgElevated;
    c[ImGuiCol_Border]           = LabPalette::BorderSubtle;
    c[ImGuiCol_FrameBg]          = LabPalette::BgElevated;
    c[ImGuiCol_FrameBgHovered]   = ImVec4(0.14f, 0.20f, 0.27f, 1.0f);
    c[ImGuiCol_FrameBgActive]    = ImVec4(0.18f, 0.26f, 0.35f, 1.0f);
    c[ImGuiCol_TitleBg]          = LabPalette::BgPanel;
    c[ImGuiCol_TitleBgActive]    = LabPalette::BgElevated;
    c[ImGuiCol_Header]           = ImVec4(0.15f, 0.23f, 0.33f, 1.0f);
    c[ImGuiCol_HeaderHovered]    = ImVec4(0.20f, 0.31f, 0.44f, 1.0f);
    c[ImGuiCol_HeaderActive]     = LabPalette::VerifiedBlue;
    c[ImGuiCol_Button]           = ImVec4(0.14f, 0.21f, 0.29f, 1.0f);
    c[ImGuiCol_ButtonHovered]    = ImVec4(0.20f, 0.31f, 0.44f, 1.0f);
    c[ImGuiCol_ButtonActive]     = LabPalette::VerifiedBlue;
    c[ImGuiCol_Tab]              = LabPalette::BgPanel;
    c[ImGuiCol_TabHovered]       = ImVec4(0.18f, 0.27f, 0.39f, 1.0f);
    c[ImGuiCol_TabActive]        = LabPalette::VerifiedBlue;
    c[ImGuiCol_Text]             = LabPalette::TextPrimary;
    c[ImGuiCol_TextDisabled]     = LabPalette::TextMuted;
    c[ImGuiCol_TableHeaderBg]    = LabPalette::BgElevated;
    c[ImGuiCol_TableBorderStrong]= LabPalette::BorderSubtle;
    c[ImGuiCol_TableBorderLight] = ImVec4(0.12f, 0.16f, 0.22f, 0.6f);

    ImPlotStyle& ps = ImPlot::GetStyle();
    ps.Colors[ImPlotCol_PlotBg]    = LabPalette::BgCanvas;
    ps.Colors[ImPlotCol_FrameBg]   = LabPalette::BgPanel;
    ps.Colors[ImPlotCol_PlotBorder]= LabPalette::BorderSubtle;
}

} // namespace mahdi::ui
