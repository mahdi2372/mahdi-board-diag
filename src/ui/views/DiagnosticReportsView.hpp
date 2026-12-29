#pragma once
#include "ui/views/IView.hpp"
#include <string>

namespace mahdi::ui::views {

class DiagnosticReportsView final : public IView {
public:
    const char* Title() const override { return "Diagnostic Reports"; }
    void Render(UiRenderContext& ctx) override;

private:
    char tech_buf_[64] = "Lab Technician";
    char cust_buf_[64] = "JOB-0001";
    char symp_buf_[160] = "No power / primary rail check";
    char filename_buf_[128] = "MAHDI_Diag_Report.pdf";
    bool inc_meas_ = true;
    bool inc_charts_ = true;
    bool inc_therm_ = true;
    bool inc_findings_ = true;
    bool synced_init_ = false;
    std::string export_status_;
};

} // namespace mahdi::ui::views
