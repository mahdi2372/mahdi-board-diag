#pragma once

#include "hal/IThermalCamera.hpp"
#include <mutex>

struct IMFSourceReader;

namespace mahdi::hal::cameras {

class ThermalFrameCapture final : public IThermalCamera {
public:
    ThermalFrameCapture();
    ~ThermalFrameCapture() override;

    std::vector<CameraDeviceInfo> EnumerateDevices() override;
    bool Open(const std::string& symbolic_link) override;
    void Close() override;
    bool IsOpen() const override;
    void SetRadiometricCalibration(RadiometricMode mode, double emissivity, double ambient_c) override;
    bool GrabLatestThermalFrame(ThermalMatrixFrame& out_frame) override;
    std::string LastError() const override;

    static void ColorizeIronbow(float normalized_01, uint8_t& r, uint8_t& g, uint8_t& b) noexcept;

private:
    mutable std::mutex mutex_;
    bool mf_started_ = false;
    bool is_y16_ = false;
    IMFSourceReader* reader_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    RadiometricMode mode_ = RadiometricMode::DeciKelvinY16;
    double emissivity_ = 0.92;
    double ambient_c_ = 25.0;
    std::string last_error_;
};

} // namespace mahdi::hal::cameras
