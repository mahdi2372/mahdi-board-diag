#pragma once

#include "vision/ImageIo.hpp"
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace mahdi::vision {

struct OnnxRuntimeStatus {
    bool sdk_compiled = false;
    bool model_loaded = false;
    bool using_directml = false;
    std::string active_provider = "NONE";
    std::string model_path;
    std::string model_sha256;
    std::string status_message;
};

struct RawDetectionBox {
    float x1 = 0.0f;
    float y1 = 0.0f;
    float x2 = 0.0f;
    float y2 = 0.0f;
    int class_id = 0;
    float confidence = 0.0f;
};

class OnnxEngine {
public:
    OnnxEngine();
    ~OnnxEngine();

    bool LoadModel(const std::filesystem::path& onnx_path,
                   bool prefer_directml,
                   const std::string& expected_sha256 = "");
    void Unload();

    bool IsModelLoaded() const;
    OnnxRuntimeStatus Status() const;

    // Runs YOLO-style RGB [1, 3, 640, 640] inference on a tile
    bool RunSmdDetectorTile(const uint8_t* rgba_tile,
                            int tile_w,
                            int tile_h,
                            float conf_threshold,
                            std::vector<RawDetectionBox>& out_boxes,
                            std::string& out_err);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mahdi::vision
