#include "vision/OnnxEngine.hpp"
#include "core/Logger.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#ifdef MAHDI_HAS_ONNXRUNTIME
#include <onnxruntime_cxx_api.h>
#include <Windows.h>
#endif

namespace mahdi::vision {

struct OnnxEngine::Impl {
    OnnxRuntimeStatus status;
#ifdef MAHDI_HAS_ONNXRUNTIME
    std::unique_ptr<Ort::Env> env;
    std::unique_ptr<Ort::Session> session;
    std::string input_name;
    std::string output_name;
    int input_w = 640;
    int input_h = 640;
#endif
};

OnnxEngine::OnnxEngine() : impl_(std::make_unique<Impl>()) {
#ifdef MAHDI_HAS_ONNXRUNTIME
    impl_->status.sdk_compiled = true;
    impl_->status.status_message = "ONNX Runtime ready; load a verified .onnx SMD detector model to enable AI vision.";
    try {
        impl_->env = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "MahdiBoardDiag");
    } catch (const std::exception& e) {
        impl_->status.status_message = std::string("ORT env init error: ") + e.what();
    }
#else
    impl_->status.sdk_compiled = false;
    impl_->status.status_message = "Built without ONNX Runtime SDK.";
#endif
}

OnnxEngine::~OnnxEngine() = default;

bool OnnxEngine::LoadModel(const std::filesystem::path& onnx_path,
                           bool prefer_directml,
                           const std::string& expected_sha256) {
#ifdef MAHDI_HAS_ONNXRUNTIME
    Unload();
    if (!std::filesystem::exists(onnx_path)) {
        impl_->status.status_message = "ONNX model file not found: " + onnx_path.u8string();
        return false;
    }

    const std::string actual_sha = ImageIo::ComputeFileSha256Hex(onnx_path);
    if (!expected_sha256.empty() && actual_sha != expected_sha256) {
        impl_->status.status_message = "ONNX model SHA-256 verification failed! Refusing unverified weights.";
        return false;
    }

    try {
        Ort::SessionOptions opts;
        opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        bool dml_ok = false;
        if (prefer_directml) {
            HMODULE ort_mod = GetModuleHandleW(L"onnxruntime.dll");
            if (ort_mod) {
                using FnDml = OrtStatus* (ORT_API_CALL*)(OrtSessionOptions*, int);
                auto fn = reinterpret_cast<FnDml>(GetProcAddress(ort_mod, "OrtSessionOptionsAppendExecutionProvider_DML"));
                if (fn) {
                    opts.DisableMemPattern();
                    opts.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
                    OrtStatus* st = fn(opts, 0);
                    if (st == nullptr) {
                        dml_ok = true;
                    } else {
                        Ort::GetApi().ReleaseStatus(st);
                    }
                }
            }
        }

        const std::wstring wpath = onnx_path.wstring();
        impl_->session = std::make_unique<Ort::Session>(*impl_->env, wpath.c_str(), opts);

        Ort::AllocatorWithDefaultOptions alloc;
        if (impl_->session->GetInputCount() > 0) {
            auto in_name = impl_->session->GetInputNameAllocated(0, alloc);
            impl_->input_name = in_name.get();
        }
        if (impl_->session->GetOutputCount() > 0) {
            auto out_name = impl_->session->GetOutputNameAllocated(0, alloc);
            impl_->output_name = out_name.get();
        }

        impl_->status.model_loaded = true;
        impl_->status.using_directml = dml_ok;
        impl_->status.active_provider = dml_ok ? "DirectML (GPU)" : "CPU (AVX2)";
        impl_->status.model_path = onnx_path.u8string();
        impl_->status.model_sha256 = actual_sha;
        impl_->status.status_message = "Loaded model via " + impl_->status.active_provider;
        core::Logger::Instance().Log(core::LogLevel::Info, "ONNX", impl_->status.status_message);
        return true;
    } catch (const std::exception& e) {
        impl_->status.model_loaded = false;
        impl_->status.status_message = std::string("ONNX load error: ") + e.what();
        return false;
    }
#else
    (void)onnx_path;
    (void)prefer_directml;
    (void)expected_sha256;
    impl_->status.status_message = "ONNX Runtime not linked in this build.";
    return false;
#endif
}

void OnnxEngine::Unload() {
#ifdef MAHDI_HAS_ONNXRUNTIME
    impl_->session.reset();
    impl_->input_name.clear();
    impl_->output_name.clear();
#endif
    impl_->status.model_loaded = false;
    impl_->status.using_directml = false;
    impl_->status.active_provider = "NONE";
}

bool OnnxEngine::IsModelLoaded() const {
    return impl_->status.model_loaded;
}

