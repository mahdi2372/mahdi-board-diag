#include "hal/usb/WinUsbTransport.hpp"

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

WinUsbTransport::~WinUsbTransport() {
    Close();
}

bool WinUsbTransport::Open(const std::string& device_path) {
    Close();
    std::lock_guard<std::mutex> lock(mutex_);

    const std::wstring wpath = Utf8ToWide(device_path);
    HANDLE h = CreateFileW(
        wpath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED,
        nullptr);

    if (h == INVALID_HANDLE_VALUE) {
        last_error_ = "WinUSB CreateFileW failed (err " + std::to_string(GetLastError()) + ")";
        return false;
    }

    WINUSB_INTERFACE_HANDLE wusb = nullptr;
    if (!WinUsb_Initialize(h, &wusb)) {
        last_error_ = "WinUsb_Initialize failed (err " + std::to_string(GetLastError()) + ")";
        CloseHandle(h);
        return false;
    }

    USB_INTERFACE_DESCRIPTOR iface_desc{};
    if (!WinUsb_QueryInterfaceSettings(wusb, 0, &iface_desc)) {
        last_error_ = "WinUsb_QueryInterfaceSettings failed.";
        WinUsb_Free(wusb);
        CloseHandle(h);
        return false;
    }

    UCHAR in_pipe = 0;
    UCHAR out_pipe = 0;
    for (UCHAR i = 0; i < iface_desc.bNumEndpoints; ++i) {
        WINUSB_PIPE_INFORMATION pipe_info{};
        if (WinUsb_QueryPipe(wusb, 0, i, &pipe_info) && pipe_info.PipeType == UsbdPipeTypeBulk) {
            if (USB_ENDPOINT_DIRECTION_IN(pipe_info.PipeId)) {
                in_pipe = pipe_info.PipeId;
            } else {
                out_pipe = pipe_info.PipeId;
            }
        }
    }

    if (in_pipe == 0 || out_pipe == 0) {
        last_error_ = "WinUSB device missing required Bulk IN/OUT endpoints.";
        WinUsb_Free(wusb);
        CloseHandle(h);
        return false;
    }

    ULONG timeout_ms = 100;
    WinUsb_SetPipePolicy(wusb, in_pipe, PIPE_TRANSFER_TIMEOUT, sizeof(timeout_ms), &timeout_ms);
    WinUsb_SetPipePolicy(wusb, out_pipe, PIPE_TRANSFER_TIMEOUT, sizeof(timeout_ms), &timeout_ms);

    file_handle_ = h;
    winusb_handle_ = wusb;
    bulk_in_pipe_ = in_pipe;
    bulk_out_pipe_ = out_pipe;
    last_error_.clear();
    return true;
}

void WinUsbTransport::Close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (winusb_handle_) {
        WinUsb_Free(winusb_handle_);
        winusb_handle_ = nullptr;
    }
    if (file_handle_ != INVALID_HANDLE_VALUE) {
        CloseHandle(file_handle_);
        file_handle_ = INVALID_HANDLE_VALUE;
    }
    bulk_in_pipe_ = 0;
    bulk_out_pipe_ = 0;
}

bool WinUsbTransport::IsOpen() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return winusb_handle_ != nullptr;
}

bool WinUsbTransport::WriteBulk(const uint8_t* data, size_t len) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!winusb_handle_) {
        last_error_ = "WinUSB not open.";
        return false;
    }
    ULONG transferred = 0;
    if (!WinUsb_WritePipe(winusb_handle_, bulk_out_pipe_, const_cast<PUCHAR>(data),
                          static_cast<ULONG>(len), &transferred, nullptr) ||
        transferred != len) {
        last_error_ = "WinUsb_WritePipe failed (err " + std::to_string(GetLastError()) + ")";
        return false;
    }
    return true;
}

bool WinUsbTransport::ReadBulk(std::vector<uint8_t>& out_bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    out_bytes.clear();
    if (!winusb_handle_) {
        return false;
    }
    uint8_t buf[2048]{};
    ULONG transferred = 0;
    if (!WinUsb_ReadPipe(winusb_handle_, bulk_in_pipe_, buf, sizeof(buf), &transferred, nullptr)) {
        const DWORD err = GetLastError();
        if (err == ERROR_SEM_TIMEOUT) {
            return true; // Timeout with 0 bytes is benign
        }
        last_error_ = "WinUsb_ReadPipe failed (err " + std::to_string(err) + ")";
        return false;
    }
    if (transferred > 0) {
        out_bytes.assign(buf, buf + transferred);
    }
    return true;
}

std::string WinUsbTransport::LastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_error_;
}

} // namespace mahdi::hal::usb
