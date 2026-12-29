#include "ui/views/MotherboardAnalyzerView.hpp"
#include "ui/Theme.hpp"
#include "ui/widgets/EpistemicBadge.hpp"
#include "vision/ImageIo.hpp"

#include <Windows.h>
#include <commdlg.h>
#include <algorithm>
#include <filesystem>
#include <imgui.h>

namespace mahdi::ui::views {

namespace {
bool BrowseImageDialog(std::filesystem::path& out_path) {
    wchar_t file_buf[512]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"Images (*.png;*.jpg;*.jpeg;*.bmp)\0*.png;*.jpg;*.jpeg;*.bmp\0All Files\0*.*\0";
    ofn.lpstrFile = file_buf;
    ofn.nMaxFile = 512;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) {
        out_path = file_buf;
        return true;
    }
    return false;
}
} // namespace

MotherboardAnalyzerView::~MotherboardAnalyzerView() {
    ReleaseTextures();
}

void MotherboardAnalyzerView::ReleaseTextures() {
    if (board_srv_) { board_srv_->Release(); board_srv_ = nullptr; }
    if (board_tex_) { board_tex_->Release(); board_tex_ = nullptr; }
    if (therm_srv_) { therm_srv_->Release(); therm_srv_ = nullptr; }
    if (therm_tex_) { therm_tex_->Release(); therm_tex_ = nullptr; }
}

