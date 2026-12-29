#pragma once

#include <Windows.h>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace mahdi::hal::usb {

class SerialTransport {
public:
    SerialTransport() = default;
    ~SerialTransport();

    SerialTransport(const SerialTransport&) = delete;
    SerialTransport& operator=(const SerialTransport&) = delete;

    bool Open(const std::string& port_name, int baud_rate = 115200);
    void Close();
    bool IsOpen() const;

    bool WriteBytes(const uint8_t* data, size_t len);
    bool WriteLine(const std::string& line);
    bool ReadAvailable(std::vector<uint8_t>& out_bytes, DWORD timeout_ms = 50);
    bool ReadLine(std::string& out_line, DWORD timeout_ms = 400);

    std::string LastError() const;

private:
    mutable std::mutex mutex_;
    HANDLE handle_ = INVALID_HANDLE_VALUE;
    std::string last_error_;
};

} // namespace mahdi::hal::usb
