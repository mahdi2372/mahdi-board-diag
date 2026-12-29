#pragma once

#include "core/EpistemicTypes.hpp"
#include "db/DeviceRepository.hpp"
#include <string>
#include <vector>

namespace mahdi::engines {

enum class RailHealthState {
    Unknown = 0,
    Normal,
    Undervolt,
    Overvolt,
    Overcurrent,
    ShortedCold
};

struct PowerFlowNode {
    int64_t rail_id = 0;
    std::string rail_name;
    std::string category;
    std::string source_ic;
    core::EpistemicTier doc_tier = core::EpistemicTier::Unknown;

    bool has_live_voltage = false;
    bool has_live_current = false;
    bool has_cold_resistance = false;
    double measured_v = 0.0;
    double measured_i_a = 0.0;
    double measured_ohms = 0.0;

    double nominal_v = 0.0;
    double min_v = 0.0;
    double max_v = 0.0;
    bool has_nominal_v = false;

    RailHealthState health = RailHealthState::Unknown;
    double canvas_x = 0.0;
    double canvas_y = 0.0;
};

struct PowerFlowEdge {
    std::string from_rail;
    std::string to_rail;
    core::EpistemicTier tier = core::EpistemicTier::Unknown;
};

class PowerFlowEngine {
public:
    void RebuildFromRevision(
        const std::vector<db::PowerRailRecord>& rails,
        const std::vector<db::ReferenceMeasurementRecord>& refs);

    void ApplyLiveTelemetry(const core::LiveTelemetryFrame& frame);
    void ApplyRailResistance(const std::string& rail_name, double ohms);
    void ApplyRailVoltage(const std::string& rail_name, double volts);

    const std::vector<PowerFlowNode>& Nodes() const { return nodes_; }
    const std::vector<PowerFlowEdge>& Edges() const { return edges_; }

    static const char* HealthLabel(RailHealthState s) noexcept;

private:
    void RecomputeNodeHealth(PowerFlowNode& n);

    std::vector<PowerFlowNode> nodes_;
    std::vector<PowerFlowEdge> edges_;
    std::vector<db::ReferenceMeasurementRecord> refs_;
};

} // namespace mahdi::engines