void MotherboardAnalyzerView::Render(UiRenderContext& ctx) {
    auto& sess = ctx.session;

    // Toolbar
    ImGui::BeginChild("pcb_toolbar", ImVec2(0, 44), true);
    if (ImGui::Button("Import Board Photo")) {
        std::filesystem::path p;
        if (BrowseImageDialog(p)) {
            if (sess.LoadBoardImageFromFile(p, "TOP", status_msg_)) {
                status_msg_ = "Loaded board image: " + p.filename().u8string();
                loaded_sha_.clear();
            }
        }
    }
    ImGui::SameLine();
    ImGui::Checkbox("Live Microscope Feed", &use_live_microscope_);
    ImGui::SameLine();
    ImGui::Checkbox("Thermal Overlay", &show_thermal_overlay_);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90);
    ImGui::SliderFloat("Alpha", &thermal_alpha_, 0.0f, 1.0f, "%.2f");
    ImGui::SameLine();
    if (ImGui::Button("Run AI SMD Detect")) {
        if (sess.RunAiComponentDetection(ai_conf_thresh_, status_msg_)) {
            status_msg_ = "AI detection finished (" + std::to_string(sess.AiDetections().size()) + " INFERRED regions).";
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset Zoom")) canvas_.ResetView();
    if (!status_msg_.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(LabPalette::InferredAmber, " %s", status_msg_.c_str());
    }
    ImGui::EndChild();

    // Update textures cleanly
    if (use_live_microscope_ && sess.Microscope().IsOpen()) {
        hal::RgbaFrame rf;
        if (sess.CopyLatestMicroscopeFrame(rf)) {
            board_w_ = rf.width;
            board_h_ = rf.height;
            vision::ImageIo::CreateOrUpdateDx11Texture(
                ctx.d3d_device, ctx.d3d_context, &board_tex_, &board_srv_,
                rf.width, rf.height, rf.pixels.data());
        }
    } else {
        const auto board_img = sess.ActiveBoardTopImage();
        if (board_img.Valid() && board_img.sha256_hex != loaded_sha_) {
            board_w_ = board_img.width;
            board_h_ = board_img.height;
            vision::ImageIo::CreateOrUpdateDx11Texture(
                ctx.d3d_device, ctx.d3d_context, &board_tex_, &board_srv_,
                board_img.width, board_img.height, board_img.rgba.data());
            loaded_sha_ = board_img.sha256_hex;
        }
    }

    if (show_thermal_overlay_ && sess.Thermal().IsOpen()) {
        hal::ThermalMatrixFrame tf;
        if (sess.CopyLatestThermalFrame(tf)) {
            vision::ImageIo::CreateOrUpdateDx11Texture(
                ctx.d3d_device, ctx.d3d_context, &therm_tex_, &therm_srv_,
                tf.width, tf.height, tf.colorized_rgba.data());
        }
    }

    const auto comps = sess.ActiveComponents();
    const auto ai_dets = sess.AiDetections();

    ImGui::Columns(2, "pcb_split", true);
    ImGui::SetColumnWidth(0, ImGui::GetWindowWidth() * 0.72f);

    bool clicked_pt = false;
    ImVec2 norm_pt{};
    canvas_.Render("pcb_canvas", ImVec2(0, 0),
                   board_srv_, board_w_, board_h_,
                   show_thermal_overlay_ ? therm_srv_ : nullptr,
                   thermal_alpha_,
                   comps, ai_dets, selected_comp_idx_,
                   clicked_pt, norm_pt);

    if (clicked_pt && add_component_mode_ && sess.ActiveBoardRevId() > 0) {
        static const char* kTypes[] = {"CAPACITOR","RESISTOR","DIODE","INDUCTOR","MOSFET","FUSE","IC_PMIC","TEST_POINT"};
        db::ComponentRecord rec;
        rec.board_rev_id = sess.ActiveBoardRevId();
        rec.designator = new_desig_;
        rec.comp_type = kTypes[new_comp_type_idx_];
        rec.nominal_value = new_val_;
        rec.side = "TOP";
        rec.bbox_x = norm_pt.x - 0.01f;
        rec.bbox_y = norm_pt.y - 0.01f;
        rec.bbox_w = 0.02f;
        rec.bbox_h = 0.02f;
        rec.epistemic_tier = core::EpistemicTier::Verified;
        rec.source_doc_ref = "MANUAL_BOARD_ANNOTATION";
        if (sess.Devices().UpsertComponent(rec) > 0) {
            sess.RefreshRevisionData();
            status_msg_ = "Added component " + rec.designator;
            add_component_mode_ = false;
        }
    }

    ImGui::NextColumn();
    ImGui::BeginChild("pcb_inspector", ImVec2(0, 0), true);
    ImGui::Text("Component & Overlay Inspector");
    ImGui::Separator();

    ImGui::Checkbox("Click-to-Place Component", &add_component_mode_);
    if (add_component_mode_) {
        ImGui::InputText("Designator", new_desig_, sizeof(new_desig_));
        static const char* kTypes[] = {"CAPACITOR","RESISTOR","DIODE","INDUCTOR","MOSFET","FUSE","IC_PMIC","TEST_POINT"};
        ImGui::Combo("Type", &new_comp_type_idx_, kTypes, 8);
        ImGui::InputText("Nominal Value", new_val_, sizeof(new_val_));
        if (sess.ActiveBoardRevId() <= 0) {
            ImGui::TextColored(LabPalette::InferredAmber, "Select/create a Device Board Revision first.");
        } else {
            ImGui::TextColored(LabPalette::MeasuredTeal, "Click anywhere on the PCB photo to place.");
        }
    }
    ImGui::Separator();

    if (selected_comp_idx_ >= 0 && static_cast<size_t>(selected_comp_idx_) < comps.size()) {
        const auto& c = comps[static_cast<size_t>(selected_comp_idx_)];
        ImGui::Text("Designator: %s", c.designator.c_str());
        ImGui::Text("Type: %s | Pkg: %s", c.comp_type.c_str(), c.package_code.c_str());
        ImGui::Text("Value: %s", c.nominal_value.empty() ? "UNKNOWN" : c.nominal_value.c_str());
        widgets::DrawEpistemicBadge(c.epistemic_tier);
        ImGui::TextWrapped("Source: %s", c.source_doc_ref.c_str());
    } else {
        ImGui::TextColored(LabPalette::TextMuted, "Click a component box to inspect verified specs.");
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Text("AI Detections (%zu INFERRED)", ai_dets.size());
    for (size_t i = 0; i < std::min<size_t>(ai_dets.size(), 20); ++i) {
        const auto& d = ai_dets[i];
        ImGui::BulletText("%s (%s) %.0f%%", d.temp_id.c_str(),
                          core::ComponentKindLabel(d.kind), d.confidence * 100.0f);
    }
    ImGui::EndChild();
    ImGui::Columns(1);
}

} // namespace mahdi::ui::views
