#include "hal/cameras/ThermalFrameCapture.hpp"

#include <Windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <objbase.h>
#include <algorithm>
#include <chrono>
#include <cmath>

namespace mahdi::hal::cameras {

namespace {
// Standard Y16 GUID {36315920-0000-0010-8000-00AA00389B71}
const GUID kMfVideoFormatY16 = {
    0x36315920, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}
};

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

ThermalFrameCapture::ThermalFrameCapture() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HRESULT hr = MFStartup(MF_VERSION);
    mf_started_ = SUCCEEDED(hr);
}

ThermalFrameCapture::~ThermalFrameCapture() {
    Close();
    if (mf_started_) {
        MFShutdown();
    }
}

std::vector<CameraDeviceInfo> ThermalFrameCapture::EnumerateDevices() {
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

bool ThermalFrameCapture::Open(const std::string& symbolic_link) {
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
        last_error_ = "Failed opening thermal USB camera.";
        return false;
    }

    IMFSourceReader* reader = nullptr;
    hr = MFCreateSourceReaderFromMediaSource(source, nullptr, &reader);
    source->Release();
    if (FAILED(hr) || !reader) {
        last_error_ = "Failed creating thermal MFSourceReader.";
        return false;
    }

    // Prefer Y16 raw radiometric stream; fall back to RGB32 pseudo-color stream if camera lacks Y16
    IMFMediaType* y16_type = nullptr;
    MFCreateMediaType(&y16_type);
    y16_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    y16_type->SetGUID(MF_MT_SUBTYPE, kMfVideoFormatY16);
    hr = reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, y16_type);
    y16_type->Release();

    if (SUCCEEDED(hr)) {
        is_y16_ = true;
    } else {
        reader->Release();
        // Reopen with video processing enabled for RGB32 fallback
        IMFAttributes* r_attrs = nullptr;
        MFCreateAttributes(&r_attrs, 1);
        r_attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
        IMFAttributes* s_attrs2 = nullptr;
        MFCreateAttributes(&s_attrs2, 2);
        s_attrs2->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
        s_attrs2->SetString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, wlink.c_str());
        IMFMediaSource* source2 = nullptr;
        if (FAILED(MFCreateDeviceSource(s_attrs2, &source2))) {
            s_attrs2->Release();
            r_attrs->Release();
            last_error_ = "Thermal camera reopen failed.";
            return false;
        }
        s_attrs2->Release();
        hr = MFCreateSourceReaderFromMediaSource(source2, r_attrs, &reader);
        r_attrs->Release();
        source2->Release();
        if (FAILED(hr) || !reader) {
            last_error_ = "Thermal RGB32 fallback failed.";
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
            last_error_ = "Unsupported thermal camera format (neither Y16 nor RGB32).";
            return false;
        }
        is_y16_ = false;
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
    last_error_.clear();
    return width_ > 0 && height_ > 0;
}

void ThermalFrameCapture::Close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (reader_) {
        reader_->Release();
        reader_ = nullptr;
    }
    width_ = 0;
    height_ = 0;
    is_y16_ = false;
}

bool ThermalFrameCapture::IsOpen() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return reader_ != nullptr;
}

void ThermalFrameCapture::SetRadiometricCalibration(RadiometricMode mode, double emissivity, double ambient_c) {
    std::lock_guard<std::mutex> lock(mutex_);
    mode_ = mode;
    emissivity_ = std::clamp(emissivity, 0.1, 1.0);
    ambient_c_ = ambient_c;
}

void ThermalFrameCapture::ColorizeIronbow(float t, uint8_t& r, uint8_t& g, uint8_t& b) noexcept {
    t = std::clamp(t, 0.0f, 1.0f);
    // Smooth 5-stop Ironbow palette: black-blue -> purple -> red-orange -> yellow -> white
    const float rf = std::clamp(3.0f * t - 0.5f, 0.0f, 1.0f);
    const float gf = std::clamp(2.6f * t - 1.15f, 0.0f, 1.0f);
    const float bf = (t < 0.35f) ? (t / 0.35f) * 0.75f :
                     (t < 0.75f) ? (1.0f - (t - 0.35f) / 0.40f) * 0.75f :
                                   ((t - 0.75f) / 0.25f);
    r = static_cast<uint8_t>(std::clamp(rf * 255.0f, 0.0f, 255.0f));
    g = static_cast<uint8_t>(std::clamp(gf * 255.0f, 0.0f, 255.0f));
    b = static_cast<uint8_t>(std::clamp(bf * 255.0f, 0.0f, 255.0f));
}

