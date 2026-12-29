#include "vision/ImageIo.hpp"

#include <Windows.h>
#include <bcrypt.h>
#include <wincodec.h>
#include <cstdio>
#include <fstream>

namespace mahdi::vision {

namespace {
struct CoInitGuard {
    bool need_uninit = false;
    CoInitGuard() {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        need_uninit = SUCCEEDED(hr);
    }
    ~CoInitGuard() {
        if (need_uninit) CoUninitialize();
    }
};
} // namespace

std::string ImageIo::ComputeSha256Hex(const void* data, size_t len) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0))) {
        return {};
    }
    DWORD hash_len = 0, cb_data = 0;
    BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hash_len), sizeof(hash_len), &cb_data, 0);
    std::vector<uint8_t> digest(hash_len, 0);

    std::string hex;
    if (BCRYPT_SUCCESS(BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0))) {
        BCryptHashData(hHash, reinterpret_cast<PUCHAR>(const_cast<void*>(data)), static_cast<ULONG>(len), 0);
        if (BCRYPT_SUCCESS(BCryptFinishHash(hHash, digest.data(), hash_len, 0))) {
            hex.reserve(hash_len * 2);
            for (uint8_t b : digest) {
                char buf[3]{};
                snprintf(buf, sizeof(buf), "%02x", b);
                hex.append(buf);
            }
        }
        BCryptDestroyHash(hHash);
    }
    BCryptCloseAlgorithmProvider(hAlg, 0);
    return hex;
}

std::string ImageIo::ComputeFileSha256Hex(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return {};
    const auto sz = in.tellg();
    if (sz <= 0) return ComputeSha256Hex("", 0);
    in.seekg(0);
    std::vector<uint8_t> bytes(static_cast<size_t>(sz));
    in.read(reinterpret_cast<char*>(bytes.data()), sz);
    return ComputeSha256Hex(bytes.data(), bytes.size());
}

bool ImageIo::LoadImageFile(const std::filesystem::path& path, ImageBuffer& out_img, std::string& out_err) {
    CoInitGuard com;
    IWICImagingFactory* factory = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&factory));
    if (FAILED(hr) || !factory) {
        out_err = "Failed creating WICImagingFactory.";
        return false;
    }

    IWICBitmapDecoder* decoder = nullptr;
    hr = factory->CreateDecoderFromFilename(path.wstring().c_str(), nullptr, GENERIC_READ,
                                            WICDecodeMetadataCacheOnDemand, &decoder);
    if (FAILED(hr) || !decoder) {
        factory->Release();
        out_err = "Failed opening image file via WIC.";
        return false;
    }

    IWICBitmapFrameDecode* frame = nullptr;
    hr = decoder->GetFrame(0, &frame);
    if (FAILED(hr) || !frame) {
        decoder->Release();
        factory->Release();
        out_err = "Failed decoding image frame.";
        return false;
    }

    UINT w = 0, h = 0;
    frame->GetSize(&w, &h);

    IWICFormatConverter* converter = nullptr;
    hr = factory->CreateFormatConverter(&converter);
    if (SUCCEEDED(hr) && converter) {
        hr = converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA,
                                   WICBitmapDitherTypeNone, nullptr, 0.0,
                                   WICBitmapPaletteTypeCustom);
    }

    bool ok = false;
    if (SUCCEEDED(hr) && w > 0 && h > 0) {
        const UINT stride = w * 4;
        out_img.width = static_cast<int>(w);
        out_img.height = static_cast<int>(h);
        out_img.rgba.resize(static_cast<size_t>(stride) * static_cast<size_t>(h));
        hr = converter->CopyPixels(nullptr, stride, static_cast<UINT>(out_img.rgba.size()), out_img.rgba.data());
        if (SUCCEEDED(hr)) {
            out_img.sha256_hex = ComputeFileSha256Hex(path);
            ok = true;
        }
    }

    if (!ok) out_err = "WIC pixel format conversion failed.";
    if (converter) converter->Release();
    frame->Release();
    decoder->Release();
    factory->Release();
    return ok;
}

