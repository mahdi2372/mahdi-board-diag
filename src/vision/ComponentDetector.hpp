#pragma once

#include "core/EpistemicTypes.hpp"
#include "vision/OnnxEngine.hpp"
#include <string>
#include <vector>

namespace mahdi::vision {

struct DetectedSmdComponent {
    std::string temp_id; // e.g., AI_CAP_001 (never fabricated OEM designator!)
    core::ComponentKind kind = core::ComponentKind::Unknown;
    float norm_x = 0.0f;
    float norm_y = 0.0f;
    float norm_w = 0.0f;
    float norm_h = 0.0f;
    float confidence = 0.0f;
    core::EpistemicTier tier = core::EpistemicTier::Inferred;
};

class ComponentDetector {
public:
    static std::vector<RawDetectionBox> ApplyNms(std::vector<RawDetectionBox> boxes, float iou_threshold = 0.45f);
    static core::ComponentKind MapClassId(int class_id);

    static bool DetectOnImage(OnnxEngine& engine,
                              const ImageBuffer& board_img,
                              float conf_threshold,
                              std::vector<DetectedSmdComponent>& out_results,
                              std::string& out_err);
};

} // namespace mahdi::vision
