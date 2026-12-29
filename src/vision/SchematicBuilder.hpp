#pragma once

#include "core/EpistemicTypes.hpp"
#include "db/DeviceRepository.hpp"
#include <string>
#include <vector>

namespace mahdi::vision {

struct SchematicPin {
    int64_t pin_db_id = 0;
    std::string pin_number;
    std::string pin_name;
    int64_t net_id = 0;
    std::string net_name;
    core::EpistemicTier tier = core::EpistemicTier::Unknown;
};

struct SchematicNode {
    int64_t component_db_id = 0;
    std::string designator;
    std::string comp_type;
    std::string nominal_value;
    float x = 0.0f;
    float y = 0.0f;
    float width = 140.0f;
    float height = 80.0f;
    core::EpistemicTier tier = core::EpistemicTier::Unknown;
    std::vector<SchematicPin> pins;
};

struct SchematicWire {
    int64_t net_id = 0;
    std::string net_name;
    size_t node_a_idx = 0;
    size_t pin_a_idx = 0;
    size_t node_b_idx = 0;
    size_t pin_b_idx = 0;
    core::EpistemicTier tier = core::EpistemicTier::Unknown;
    bool matches_reference = true;
};

class SchematicBuilder {
public:
    void BuildFromBoardData(
        const std::vector<db::ComponentRecord>& comps,
        const std::vector<db::ComponentPinRecord>& pins,
        const std::vector<db::NetRecord>& nets);

    void AddManualNode(const std::string& designator, const std::string& comp_type, float x, float y);
    bool ConnectPinsManual(size_t node_a, size_t pin_a, size_t node_b, size_t pin_b,
                           const std::string& net_name, core::EpistemicTier tier);

    std::vector<SchematicNode>& MutableNodes() { return nodes_; }
    const std::vector<SchematicNode>& Nodes() const { return nodes_; }
    const std::vector<SchematicWire>& Wires() const { return wires_; }

    size_t UnknownPinCount() const;

private:
    std::vector<SchematicNode> nodes_;
    std::vector<SchematicWire> wires_;
};

} // namespace mahdi::vision
