#include "ui/views/DeviceDatabaseView.hpp"
#include "ui/Theme.hpp"
#include "ui/widgets/EpistemicBadge.hpp"

#include <Windows.h>
#include <commdlg.h>
#include <filesystem>
#include <fstream>
#include <imgui.h>
#include <sstream>

namespace mahdi::ui::views {

namespace {
bool BrowseJsonBoardPack(std::filesystem::path& out_path) {
    wchar_t buf[512]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"Board Pack JSON (*.json)\0*.json\0All Files\0*.*\0";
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

void DeviceDatabaseView::RefreshLists(UiRenderContext& ctx) {
    mfgs_ = ctx.session.Devices().ListManufacturers();
    const int64_t mfg_id = (filter_mfg_idx_ > 0 && filter_mfg_idx_ <= static_cast<int>(mfgs_.size()))
        ? mfgs_[static_cast<size_t>(filter_mfg_idx_ - 1)].id : 0;
    models_ = ctx.session.Devices().SearchModels(search_buf_, mfg_id);
    if (sel_model_idx_ >= 0 && static_cast<size_t>(sel_model_idx_) < models_.size()) {
        revisions_ = ctx.session.Devices().ListRevisionsForModel(models_[static_cast<size_t>(sel_model_idx_)].id);
    } else {
        revisions_.clear();
    }
    loaded_ = true;
}

void DeviceDatabaseView::Render(UiRenderContext& ctx) {
    if (!loaded_) RefreshLists(ctx);

    ImGui::BeginChild("db_search", ImVec2(0, 48), true);
    ImGui::SetNextItemWidth(220);
    if (ImGui::InputTextWithHint("##search_dev", "Search model / SoC / OEM...", search_buf_, sizeof(search_buf_))) {
        RefreshLists(ctx);
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(170);
    const char* cur_mfg = (filter_mfg_idx_ == 0) ? "All Manufacturers"
        : mfgs_[static_cast<size_t>(filter_mfg_idx_ - 1)].name.c_str();
    if (ImGui::BeginCombo("OEM", cur_mfg)) {
        if (ImGui::Selectable("All Manufacturers", filter_mfg_idx_ == 0)) {
            filter_mfg_idx_ = 0;
            RefreshLists(ctx);
        }
        for (int i = 0; i < static_cast<int>(mfgs_.size()); ++i) {
            if (ImGui::Selectable(mfgs_[i].name.c_str(), filter_mfg_idx_ == i + 1)) {
                filter_mfg_idx_ = i + 1;
                RefreshLists(ctx);
            }
        }
        ImGui::EndCombo();
    }
    if (!db_msg_.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(LabPalette::MeasuredTeal, "%s", db_msg_.c_str());
    }
    ImGui::EndChild();
    ImGui::Spacing();

    ImGui::Columns(2, "db_cols", true);

    // Left: Model & Revision Browser
    ImGui::BeginChild("db_list", ImVec2(0, 0), true);
    ImGui::Text("Registered Models (%zu)", models_.size());
    ImGui::Separator();
    for (int i = 0; i < static_cast<int>(models_.size()); ++i) {
        const auto& m = models_[i];
        std::string label = "[" + m.manufacturer_name + "] " + m.marketing_name + " (" + m.model_code + ")";
        if (ImGui::Selectable(label.c_str(), i == sel_model_idx_)) {
            sel_model_idx_ = i;
            sel_rev_idx_ = -1;
            revisions_ = ctx.session.Devices().ListRevisionsForModel(m.id);
        }
    }

    if (sel_model_idx_ >= 0 && static_cast<size_t>(sel_model_idx_) < models_.size()) {
        const auto& sel_m = models_[static_cast<size_t>(sel_model_idx_)];
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Board Revisions for %s", sel_m.model_code.c_str());
        for (int r = 0; r < static_cast<int>(revisions_.size()); ++r) {
            const auto& rev = revisions_[r];
            if (ImGui::Selectable((rev.revision_code + " [" + rev.source_doc_ref + "]").c_str(), r == sel_rev_idx_)) {
                sel_rev_idx_ = r;
            }
        }
        if (sel_rev_idx_ >= 0 && static_cast<size_t>(sel_rev_idx_) < revisions_.size()) {
            const auto& rev = revisions_[static_cast<size_t>(sel_rev_idx_)];
            if (ImGui::Button("Set as Active Workstation Board")) {
                ctx.session.SelectBoardRevision(sel_m.id, rev.id);
                db_msg_ = "Active board set: " + sel_m.model_code + " / " + rev.revision_code;
            }
            ImGui::SameLine();
            if (ImGui::Button("Import Verified Board Pack JSON")) {
                std::filesystem::path jp;
                if (BrowseJsonBoardPack(jp)) {
                    std::ifstream jf(jp);
                    std::ostringstream ss;
                    ss << jf.rdbuf();
                    ctx.session.Devices().ImportBoardPackJson(rev.id, ss.str(), db_msg_);
                    if (ctx.session.ActiveBoardRevId() == rev.id) {
                        ctx.session.RefreshRevisionData();
                    }
                }
            }
        }
    }
    ImGui::EndChild();
    ImGui::NextColumn();

    // Right: Add Model / Revision
    ImGui::BeginChild("db_add", ImVec2(0, 0), true);
    ImGui::Text("Register New Device & Board Revision");
    ImGui::TextWrapped("Note: Never invent schematics or baseline tolerances. Only import verified OEM docs or capture Golden-Board baselines.");
    ImGui::Separator();

    if (!mfgs_.empty()) {
        if (new_mfg_idx_ >= static_cast<int>(mfgs_.size())) new_mfg_idx_ = 0;
        if (ImGui::BeginCombo("Manufacturer", mfgs_[new_mfg_idx_].name.c_str())) {
            for (int i = 0; i < static_cast<int>(mfgs_.size()); ++i) {
                if (ImGui::Selectable(mfgs_[i].name.c_str(), i == new_mfg_idx_)) new_mfg_idx_ = i;
            }
            ImGui::EndCombo();
        }
    }
    ImGui::InputText("Marketing Name", new_mkt_name_, sizeof(new_mkt_name_));
    ImGui::InputText("Model Code", new_model_code_, sizeof(new_model_code_));
    ImGui::InputText("SoC Platform", new_soc_, sizeof(new_soc_));
    ImGui::InputText("PMIC Family", new_pmic_, sizeof(new_pmic_));
    ImGui::InputText("Board Revision", new_rev_code_, sizeof(new_rev_code_));
    ImGui::InputText("Reference Source", new_doc_ref_, sizeof(new_doc_ref_));

    if (ImGui::Button("Create Device & Revision") && !mfgs_.empty()) {
        if (new_mkt_name_[0] && new_model_code_[0] && new_rev_code_[0]) {
            db::DeviceModelRecord dm;
            dm.manufacturer_id = mfgs_[static_cast<size_t>(new_mfg_idx_)].id;
            dm.marketing_name = new_mkt_name_;
            dm.model_code = new_model_code_;
            dm.soc_platform = new_soc_;
            dm.pmic_family = new_pmic_;
            int64_t mid = ctx.session.Devices().CreateDeviceModel(dm);
            if (mid > 0) {
                db::BoardRevisionRecord br;
                br.device_model_id = mid;
                br.revision_code = new_rev_code_;
                br.epistemic_tier = core::EpistemicTier::Verified;
                br.source_doc_ref = new_doc_ref_;
                int64_t rid = ctx.session.Devices().CreateBoardRevision(br);
                if (rid > 0) {
                    ctx.session.SelectBoardRevision(mid, rid);
                    db_msg_ = "Registered & activated " + dm.model_code;
                    RefreshLists(ctx);
                }
            }
        } else {
            db_msg_ = "Marketing name, model code, and revision are required.";
        }
    }
    ImGui::EndChild();
    ImGui::Columns(1);
}

} // namespace mahdi::ui::views
