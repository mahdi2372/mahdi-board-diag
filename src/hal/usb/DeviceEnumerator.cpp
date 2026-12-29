#include "hal/usb/DeviceEnumerator.hpp"

#include <Windows.h>
#include <SetupAPI.h>
#include <devguid.h>
#include <algorithm>
#include <cctype>
#include <regex>

namespace mahdi::hal::usb {

namespace {
// {7C8B93F2-324A-4B9E-8F58-1C2E54B29D11} matches drivers/mahdi_diag_pod_winusb.inf
constexpr GUID kGuidMahdiPod = {
    0x7c8b93f2, 0x324a, 0x4b9e, {0x8f, 0x58, 0x1c, 0x2e, 0x54, 0xb2, 0x9d, 0x11}
};

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (sz <= 0) return {};
    std::string out(static_cast<size_t>(sz), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), sz, nullptr, nullptr);
    return out;
}

std::string QueryRegistryProp(HDEVINFO dev_info, SP_DEVINFO_DATA* dev_data, DWORD prop) {
    wchar_t buf[512]{};
    DWORD req_size = 0;
    DWORD reg_type = 0;
    if (SetupDiGetDeviceRegistryPropertyW(
            dev_info, dev_data, prop, &reg_type,
            reinterpret_cast<PBYTE>(buf), sizeof(buf), &req_size)) {
        return WideToUtf8(buf);
    }
    return {};
}

std::string ToUpperAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}
} // namespace

std::vector<SerialPortInfo> DeviceEnumerator::EnumerateSerialPorts() {
    std::vector<SerialPortInfo> ports;
    HDEVINFO dev_info = SetupDiGetClassDevsW(&GUID_DEVCLASS_PORTS, nullptr, nullptr, DIGCF_PRESENT);
    if (dev_info == INVALID_HANDLE_VALUE) {
        return ports;
    }

    SP_DEVINFO_DATA dev_data{};
    dev_data.cbSize = sizeof(SP_DEVINFO_DATA);
    const std::regex com_re(R"(\((COM\d+)\))", std::regex_constants::icase);

    for (DWORD i = 0; SetupDiEnumDeviceInfo(dev_info, i, &dev_data); ++i) {
        std::string friendly = QueryRegistryProp(dev_info, &dev_data, SPDRP_FRIENDLYNAME);
        std::string hwid = QueryRegistryProp(dev_info, &dev_data, SPDRP_HARDWAREID);
        std::string port_name;

        std::smatch m;
        if (std::regex_search(friendly, m, com_re) && m.size() > 1) {
            port_name = ToUpperAscii(m[1].str());
        } else {
            HKEY hkey = SetupDiOpenDevRegKey(dev_info, &dev_data, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
            if (hkey != INVALID_HANDLE_VALUE) {
                wchar_t pbuf[64]{};
                DWORD psize = sizeof(pbuf);
                DWORD ptype = 0;
                if (RegQueryValueExW(hkey, L"PortName", nullptr, &ptype,
                                     reinterpret_cast<LPBYTE>(pbuf), &psize) == ERROR_SUCCESS) {
                    port_name = ToUpperAscii(WideToUtf8(pbuf));
                }
                RegCloseKey(hkey);
            }
        }

        if (port_name.rfind("COM", 0) == 0) {
            SerialPortInfo info;
            info.port_name = port_name;
            info.friendly_name = friendly.empty() ? port_name : friendly;
            info.hardware_id = hwid;
            const std::string upper_hw = ToUpperAscii(hwid);
            info.looks_like_mahdi_pod =
                (upper_hw.find("VID_1209") != std::string::npos &&
                 upper_hw.find("PID_4D44") != std::string::npos) ||
                (ToUpperAscii(friendly).find("MAHDI") != std::string::npos);
            ports.push_back(std::move(info));
        }
    }

    SetupDiDestroyDeviceInfoList(dev_info);
    return ports;
}

std::vector<WinUsbDeviceInfo> DeviceEnumerator::EnumerateMahdiWinUsbDevices() {
    std::vector<WinUsbDeviceInfo> out;
    HDEVINFO dev_info = SetupDiGetClassDevsW(
        &kGuidMahdiPod, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (dev_info == INVALID_HANDLE_VALUE) {
        return out;
    }

    SP_DEVICE_INTERFACE_DATA if_data{};
    if_data.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA);

    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(
             dev_info, nullptr, &kGuidMahdiPod, i, &if_data);
         ++i) {
        DWORD req_size = 0;
        SetupDiGetDeviceInterfaceDetailW(dev_info, &if_data, nullptr, 0, &req_size, nullptr);
        if (req_size == 0) continue;

        std::vector<uint8_t> detail_buf(req_size, 0);
        auto* detail = reinterpret_cast<PSP_DEVICE_INTERFACE_DETAIL_DATA_W>(detail_buf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        SP_DEVINFO_DATA dev_data{};
        dev_data.cbSize = sizeof(SP_DEVINFO_DATA);

        if (SetupDiGetDeviceInterfaceDetailW(dev_info, &if_data, detail, req_size, nullptr, &dev_data)) {
            WinUsbDeviceInfo info;
            info.device_path = WideToUtf8(detail->DevicePath);
            info.friendly_name = QueryRegistryProp(dev_info, &dev_data, SPDRP_DEVICEDESC);
            info.hardware_id = QueryRegistryProp(dev_info, &dev_data, SPDRP_HARDWAREID);
            out.push_back(std::move(info));
        }
    }

    SetupDiDestroyDeviceInfoList(dev_info);
    return out;
}

} // namespace mahdi::hal::usb
