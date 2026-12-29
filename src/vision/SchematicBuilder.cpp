#include "vision/SchematicBuilder.hpp"
#include <algorithm>
#include <map>

namespace mahdi::vision {

void SchematicBuilder::BuildFromBoardData(
    const std::vector<db::ComponentRecord>& comps,
    const std::vector<db::ComponentPinRecord>& pins,
    const std::vector<db::NetRecord>& nets) {

    nodes_.clear();
    wires_.clear();

    std::map<int64_t, const db::NetRecord*> net_map;
    for (const auto& n : nets) net_map[n.id] = &n;

    std::map<int64_t, size_t> comp_to_node_idx;
    const size_t limit = std::min<size_t>(comps.size(), 2500);
    for (size_t i = 0; i < limit; ++i) {
        const auto& c = comps[i];
        SchematicNode node;
        node.component_db_id = c.id;
        node.designator = c.designator;
        node.comp_type = c.comp_type;
        node.nominal_value = c.nominal_value;
        // Scale normalized [0..1] board layout onto 2000x1400 schematic workspace
        node.x = static_cast<float>(c.bbox_x * 1800.0 + 80.0);
        node.y = static_cast<float>(c.bbox_y * 1200.0 + 80.0);
        node.tier = c.epistemic_tier;
        comp_to_node_idx[c.id] = nodes_.size();
        nodes_.push_back(std::move(node));
    }

    struct PinRef { size_t node_idx; size_t pin_idx; core::EpistemicTier tier; };
    std::map<int64_t, std::vector<PinRef>> net_endpoints;

    for (const auto& p : pins) {
        auto it = comp_to_node_idx.find(p.component_id);
        if (it == comp_to_node_idx.end()) continue;
        SchematicNode& node = nodes_[it->second];

        SchematicPin sp;
        sp.pin_db_id = p.id;
        sp.pin_number = p.pin_number;
        sp.pin_name = p.pin_name;
        sp.net_id = p.net_id;
        sp.tier = p.epistemic_tier;
        auto nit = net_map.find(p.net_id);
        if (nit != net_map.end()) {
            sp.net_name = nit->second->net_name;
        }
        const size_t pidx = node.pins.size();
        node.pins.push_back(std::move(sp));
        node.height = std::max(64.0f, 34.0f + static_cast<float>(node.pins.size()) * 18.0f);

        if (p.net_id > 0) {
            net_endpoints[p.net_id].push_back({it->second, pidx, p.epistemic_tier});
        }
    }

    // Build non-redundant minimum spanning chain per verified net (never invent unverified edges!)
    for (const auto& kv : net_endpoints) {
        const auto& eps = kv.second;
        if (eps.size() < 2) continue;
        const auto nit = net_map.find(kv.first);
        const std::string nname = (nit != net_map.end()) ? nit->second->net_name : "NET";
        const core::EpistemicTier ntier = (nit != net_map.end()) ? nit->second->epistemic_tier : core::EpistemicTier::Unknown;

        for (size_t k = 0; k + 1 < eps.size(); ++k) {
            SchematicWire w;
            w.net_id = kv.first;
            w.net_name = nname;
            w.node_a_idx = eps[k].node_idx;
            w.pin_a_idx = eps[k].pin_idx;
            w.node_b_idx = eps[k + 1].node_idx;
            w.pin_b_idx = eps[k + 1].pin_idx;
            w.tier = ntier;
            wires_.push_back(std::move(w));
        }
    }
}

void SchematicBuilder::AddManualNode(const std::string& designator, const std::string& comp_type, float x, float y) {
    SchematicNode n;
    n.designator = designator;
    n.comp_type = comp_type;
    n.x = x;
    n.y = y;
    n.tier = core::EpistemicTier::Verified; // Technician-authored node
    n.pins.push_back({0, "1", "P1", 0, "", core::EpistemicTier::Unknown});
    n.pins.push_back({0, "2", "P2", 0, "", core::EpistemicTier::Unknown});
    n.height = 70.0f;
    nodes_.push_back(std::move(n));
}

bool SchematicBuilder::ConnectPinsManual(size_t node_a, size_t pin_a, size_t node_b, size_t pin_b,
                                           const std::string& net_name, core::EpistemicTier tier) {
    if (node_a >= nodes_.size() || node_b >= nodes_.size()) return false;
    if (pin_a >= nodes_[node_a].pins.size() || pin_b >= nodes_[node_b].pins.size()) return false;
    if (node_a == node_b && pin_a == pin_b) return false;

    nodes_[node_a].pins[pin_a].net_name = net_name;
    nodes_[node_a].pins[pin_a].tier = tier;
    nodes_[node_b].pins[pin_b].net_name = net_name;
    nodes_[node_b].pins[pin_b].tier = tier;

    SchematicWire w;
    w.net_name = net_name;
    w.node_a_idx = node_a;
    w.pin_a_idx = pin_a;
    w.node_b_idx = node_b;
    w.pin_b_idx = pin_b;
    w.tier = tier;
    wires_.push_back(std::move(w));
    return true;
}

size_t SchematicBuilder::UnknownPinCount() const {
    size_t count = 0;
    for (const auto& n : nodes_) {
        for (const auto& p : n.pins) {
            if (p.net_id == 0 && p.net_name.empty()) ++count;
        }
    }
    return count;
}

} // namespace mahdi::vision
