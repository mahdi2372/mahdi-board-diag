#include "hal/usb/SerialTransport.hpp"

#include <vector>

namespace mahdi::hal::usb {

namespace {
std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (sz <= 0) return {};
    std::wstring out(static_cast<size_t>(sz), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), sz);
    return out;
}
} // namespace

SerialTransport::~SerialTransport() {
    Close();
}

bool SerialTransport::Open(const std::string& port_name, int baud_rate) {
    Close();
    std::lock_guard<std::mutex> lock(mutex_);

    std::string full_path = port_name;
    if (full_path.rfind("\\\\.\\", 0) != 0) {
        full_path = "\\\\.\\" + port_name;
    }

    const std::wstring wpath = Utf8ToWide(full_path);
    HANDLE h = CreateFileW(
        wpath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);

    if (h == INVALID_HANDLE_VALUE) {
        last_error_ = "Failed to open serial port " + port_name + " (Win32 err " + std::to_string(GetLastError()) + ")";
        return false;
    }

    SetupComm(h, 16384, 16384);

    DCB dcb{};
    dcb.DCBlength = sizeof(DCB);
    if (!GetCommState(h, &dcb)) {
        CloseHandle(h);
        last_error_ = "GetCommState failed.";
        return false;
    }

    dcb.BaudRate = static_cast<DWORD>(baud_rate);
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;

    if (!SetCommState(h, &dcb)) {
        CloseHandle(h);
        last_error_ = "SetCommState failed.";
        return false;
    }

    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = 10;
    timeouts.ReadTotalTimeoutMultiplier = 1;
    timeouts.ReadTotalTimeoutConstant = 40;
    timeouts.WriteTotalTimeoutMultiplier = 1;
    timeouts.WriteTotalTimeoutConstant = 100;
    SetCommTimeouts(h, &timeouts);

    PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);
    handle_ = h;
    last_error_.clear();
    return true;
}

void SerialTransport::Close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (handle_ != INVALID_HANDLE_VALUE) {
        CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
    }
}

bool SerialTransport::IsOpen() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return handle_ != INVALID_HANDLE_VALUE;
}

bool SerialTransport::WriteBytes(const uint8_t* data, size_t len) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (handle_ == INVALID_HANDLE_VALUE) {
        last_error_ = "Port not open.";
        return false;
    }
    DWORD written = 0;
    if (!WriteFile(handle_, data, static_cast<DWORD>(len), &written, nullptr) || written != len) {
        last_error_ = "Serial WriteFile failed (err " + std::to_string(GetLastError()) + ")";
        return false;
    }
    return true;
}

bool SerialTransport::WriteLine(const std::string& line) {
    std::string with_nl = line;
    if (with_nl.empty() || with_nl.back() != '\n') {
        with_nl.push_back('\n');
    }
    return WriteBytes(reinterpret_cast<const uint8_t*>(with_nl.data()), with_nl.size());
}

bool SerialTransport::ReadAvailable(std::vector<uint8_t>& out_bytes, DWORD timeout_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    out_bytes.clear();
    if (handle_ == INVALID_HANDLE_VALUE) {
        return false;
    }

    COMMTIMEOUTS t{};
    t.ReadIntervalTimeout = 5;
    t.ReadTotalTimeoutMultiplier = 0;
    t.ReadTotalTimeoutConstant = timeout_ms;
    t.WriteTotalTimeoutMultiplier = 1;
    t.WriteTotalTimeoutConstant = 100;
    SetCommTimeouts(handle_, &t);

    uint8_t buf[2048]{};
    DWORD read_count = 0;
    if (!ReadFile(handle_, buf, sizeof(buf), &read_count, nullptr)) {
        last_error_ = "Serial ReadFile failed (err " + std::to_string(GetLastError()) + ")";
        return false;
    }
    if (read_count > 0) {
        out_bytes.assign(buf, buf + read_count);
    }
    return true;
}

bool SerialTransport::ReadLine(std::string& out_line, DWORD timeout_ms) {
    out_line.clear();
    const DWORD start = GetTickCount();
    std::vector<uint8_t> chunk;
    while (GetTickCount() - start < timeout_ms) {
        if (!ReadAvailable(chunk, 30)) {
            return false;
        }
        for (uint8_t b : chunk) {
            if (b == '\n') {
                while (!out_line.empty() && out_line.back() == '\r') {
                    out_line.pop_back();
                }
                return true;
            }
            out_line.push_back(static_cast<char>(b));
        }
    }
    return !out_line.empty();
}

std::string SerialTransport::LastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_error_;
}

} // namespace mahdi::hal::usb
