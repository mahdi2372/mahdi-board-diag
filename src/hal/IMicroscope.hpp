#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace mahdi::hal {

struct CameraDeviceInfo {
    std::string friendly_name;
    std::string symbolic_link;
};

struct RgbaFrame {
    int width = 0;
    int height = 0;
    uint64_t timestamp_us = 0;
    std::vector<uint8_t> pixels; // width * height * 4 RGBA8
};

class IMicroscope {
public:
    virtual ~IMicroscope() = default;

    virtual std::vector<CameraDeviceInfo> EnumerateDevices() = 0;
    virtual bool Open(const std::string& symbolic_link) = 0;
    virtual void Close() = 0;
    virtual bool IsOpen() const = 0;
    virtual std::string ActiveDeviceName() const = 0;
    virtual bool GrabLatestFrame(RgbaFrame& out_frame) = 0;
    virtual std::string LastError() const = 0;
};

} // namespace mahdi::hal