bool ThermalFrameCapture::GrabLatestThermalFrame(ThermalMatrixFrame& out_frame) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!reader_ || width_ <= 0 || height_ <= 0) {
        return false;
    }

    DWORD stream_idx = 0, flags = 0;
    LONGLONG ts = 0;
    IMFSample* sample = nullptr;
    if (FAILED(reader_->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM),
                                   0, &stream_idx, &flags, &ts, &sample)) || !sample) {
        return false;
    }

    IMFMediaBuffer* buf = nullptr;
    if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buf)) && buf) {
        BYTE* ptr = nullptr;
        DWORD max_len = 0, cur_len = 0;
        if (SUCCEEDED(buf->Lock(&ptr, &max_len, &cur_len))) {
            const size_t n_px = static_cast<size_t>(width_) * static_cast<size_t>(height_);
            out_frame.width = width_;
            out_frame.height = height_;
            out_frame.timestamp_us = static_cast<uint64_t>(
                std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::steady_clock::now().time_since_epoch()).count());
            out_frame.celsius_grid.resize(n_px);
            out_frame.colorized_rgba.resize(n_px * 4);

            double min_c = 1e9;
            double max_c = -1e9;
            int hx = 0, hy = 0;

            if (is_y16_ && cur_len >= n_px * 2) {
                const auto* raw16 = reinterpret_cast<const uint16_t*>(ptr);
                for (size_t i = 0; i < n_px; ++i) {
                    const uint16_t raw = raw16[i];
                    double temp_k = (mode_ == RadiometricMode::CentiKelvinY16)
                                        ? (raw / 100.0)
                                        : (raw / 10.0);
                    double raw_c = temp_k - 273.15;
                    // Emissivity compensation relative to ambient
                    double comp_c = ambient_c_ + (raw_c - ambient_c_) / emissivity_;
                    out_frame.celsius_grid[i] = static_cast<float>(comp_c);
                    if (comp_c < min_c) min_c = comp_c;
                    if (comp_c > max_c) {
                        max_c = comp_c;
                        hx = static_cast<int>(i % static_cast<size_t>(width_));
                        hy = static_cast<int>(i / static_cast<size_t>(width_));
                    }
                }
                const float span = static_cast<float>(std::max(1.0, max_c - min_c));
                for (size_t i = 0; i < n_px; ++i) {
                    const float norm = (out_frame.celsius_grid[i] - static_cast<float>(min_c)) / span;
                    uint8_t r = 0, g = 0, b = 0;
                    ColorizeIronbow(norm, r, g, b);
                    out_frame.colorized_rgba[i * 4 + 0] = r;
                    out_frame.colorized_rgba[i * 4 + 1] = g;
                    out_frame.colorized_rgba[i * 4 + 2] = b;
                    out_frame.colorized_rgba[i * 4 + 3] = 255;
                }
            } else if (!is_y16_ && cur_len >= n_px * 4) {
                // Non-radiometric UVC thermal stream: preserve camera image & mark relative scale
                min_c = ambient_c_;
                max_c = ambient_c_;
                for (size_t i = 0; i < n_px; ++i) {
                    const uint8_t b = ptr[i * 4 + 0];
                    const uint8_t g = ptr[i * 4 + 1];
                    const uint8_t r = ptr[i * 4 + 2];
                    out_frame.colorized_rgba[i * 4 + 0] = r;
                    out_frame.colorized_rgba[i * 4 + 1] = g;
                    out_frame.colorized_rgba[i * 4 + 2] = b;
                    out_frame.colorized_rgba[i * 4 + 3] = 255;
                    out_frame.celsius_grid[i] = static_cast<float>(ambient_c_);
                }
            }

            out_frame.min_temp_c = (min_c < 1e8) ? min_c : 0.0;
            out_frame.max_temp_c = (max_c > -1e8) ? max_c : 0.0;
            out_frame.hotspot_x = hx;
            out_frame.hotspot_y = hy;
            buf->Unlock();
        }
        buf->Release();
    }
    sample->Release();
    return !out_frame.colorized_rgba.empty();
}

std::string ThermalFrameCapture::LastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_error_;
}

} // namespace mahdi::hal::cameras
