#include "vision/ComponentDetector.hpp"
#include <algorithm>
#include <cstdio>

namespace mahdi::vision {

namespace {
float ComputeIoU(const RawDetectionBox& a, const RawDetectionBox& b) {
    const float ix1 = std::max(a.x1, b.x1);
    const float iy1 = std::max(a.y1, b.y1);
    const float ix2 = std::min(a.x2, b.x2);
    const float iy2 = std::min(a.y2, b.y2);
    const float iw = std::max(0.0f, ix2 - ix1);
    const float ih = std::max(0.0f, iy2 - iy1);
    const float inter = iw * ih;
    const float area_a = std::max(0.0f, a.x2 - a.x1) * std::max(0.0f, a.y2 - a.y1);
    const float area_b = std::max(0.0f, b.x2 - b.x1) * std::max(0.0f, b.y2 - b.y1);
    const float uni = area_a + area_b - inter;
    return (uni > 1e-6f) ? (inter / uni) : 0.0f;
}
} // namespace

std::vector<RawDetectionBox> ComponentDetector::ApplyNms(std::vector<RawDetectionBox> boxes, float iou_threshold) {
    std::sort(boxes.begin(), boxes.end(), [](const RawDetectionBox& a, const RawDetectionBox& b) {
        return a.confidence > b.confidence;
    });
    std::vector<RawDetectionBox> keep;
    std::vector<bool> suppressed(boxes.size(), false);
    for (size_t i = 0; i < boxes.size(); ++i) {
        if (suppressed[i]) continue;
        keep.push_back(boxes[i]);
        for (size_t j = i + 1; j < boxes.size(); ++j) {
            if (!suppressed[j] && boxes[i].class_id == boxes[j].class_id &&
                ComputeIoU(boxes[i], boxes[j]) > iou_threshold) {
                suppressed[j] = true;
            }
        }
    }
    return keep;
}

core::ComponentKind ComponentDetector::MapClassId(int class_id) {
    switch (class_id) {
    case 0: return core::ComponentKind::Capacitor;
    case 1: return core::ComponentKind::Resistor;
    case 2: return core::ComponentKind::Inductor;
    case 3: return core::ComponentKind::Diode;
    case 4: return core::ComponentKind::IcPmic;
    case 5: return core::ComponentKind::Connector;
    case 6: return core::ComponentKind::TestPoint;
    default: return core::ComponentKind::Unknown;
    }
}

bool ComponentDetector::DetectOnImage(OnnxEngine& engine,
                                      const ImageBuffer& board_img,
                                      float conf_threshold,
                                      std::vector<DetectedSmdComponent>& out_results,
                                      std::string& out_err) {
    out_results.clear();
    if (!engine.IsModelLoaded()) {
        out_err = "AI component detection requires a verified .onnx SMD model (Settings -> ONNX Model).";
        return false;
    }
    if (!board_img.Valid()) {
        out_err = "No valid board image loaded.";
        return false;
    }

    constexpr int kTileSize = 640;
    constexpr int kStride = 544; // 15% overlap
    std::vector<RawDetectionBox> all_boxes;

    const int cols = std::max(1, (board_img.width - 1) / kStride + 1);
    const int rows = std::max(1, (board_img.height - 1) / kStride + 1);

    std::vector<uint8_t> tile_rgba(static_cast<size_t>(kTileSize) * kTileSize * 4, 0);

    for (int r = 0; r < rows; ++r) {
        const int sy = std::min(r * kStride, std::max(0, board_img.height - kTileSize));
        const int copy_h = std::min(kTileSize, board_img.height - sy);
        for (int c = 0; c < cols; ++c) {
            const int sx = std::min(c * kStride, std::max(0, board_img.width - kTileSize));
            const int copy_w = std::min(kTileSize, board_img.width - sx);

            std::fill(tile_rgba.begin(), tile_rgba.end(), 0);
            for (int y = 0; y < copy_h; ++y) {
                const size_t src_off = (static_cast<size_t>(sy + y) * board_img.width + sx) * 4;
                const size_t dst_off = static_cast<size_t>(y) * kTileSize * 4;
                std::copy_n(&board_img.rgba[src_off], static_cast<size_t>(copy_w) * 4, &tile_rgba[dst_off]);
            }

            std::vector<RawDetectionBox> tile_boxes;
            if (!engine.RunSmdDetectorTile(tile_rgba.data(), kTileSize, kTileSize, conf_threshold, tile_boxes, out_err)) {
                return false;
            }
            for (auto b : tile_boxes) {
                b.x1 += static_cast<float>(sx);
                b.x2 += static_cast<float>(sx);
                b.y1 += static_cast<float>(sy);
                b.y2 += static_cast<float>(sy);
                all_boxes.push_back(b);
            }
        }
    }

    auto merged = ApplyNms(std::move(all_boxes), 0.45f);
    int idx = 1;
    for (const auto& b : merged) {
        DetectedSmdComponent det;
        det.kind = MapClassId(b.class_id);
        char id_buf[32]{};
        snprintf(id_buf, sizeof(id_buf), "AI_%s_%03d", core::ComponentKindLabel(det.kind), idx++);
        det.temp_id = id_buf;
        det.norm_x = std::clamp(b.x1 / board_img.width, 0.0f, 1.0f);
        det.norm_y = std::clamp(b.y1 / board_img.height, 0.0f, 1.0f);
        det.norm_w = std::clamp((b.x2 - b.x1) / board_img.width, 0.002f, 1.0f);
        det.norm_h = std::clamp((b.y2 - b.y1) / board_img.height, 0.002f, 1.0f);
        det.confidence = b.confidence;
        det.tier = core::EpistemicTier::Inferred;
        out_results.push_back(std::move(det));
    }
    return true;
}

} // namespace mahdi::vision
