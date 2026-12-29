#pragma once

#include "hal/usb/DeviceEnumerator.hpp"
#include "ui/views/IView.hpp"
#include <string>
#include <vector>

namespace mahdi::ui::views {

class DeviceConnectionView final : public IView {
public:
    const char* Title() const override { return "Device Connection"; }
    void Render(UiRenderContext& ctx) override;

private:
    void RefreshDevices(UiRenderContext& ctx);

    bool scanned_once_ = false;
    std::vector<hal::usb::SerialPortInfo> serial_ports_;
    std::vector<hal::usb::WinUsbDeviceInfo> winusb_devs_;
    std::vector<hal::CameraDeviceInfo> cameras_;
    int sel_pod_idx_ = 0;
    int sel_psu_port_idx_ = 0;
    int sel_psu_profile_idx_ = 0;
    int sel_scope_idx_ = 0;
    int sel_therm_idx_ = 0;
    std::string status_banner_;
};

} // namespace mahdi::ui::views