OnnxRuntimeStatus OnnxEngine::Status() const {
    return impl_->status;
}

bool OnnxEngine::RunSmdDetectorTile(const uint8_t* rgba_tile,
                                    int tile_w,
                                    int tile_h,
                                    float conf_threshold,
                                    std::vector<RawDetectionBox>& out_boxes,
                                    std::string& out_err) {
    out_boxes.clear();
#ifdef MAHDI_HAS_ONNXRUNTIME
    if (!impl_->status.model_loaded || !impl_->session) {
        out_err = "No ONNX model loaded.";
        return false;
    }
    if (!rgba_tile || tile_w <= 0 || tile_h <= 0) {
        out_err = "Invalid image tile.";
        return false;
    }

    const int W = impl_->input_w;
    const int H = impl_->input_h;
    std::vector<float> tensor_data(static_cast<size_t>(3) * W * H, 0.0f);

    // Resize bilinear + NCHW RGB [0..1]
    for (int y = 0; y < H; ++y) {
        const float sy = (static_cast<float>(y) + 0.5f) * tile_h / H - 0.5f;
        const int y0 = std::clamp(static_cast<int>(std::floor(sy)), 0, tile_h - 1);
        for (int x = 0; x < W; ++x) {
            const float sx = (static_cast<float>(x) + 0.5f) * tile_w / W - 0.5f;
            const int x0 = std::clamp(static_cast<int>(std::floor(sx)), 0, tile_w - 1);
            const size_t pi = (static_cast<size_t>(y0) * tile_w + x0) * 4;
            const size_t idx = static_cast<size_t>(y) * W + x;
            tensor_data[0 * W * H + idx] = rgba_tile[pi + 0] / 255.0f;
            tensor_data[1 * W * H + idx] = rgba_tile[pi + 1] / 255.0f;
            tensor_data[2 * W * H + idx] = rgba_tile[pi + 2] / 255.0f;
        }
    }

    try {
        std::array<int64_t, 4> in_shape{1, 3, H, W};
        Ort::MemoryInfo mem_info = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        Ort::Value in_tensor = Ort::Value::CreateTensor<float>(
            mem_info, tensor_data.data(), tensor_data.size(), in_shape.data(), in_shape.size());

        const char* in_names[] = {impl_->input_name.c_str()};
        const char* out_names[] = {impl_->output_name.c_str()};

        auto outputs = impl_->session->Run(Ort::RunOptions{nullptr}, in_names, &in_tensor, 1, out_names, 1);
        if (outputs.empty() || !outputs[0].IsTensor()) {
            out_err = "ONNX inference produced no tensor output.";
            return false;
        }

        auto shape_info = outputs[0].GetTensorTypeAndShapeInfo();
        auto dims = shape_info.GetShape();
        const float* raw = outputs[0].GetTensorData<float>();

        // Standard YOLOv8 output [1, 4+C, N]
        if (dims.size() == 3 && dims[0] == 1 && dims[1] >= 5 && dims[2] > 0) {
            const int channels = static_cast<int>(dims[1]);
            const int num_anchors = static_cast<int>(dims[2]);
            const int num_classes = channels - 4;
            const float sx = static_cast<float>(tile_w) / static_cast<float>(W);
            const float sy = static_cast<float>(tile_h) / static_cast<float>(H);

            for (int a = 0; a < num_anchors; ++a) {
                int best_cls = 0;
                float best_score = 0.0f;
                for (int c = 0; c < num_classes; ++c) {
                    const float sc = raw[(4 + c) * num_anchors + a];
                    if (sc > best_score) {
                        best_score = sc;
                        best_cls = c;
                    }
                }
                if (best_score >= conf_threshold) {
                    const float cx = raw[0 * num_anchors + a] * sx;
                    const float cy = raw[1 * num_anchors + a] * sy;
                    const float bw = raw[2 * num_anchors + a] * sx;
                    const float bh = raw[3 * num_anchors + a] * sy;
                    RawDetectionBox box;
                    box.x1 = cx - bw * 0.5f;
                    box.y1 = cy - bh * 0.5f;
                    box.x2 = cx + bw * 0.5f;
                    box.y2 = cy + bh * 0.5f;
                    box.class_id = best_cls;
                    box.confidence = best_score;
                    out_boxes.push_back(box);
                }
            }
        }
        return true;
    } catch (const std::exception& e) {
        out_err = std::string("ONNX inference error: ") + e.what();
        return false;
    }
#else
    (void)rgba_tile; (void)tile_w; (void)tile_h; (void)conf_threshold;
    out_err = "ONNX Runtime disabled.";
    return false;
#endif
}

} // namespace mahdi::vision
