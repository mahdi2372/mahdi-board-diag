#include "engines/FaultDetectionEngine.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace mahdi::engines {

std::vector<core::DiagnosticFinding> FaultDetectionEngine::Analyze(const FaultAnalysisInput& input) {
    std::vector<core::DiagnosticFinding> out;

    auto find_rail_name = [&](int64_t rail_id) -> std::string {
        for (const auto& r : input.rails) {
            if (r.id == rail_id) return r.rail_name;
        }
        return "UNKNOWN_RAIL";
    };

    // 1. Confirmed Electrical Abnormalities: Strict comparison of MEASURED vs VERIFIED baselines
    for (const auto& sample : input.measured_samples) {
        if (!sample.cal_valid) {
            continue; // Uncalibrated readings cannot produce CONFIRMED abnormalities
        }

        for (const auto& ref : input.references) {
            if (ref.epistemic_tier != core::EpistemicTier::Verified) continue;
            if (sample.power_rail_id > 0 && ref.power_rail_id != sample.power_rail_id) continue;
            if (sample.component_id > 0 && ref.component_id != sample.component_id) continue;
            if (sample.power_rail_id == 0 && sample.component_id == 0) continue;
            if (ref.quantity_type != sample.quantity_type) continue;

            const bool below_min = (sample.measured_value + sample.uncertainty_abs) < ref.normal_min;
            const bool above_max = (sample.measured_value - sample.uncertainty_abs) > ref.normal_max;
            if (!below_min && !above_max) continue;

            const std::string rail_name = find_rail_name(sample.power_rail_id);

            core::DiagnosticFinding f;
            f.finding_class = core::FindingClass::ConfirmedAbnormality;
            f.tier = core::EpistemicTier::Measured;
            f.rail_name = rail_name;
            f.confidence_pct = 100.0; // Factual statement of measurement out-of-bounds

            std::ostringstream title, ev;
            if (sample.quantity_type == "OHM_4W" && below_min && sample.measured_value < 5.0) {
                f.severity = core::FindingSeverity::Critical;
                title << "Confirmed Low-Impedance Short on " << rail_name;
            } else {
                f.severity = core::FindingSeverity::High;
                title << "Out-of-Range " << sample.quantity_type << " on " << rail_name;
            }
            ev << "MEASURED = " << sample.measured_value << " (+/-" << sample.uncertainty_abs << ") "
               << sample.unit << " via " << sample.instrument_uid
               << " | VERIFIED Normal = [" << ref.normal_min << ", " << ref.normal_max << "] "
               << ref.unit << " (Ref: " << ref.source_doc_ref << ")";

            f.title = title.str();
            f.evidence_summary = ev.str();
            f.confirmation_steps = {
                "Inspect rail components visually under microscope for corrosion or cracks.",
                "Do not inject full VBAT voltage while rail impedance is below verified minimum."
            };
            out.push_back(std::move(f));

            // Generate corresponding INFERRED root-cause hypotheses (never >95% until component isolated)
            bool matched_known = false;
            for (const auto& kf : input.known_faults) {
                if (kf.affected_rail_id == sample.power_rail_id && sample.power_rail_id > 0) {
                    matched_known = true;
                    core::DiagnosticFinding hyp;
                    hyp.finding_class = core::FindingClass::SuspectedFault;
                    hyp.tier = core::EpistemicTier::Inferred;
                    hyp.severity = core::FindingSeverity::High;
                    hyp.rail_name = rail_name;
                    hyp.title = "Suspected: " + kf.fault_title;
                    hyp.evidence_summary = kf.symptom_summary + " (Prior case ref: " + kf.source_ref + ")";
                    hyp.confidence_pct = 78.0;
                    hyp.confirmation_steps = {
                        kf.confirmation_steps,
                        "Re-measure " + rail_name + " after lifting candidate passive/coil to confirm isolation."
                    };
                    out.push_back(std::move(hyp));
                }
            }

            if (!matched_known && sample.quantity_type == "OHM_4W" && below_min) {
                core::DiagnosticFinding hyp;
                hyp.finding_class = core::FindingClass::SuspectedFault;
                hyp.tier = core::EpistemicTier::Inferred;
                hyp.severity = core::FindingSeverity::High;
                hyp.rail_name = rail_name;
                hyp.title = "Suspected Shorted Decoupling Cap or Supply IC on " + rail_name;
                hyp.evidence_summary = "Low rail impedance indicates parallel shunt path to GND across rail decoupling caps or connected IC.";
                hyp.confidence_pct = 65.0;
                hyp.confirmation_steps = {
                    "Apply Thermal-Tracer mode (<=1.0V, <=1.5A current limited) while observing under LWIR thermal camera.",
                    "Lift series buck inductor or candidate decoupling cap and re-measure impedance."
                };
                out.push_back(std::move(hyp));
            }
        }
    }

    // 2. Thermal Hotspot Correlation (strictly INFERRED until electrical confirmation)
    for (const auto& tc : input.thermal_captures) {
        const double delta = tc.max_temp_c - tc.min_temp_c;
        if (delta >= input.thermal_alert_delta_c && tc.max_temp_c >= 45.0) {
            core::DiagnosticFinding th;
            th.finding_class = core::FindingClass::SuspectedFault;
            th.tier = core::EpistemicTier::Inferred;
            th.severity = (tc.max_temp_c >= 75.0) ? core::FindingSeverity::Critical : core::FindingSeverity::High;
            th.title = "Suspected Thermal Hotspot Localization (" + tc.board_side + " Side)";
            std::ostringstream ev;
            ev << "Peak " << tc.max_temp_c << " C (DeltaT +" << delta << " C) at board coords ("
               << tc.hotspot_norm_x << ", " << tc.hotspot_norm_y << ") under bias "
               << tc.bias_voltage_v << "V / " << tc.bias_current_a << "A.";
            th.evidence_summary = ev.str();
            th.confidence_pct = std::min(85.0, 50.0 + delta * 0.8);
            th.confirmation_steps = {
                "Inspect component at thermal peak under microscope (heat from an IC can still be caused by a shorted downstream output!).",
                "Lift or isolate the heated component / downstream coil and verify short clears before permanent replacement."
            };
            out.push_back(std::move(th));
        }
    }

    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        if (a.finding_class != b.finding_class) {
            return static_cast<int>(a.finding_class) < static_cast<int>(b.finding_class);
        }
        return a.confidence_pct > b.confidence_pct;
    });

    return out;
}

} // namespace mahdi::engines
