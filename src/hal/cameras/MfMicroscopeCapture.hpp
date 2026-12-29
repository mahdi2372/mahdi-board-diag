#pragma once

#include "hal/IMicroscope.hpp"
#include <mutex>

struct IMFSourceReader;

namespace mahdi::hal::cameras {

class MfMicroscopeCapture final : public IMicroscope {
public:
    MfMicroscopeCapture();
    ~MfMicroscopeCapture() override;

    std::vector<CameraDeviceInfo> EnumerateDevices() override;
    bool Open(const std::string& symbolic_link) override;
    void Close() override;
    bool IsOpen() const override;
    std::string ActiveDeviceName() const override;
    bool GrabLatestFrame(RgbaFrame& out_frame) override;
    std::string LastError() const override;

private:
    mutable std::mutex mutex_;
    bool mf_started_ = false;
    IMFSourceReader* reader_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    std::string active_name_;
    std::string last_error_;
};

} // namespace mahdi::hal::cameras