bool ImageIo::SavePngFile(const std::filesystem::path& path, const ImageBuffer& img, std::string& out_err) {
    if (!img.Valid()) {
        out_err = "Invalid image buffer.";
        return false;
    }
    CoInitGuard com;
    IWICImagingFactory* factory = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&factory));
    if (FAILED(hr) || !factory) {
        out_err = "WICImagingFactory init failed.";
        return false;
    }

    IWICStream* stream = nullptr;
    hr = factory->CreateStream(&stream);
    if (SUCCEEDED(hr)) {
        hr = stream->InitializeFromFilename(path.wstring().c_str(), GENERIC_WRITE);
    }

    IWICBitmapEncoder* encoder = nullptr;
    if (SUCCEEDED(hr)) {
        hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    }
    if (SUCCEEDED(hr)) {
        hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
    }

    IWICBitmapFrameEncode* frame = nullptr;
    if (SUCCEEDED(hr)) {
        hr = encoder->CreateNewFrame(&frame, nullptr);
    }
    if (SUCCEEDED(hr)) {
        hr = frame->Initialize(nullptr);
    }
    if (SUCCEEDED(hr)) {
        hr = frame->SetSize(static_cast<UINT>(img.width), static_cast<UINT>(img.height));
    }
    if (SUCCEEDED(hr)) {
        WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppRGBA;
        hr = frame->SetPixelFormat(&fmt);
    }
    if (SUCCEEDED(hr)) {
        // Note: WIC PNG encoder expects BGRA or RGBA depending on codec; copy swizzled BGRA if RGBA not supported
        const UINT stride = static_cast<UINT>(img.width) * 4;
        hr = frame->WritePixels(static_cast<UINT>(img.height), stride,
                                static_cast<UINT>(img.rgba.size()),
                                const_cast<BYTE*>(img.rgba.data()));
    }
    if (SUCCEEDED(hr)) hr = frame->Commit();
    if (SUCCEEDED(hr)) hr = encoder->Commit();

    if (frame) frame->Release();
    if (encoder) encoder->Release();
    if (stream) stream->Release();
    factory->Release();

    if (FAILED(hr)) {
        out_err = "WIC PNG encoding failed.";
        return false;
    }
    return true;
}

ID3D11ShaderResourceView* ImageIo::CreateOrUpdateDx11Texture(
    ID3D11Device* device,
    ID3D11DeviceContext* ctx,
    ID3D11Texture2D** io_tex,
    ID3D11ShaderResourceView** io_srv,
    int width,
    int height,
    const uint8_t* rgba_pixels) {

    if (!device || !ctx || width <= 0 || height <= 0 || !rgba_pixels) {
        return nullptr;
    }

    bool need_recreate = (*io_tex == nullptr || *io_srv == nullptr);
    if (!need_recreate) {
        D3D11_TEXTURE2D_DESC desc{};
        (*io_tex)->GetDesc(&desc);
        if (static_cast<int>(desc.Width) != width || static_cast<int>(desc.Height) != height) {
            need_recreate = true;
        }
    }

    if (need_recreate) {
        if (*io_srv) { (*io_srv)->Release(); *io_srv = nullptr; }
        if (*io_tex) { (*io_tex)->Release(); *io_tex = nullptr; }

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = static_cast<UINT>(width);
        desc.Height = static_cast<UINT>(height);
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA init_data{};
        init_data.pSysMem = rgba_pixels;
        init_data.SysMemPitch = static_cast<UINT>(width * 4);

        if (FAILED(device->CreateTexture2D(&desc, &init_data, io_tex))) {
            return nullptr;
        }

        D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc{};
        srv_desc.Format = desc.Format;
        srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srv_desc.Texture2D.MipLevels = 1;
        if (FAILED(device->CreateShaderResourceView(*io_tex, &srv_desc, io_srv))) {
            (*io_tex)->Release();
            *io_tex = nullptr;
            return nullptr;
        }
    } else {
        ctx->UpdateSubresource(*io_tex, 0, nullptr, rgba_pixels, static_cast<UINT>(width * 4), 0);
    }
    return *io_srv;
}

} // namespace mahdi::vision
