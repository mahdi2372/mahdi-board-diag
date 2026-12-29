#include "hal/cameras/MfMicroscopeCapture.hpp"

#include <Windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <objbase.h>
#include <chrono>

namespace mahdi::hal::cameras {

namespace {
std::string WideToUtf8(const WCHAR* w) {
    if (!w) return {};
    int len = static_cast<int>(wcslen(w));
    if (len == 0) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, w, len, nullptr, 0, nullptr, nullptr);
    if (sz <= 0) return {};
    std::string out(static_cast<size_t>(sz), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, len, out.data(), sz, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (sz <= 0) return {};
    std::wstring out(static_cast<size_t>(sz), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), sz);
    return out;
}
} // namespace

MfMicroscopeCapture::MfMicroscopeCapture() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HRESULT hr = MFStartup(MF_VERSION);
    mf_started_ = SUCCEEDED(hr);
}

MfMicroscopeCapture::~MfMicroscopeCapture() {
    Close();
    if (mf_started_) {
        MFShutdown();
    }
}

std::vector<CameraDeviceInfo> MfMicroscopeCapture::EnumerateDevices() {
    std::vector<CameraDeviceInfo> list;
    if (!mf_started_) return list;

    IMFAttributes* attrs = nullptr;
    if (FAILED(MFCreateAttributes(&attrs, 1))) return list;
    attrs->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);

    IMFActivate** devices = nullptr;
    UINT32 count = 0;
    if (SUCCEEDED(MFEnumDeviceSources(attrs, &devices, &count))) {
        for (UINT32 i = 0; i < count; ++i) {
            WCHAR* name = nullptr;
            WCHAR* link = nullptr;
            UINT32 len = 0;
            CameraDeviceInfo info;
            if (SUCCEEDED(devices[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &name, &len))) {
                info.friendly_name = WideToUtf8(name);
                CoTaskMemFree(name);
            }
            if (SUCCEEDED(devices[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, &link, &len))) {
                info.symbolic_link = WideToUtf8(link);
                CoTaskMemFree(link);
            }
            if (!info.symbolic_link.empty()) {
                list.push_back(std::move(info));
            }
            devices[i]->Release();
        }
        CoTaskMemFree(devices);
    }
    attrs->Release();
    return list;
}

bool MfMicroscopeCapture::Open(const std::string& symbolic_link) {
    Close();
    std::lock_guard<std::mutex> lock(mutex_);
    if (!mf_started_) {
        last_error_ = "MediaFoundation not initialized.";
        return false;
    }

    IMFAttributes* src_attrs = nullptr;
    if (FAILED(MFCreateAttributes(&src_attrs, 2))) return false;
    src_attrs->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
    const std::wstring wlink = Utf8ToWide(symbolic_link);
    src_attrs->SetString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, wlink.c_str());

    IMFMediaSource* source = nullptr;
    HRESULT hr = MFCreateDeviceSource(src_attrs, &source);
    src_attrs->Release();
    if (FAILED(hr) || !source) {
        last_error_ = "Failed opening UVC microscope camera.";
        return false;
    }

    IMFAttributes* reader_attrs = nullptr;
    MFCreateAttributes(&reader_attrs, 1);
    if (reader_attrs) {
        reader_attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    }
    IMFSourceReader* reader = nullptr;
    hr = MFCreateSourceReaderFromMediaSource(source, reader_attrs, &reader);
    if (reader_attrs) reader_attrs->Release();
    source->Release();
    if (FAILED(hr) || !reader) {
        last_error_ = "Failed creating MFSourceReader.";
        return false;
    }

    IMFMediaType* rgb_type = nullptr;
    MFCreateMediaType(&rgb_type);
    rgb_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    rgb_type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    hr = reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, rgb_type);
    rgb_type->Release();
    if (FAILED(hr)) {
        reader->Release();
        last_error_ = "Camera refused RGB32 output conversion.";
        return false;
    }

    IMFMediaType* actual = nullptr;
    if (SUCCEEDED(reader->GetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &actual))) {
        UINT32 w = 0, h = 0;
        MFGetAttributeSize(actual, MF_MT_FRAME_SIZE, &w, &h);
        width_ = static_cast<int>(w);
        height_ = static_cast<int>(h);
        actual->Release();
    }

    reader_ = reader;
    active_name_ = symbolic_link;
    last_error_.clear();
    return width_ > 0 && height_ > 0;
}

void MfMicroscopeCapture::Close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (reader_) {
        reader_->Release();
        reader_ = nullptr;
    }
    width_ = 0;
    height_ = 0;
    active_name_.clear();
}

bool MfMicroscopeCapture::IsOpen() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return reader_ != nullptr;
}

std::string MfMicroscopeCapture::ActiveDeviceName() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return active_name_;
}

bool MfMicroscopeCapture::GrabLatestFrame(RgbaFrame& out_frame) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!reader_ || width_ <= 0 || height_ <= 0) {
        return false;
    }

    DWORD stream_idx = 0;
    DWORD flags = 0;
    LONGLONG ts = 0;
    IMFSample* sample = nullptr;
    HRESULT hr = reader_->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM),
                                     0, &stream_idx, &flags, &ts, &sample);
    if (FAILED(hr) || !sample) {
        return false;
    }

    IMFMediaBuffer* buf = nullptr;
    hr = sample->ConvertToContiguousBuffer(&buf);
    if (SUCCEEDED(hr) && buf) {
        BYTE* ptr = nullptr;
        DWORD max_len = 0, cur_len = 0;
        if (SUCCEEDED(buf->Lock(&ptr, &max_len, &cur_len))) {
            const size_t expected = static_cast<size_t>(width_) * static_cast<size_t>(height_) * 4;
            if (cur_len >= expected) {
                out_frame.width = width_;
                out_frame.height = height_;
                out_frame.timestamp_us = static_cast<uint64_t>(
                    std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count());
                out_frame.pixels.resize(expected);
                // Convert MF BGRx -> RGBA8
                for (size_t i = 0; i < expected; i += 4) {
                    out_frame.pixels[i + 0] = ptr[i + 2];
                    out_frame.pixels[i + 1] = ptr[i + 1];
                    out_frame.pixels[i + 2] = ptr[i + 0];
                    out_frame.pixels[i + 3] = 255;
                }
            }
            buf->Unlock();
        }
        buf->Release();
    }
    sample->Release();
    return !out_frame.pixels.empty();
}

std::string MfMicroscopeCapture::LastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_error_;
}

} // namespace mahdi::hal::cameras
