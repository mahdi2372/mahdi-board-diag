#pragma once

#include "hal/IMicroscope.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace mahdi::hal {

struct ThermalMatrixFrame {
    int width = 0;
    int height = 0;
    uint64_t timestamp_us = 0;
    double min_temp_c = 0.0;
    double max_temp_c = 0.0;
    int hotspot_x = 0;
    int hotspot_y = 0;
    std::vector<float> celsius_grid;   // width * height
    std::vector<uint8_t> colorized_rgba; // width * height * 4 Ironbow LUT
};

enum class RadiometricMode : uint8_t {
    DeciKelvinY16 = 0, // raw_u16 / 10.0 - 273.15 (common UVC Y16 thermal standard)
    CentiKelvinY16 = 1,// raw_u16 / 100.0 - 273.15
    LinearScaledU16 = 2// offset + scale * raw_u16
};

class IThermalCamera {
public:
    virtual ~IThermalCamera() = default;

    virtual std::vector<CameraDeviceInfo> EnumerateDevices() = 0;
    virtual bool Open(const std::string& symbolic_link) = 0;
    virtual void Close() = 0;
    virtual bool IsOpen() const = 0;
    virtual void SetRadiometricCalibration(RadiometricMode mode, double emissivity, double ambient_c) = 0;
    virtual bool GrabLatestThermalFrame(ThermalMatrixFrame& out_frame) = 0;
    virtual std::string LastError() const = 0;
};

} // namespace mahdi::hal
