#include "engines/PowerFlowEngine.hpp"
#include <algorithm>
#include <cctype>

namespace mahdi::engines {

namespace {
std::string Upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}
} // namespace

const char* PowerFlowEngine::HealthLabel(RailHealthState s) noexcept {
    switch (s) {
    case RailHealthState::Unknown:     return "UNKNOWN";
    case RailHealthState::Normal:      return "NORMAL";
    case RailHealthState::Undervolt:   return "UNDERVOLT";
    case RailHealthState::Overvolt:    return "OVERVOLT";
    case RailHealthState::Overcurrent: return "OVERCURRENT";
    case RailHealthState::ShortedCold: return "SHORTED";
    }
    return "UNKNOWN";
}

void PowerFlowEngine::RebuildFromRevision(
    const std::vector<db::PowerRailRecord>& rails,
    const std::vector<db::ReferenceMeasurementRecord>& refs) {
    nodes_.clear();
    edges_.clear();
    refs_ = refs;

    if (rails.empty()) {
        // Default unverified Android power skeleton (explicitly marked UNKNOWN)
        const std::vector<std::pair<std::string, std::string>> skeleton = {
            {"USB_VBUS", "VBUS"},
            {"VBAT", "PRIMARY_BATT"},
            {"VPH_PWR", "SYSTEM_PWR"},
            {"VDD_CPU", "BUCK_CORE"},
            {"VDD_RAM", "BUCK_CORE"},
            {"VIO_1V8", "LDO_IO"}
        };
        float x = 40.0f;
        for (size_t i = 0; i < skeleton.size(); ++i) {
            PowerFlowNode n;
            n.rail_name = skeleton[i].first;
            n.category = skeleton[i].second;
            n.doc_tier = core::EpistemicTier::Unknown;
            n.canvas_x = (i < 2) ? 60.0 : (i == 2 ? 320.0 : 580.0);
            n.canvas_y = (i == 0) ? 70.0 : (i == 1 ? 210.0 : (i == 2 ? 140.0 : 40.0 + static_cast<double>(i - 3) * 110.0));
            nodes_.push_back(std::move(n));
            x += 100.0f;
        }
        edges_ = {
            {"USB_VBUS", "VPH_PWR", core::EpistemicTier::Unknown},
            {"VBAT", "VPH_PWR", core::EpistemicTier::Unknown},
            {"VPH_PWR", "VDD_CPU", core::EpistemicTier::Unknown},
            {"VPH_PWR", "VDD_RAM", core::EpistemicTier::Unknown},
            {"VPH_PWR", "VIO_1V8", core::EpistemicTier::Unknown}
        };
        return;
    }

    int col0 = 0, col1 = 0, col2 = 0;
    for (const auto& r : rails) {
        PowerFlowNode n;
        n.rail_id = r.id;
        n.rail_name = r.rail_name;
        n.category = r.rail_category;
        n.source_ic = r.source_ic;
        n.doc_tier = r.epistemic_tier;
        n.nominal_v = r.nominal_v;
        n.min_v = r.min_v;
        n.max_v = r.max_v;
        n.has_nominal_v = r.has_nominal_v;

        if (r.rail_category == "PRIMARY_BATT" || r.rail_category == "VBUS") {
            n.canvas_x = 50.0;
            n.canvas_y = 60.0 + (col0++) * 120.0;
        } else if (r.rail_category == "SYSTEM_PWR") {
            n.canvas_x = 320.0;
            n.canvas_y = 120.0 + (col1++) * 120.0;
        } else {
            n.canvas_x = 600.0;
            n.canvas_y = 40.0 + (col2++) * 95.0;
        }
        nodes_.push_back(std::move(n));
    }

    // Connect primary -> system -> bucks/LDOs according to verified rail hierarchy
    bool has_vph = false;
    std::string sys_name;
    for (const auto& n : nodes_) {
        if (n.category == "SYSTEM_PWR") {
            has_vph = true;
            sys_name = n.rail_name;
            break;
        }
    }
    if (has_vph) {
        for (const auto& n : nodes_) {
            if (n.category == "PRIMARY_BATT" || n.category == "VBUS") {
                edges_.push_back({n.rail_name, sys_name, n.doc_tier});
            } else if (n.category != "SYSTEM_PWR") {
                edges_.push_back({sys_name, n.rail_name, n.doc_tier});
            }
        }
    }
}

void PowerFlowEngine::ApplyLiveTelemetry(const core::LiveTelemetryFrame& frame) {
    for (auto& n : nodes_) {
        const std::string up = Upper(n.rail_name);
        if ((up == "VBAT" || n.category == "PRIMARY_BATT") && (frame.pod_valid || frame.psu_valid)) {
            n.has_live_voltage = true;
            n.has_live_current = true;
            n.measured_v = frame.vbat_v;
            n.measured_i_a = frame.current_a;
            RecomputeNodeHealth(n);
        } else if ((up.find("VBUS") != std::string::npos || n.category == "VBUS") && frame.pod_valid && frame.vbus_v > 0.0) {
            n.has_live_voltage = true;
            n.measured_v = frame.vbus_v;
            RecomputeNodeHealth(n);
        }
    }
}

void PowerFlowEngine::ApplyRailResistance(const std::string& rail_name, double ohms) {
    for (auto& n : nodes_) {
        if (Upper(n.rail_name) == Upper(rail_name)) {
            n.has_cold_resistance = true;
            n.measured_ohms = ohms;
            RecomputeNodeHealth(n);
        }
    }
}

void PowerFlowEngine::ApplyRailVoltage(const std::string& rail_name, double volts) {
    for (auto& n : nodes_) {
        if (Upper(n.rail_name) == Upper(rail_name)) {
            n.has_live_voltage = true;
            n.measured_v = volts;
            RecomputeNodeHealth(n);
        }
    }
}

void PowerFlowEngine::RecomputeNodeHealth(PowerFlowNode& n) {
    if (n.has_cold_resistance) {
        double min_floor = 10.0;
        bool has_floor = false;
        for (const auto& rm : refs_) {
            if (rm.power_rail_id == n.rail_id && rm.quantity_type == "OHM_4W") {
                min_floor = rm.normal_min;
                has_floor = true;
                break;
            }
        }
        if (has_floor && n.measured_ohms < min_floor) {
            n.health = RailHealthState::ShortedCold;
            return;
        }
    }

    if (n.has_live_voltage && n.has_nominal_v && n.max_v > 0.0) {
        if (n.measured_v < n.min_v) {
            n.health = RailHealthState::Undervolt;
            return;
        }
        if (n.measured_v > n.max_v) {
            n.health = RailHealthState::Overvolt;
            return;
        }
        n.health = RailHealthState::Normal;
        return;
    }

    n.health = RailHealthState::Unknown;
}

} // namespace mahdi::engines
