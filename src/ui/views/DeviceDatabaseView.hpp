#pragma once
#include "ui/views/IView.hpp"
#include <string>
#include <vector>

namespace mahdi::ui::views {

class DeviceDatabaseView final : public IView {
public:
    const char* Title() const override { return "Device Database"; }
    void Render(UiRenderContext& ctx) override;

private:
    void RefreshLists(UiRenderContext& ctx);

    bool loaded_ = false;
    std::vector<db::ManufacturerRecord> mfgs_;
    std::vector<db::DeviceModelRecord> models_;
    std::vector<db::BoardRevisionRecord> revisions_;

    int filter_mfg_idx_ = 0; // 0 = All
    char search_buf_[128] = "";
    int sel_model_idx_ = -1;
    int sel_rev_idx_ = -1;

    // Add model form
    int new_mfg_idx_ = 0;
    char new_mkt_name_[64] = "";
    char new_model_code_[64] = "";
    char new_soc_[64] = "";
    char new_pmic_[64] = "";
    char new_rev_code_[48] = "REV 1.0";
    char new_doc_ref_[128] = "TECHNICIAN_GOLDEN_BASELINE";
    std::string db_msg_;
};

} // namespace mahdi::ui::views
