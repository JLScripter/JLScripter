#include "std/ui/ui_bitmap.hpp"
#include "diagnostics/runtime_error.hpp"
#include <cstdint>
#include <memory>

#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_WINDOWS_UTF8
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

UIBitmap::UIBitmap(const std::string &path)
{
    int channels = 0;
    if (!stbi_info(path.c_str(), &width_, &height_, &channels) || width_ <= 0 || height_ <= 0 ||
        static_cast<std::uint64_t>(width_) * height_ > 100000000ULL)
        throw JLRuntimeError(JLErrorCode::UI_RENDERER, "Imagem local invalida ou dimensoes excessivas.", "ui.img");
    std::unique_ptr<unsigned char, decltype(&stbi_image_free)> data(
        stbi_load(path.c_str(), &width_, &height_, &channels, 4), &stbi_image_free);
    if (!data)
        throw JLRuntimeError(JLErrorCode::UI_RENDERER, "Nao foi possivel decodificar a imagem local.", "ui.img");
    pixels_.assign(data.get(), data.get() + static_cast<std::size_t>(width_) * height_ * 4);
}
