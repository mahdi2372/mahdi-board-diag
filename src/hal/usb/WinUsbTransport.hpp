#pragma once

#include <Windows.h>
#include <winusb.h>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace mahdi::hal::usb {

class WinUsbTransport {
public:
    WinUsbTransport() = default;
    ~WinUsbTransport();

    WinUsbTransport(const WinUsbTransport&) = delete;
    WinUsbTransport& operator=(const WinUsbTransport&) = delete;

    bool Open(const std::string& device_path);
    void Close();
    bool IsOpen() const;

    bool WriteBulk(const uint8_t* data, size_t len);
    bool ReadBulk(std::vector<uint8_t>& out_bytes);
    std::string LastError() const;

private:
    mutable std::mutex mutex_;
    HANDLE file_handle_ = INVALID_HANDLE_VALUE;
    WINUSB_INTERFACE_HANDLE winusb_handle_ = nullptr;
    UCHAR bulk_in_pipe_ = 0;
    UCHAR bulk_out_pipe_ = 0;
    std::string last_error_;
};

} // namespace mahdi::hal::usb
