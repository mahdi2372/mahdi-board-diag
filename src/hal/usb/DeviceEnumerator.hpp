#pragma once

#include <string>
#include <vector>

namespace mahdi::hal::usb {

struct SerialPortInfo {
    std::string port_name;      // e.g., "COM3"
    std::string friendly_name;  // e.g., "USB Serial Device (COM3)"
    std::string hardware_id;    // e.g., "USB\\VID_1209&PID_4D44..."
    bool looks_like_mahdi_pod = false;
};

struct WinUsbDeviceInfo {
    std::string device_path;
    std::string friendly_name;
    std::string hardware_id;
};

class DeviceEnumerator {
public:
    static std::vector<SerialPortInfo> EnumerateSerialPorts();
    static std::vector<WinUsbDeviceInfo> EnumerateMahdiWinUsbDevices();
};

} // namespace mahdi::hal::usb
