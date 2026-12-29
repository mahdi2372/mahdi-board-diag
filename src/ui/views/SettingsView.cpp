#include "ui/views/SettingsView.hpp"
#include "core/Logger.hpp"
#include "ui/Theme.hpp"

#include <Windows.h>
#include <commdlg.h>
#include <filesystem>
#include <imgui.h>

namespace mahdi::ui::views {

namespace {
bool BrowseOnnxDialog(std::filesystem::path& out_path) {
    wchar_t buf[512]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"ONNX Models (*.onnx)\0*.onnx\0All Files\0*.*\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = 512;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) {
        out_path = buf;
        return true;
    }
    return false;
}
} // namespace

void SettingsView::Render(UiRenderContext& ctx) {
    auto& cfg = ctx.session.Config();
    auto& st = cfg.MutableSettings();

    ImGui::BeginChild("set_app", ImVec2(0, 260), true);
    ImGui::Text("Application, AI ONNX Runtime & Database Settings");
    ImGui::Separator();

    ImGui::Text("Data Directory: %s", cfg.DataRoot().u8string().c_str());
    ImGui::Text("SQLite DB Path: %s", cfg.ResolvedDbPath().u8string().c_str());
    ImGui::Checkbox("Prefer DirectML GPU Acceleration (ONNX)", &st.prefer_directml);
    ImGui::InputDouble("Default Diode Test Current (mA)", &st.default_diode_current_ma, 0.1, 0.5, "%.2f");
    ImGui::InputDouble("Thermal Emissivity (0.1 - 1.0)", &st.thermal_emissivity, 0.01, 0.05, "%.2f");
    ImGui::InputDouble("Lab Ambient Temp (C)", &st.thermal_ambient_c, 0.5, 1.0, "%.1f");

    if (ImGui::Button("Browse & Load ONNX SMD Model (.onnx)")) {
        std::filesystem::path mp;
        if (BrowseOnnxDialog(mp)) {
            st.onnx_model_path = mp.u8string();
            st.onnx_model_sha256.clear();
            if (ctx.session.Onnx().LoadModel(mp, st.prefer_directml)) {
                st.onnx_model_sha256 = ctx.session.Onnx().Status().model_sha256;
                status_msg_ = "Loaded ONNX model (" + ctx.session.Onnx().Status().active_provider + ")";
            } else {
                status_msg_ = ctx.session.Onnx().Status().status_message;
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Save Settings")) {
        if (cfg.SaveUserSettings()) status_msg_ = "Settings saved.";
        else status_msg_ = "Failed writing settings file.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Backup SQLite DB")) {
        const auto bk = cfg.DataRoot() / "mahdi_diag_backup.db";
        if (ctx.session.Db().BackupTo(bk)) status_msg_ = "Backup written: " + bk.u8string();
        else status_msg_ = "Backup failed.";
    }
    if (!status_msg_.empty()) {
        ImGui::TextColored(LabPalette::MeasuredTeal, "%s", status_msg_.c_str());
    }
    ImGui::EndChild();
    ImGui::Spacing();

    ImGui::BeginChild("set_logs", ImVec2(0, 0), true);
    ImGui::Text("Diagnostic Event & Safety Log");
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear Log View")) core::Logger::Instance().ClearRecent();
    ImGui::Separator();

    const auto logs = core::Logger::Instance().SnapshotRecent(200);
    for (auto it = logs.rbegin(); it != logs.rend(); ++it) {
        ImVec4 col = LabPalette::TextPrimary;
        if (it->level == core::LogLevel::Safety || it->level == core::LogLevel::Error) col = LabPalette::CriticalRed;
        else if (it->level == core::LogLevel::Warn) col = LabPalette::InferredAmber;
        ImGui::TextColored(col, "[%s] [%s] %s", it->timestamp_utc.c_str(), it->category.c_str(), it->message.c_str());
    }
    ImGui::EndChild();
}

} // namespace mahdi::ui::views
