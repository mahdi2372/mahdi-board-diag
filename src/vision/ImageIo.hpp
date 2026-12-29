#pragma once

#include <d3d11.h>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace mahdi::vision {

struct ImageBuffer {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba; // width * height * 4
    std::string sha256_hex;

    bool Valid() const noexcept {
        return width > 0 && height > 0 &&
               rgba.size() == static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
    }
};

class ImageIo {
public:
    static bool LoadImageFile(const std::filesystem::path& path, ImageBuffer& out_img, std::string& out_err);
    static bool SavePngFile(const std::filesystem::path& path, const ImageBuffer& img, std::string& out_err);
    static std::string ComputeSha256Hex(const void* data, size_t len);
    static std::string ComputeFileSha256Hex(const std::filesystem::path& path);

    static ID3D11ShaderResourceView* CreateOrUpdateDx11Texture(
        ID3D11Device* device,
        ID3D11DeviceContext* ctx,
        ID3D11Texture2D** io_tex,
        ID3D11ShaderResourceView** io_srv,
        int width,
        int height,
        const uint8_t* rgba_pixels);
};

} // namespace mahdi::vision
