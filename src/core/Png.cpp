#include "core/Png.h"

#include <fstream>
#include <stdexcept>
#include <string>

#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

namespace morphogen {

std::vector<std::uint8_t> encodePng(const ImageRgb8& image)
{
    const std::size_t expected =
        3 * static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height);
    if (image.width < 1 || image.height < 1 || image.pixels.size() != expected) {
        throw std::invalid_argument(
            "encodePng needs a non-empty image with width * height * 3 bytes, got " +
            std::to_string(image.width) + " x " + std::to_string(image.height) + " with " +
            std::to_string(image.pixels.size()) + " bytes");
    }
    std::vector<std::uint8_t> bytes;
    const auto append = [](void* context, void* data, int size) {
        auto* out = static_cast<std::vector<std::uint8_t>*>(context);
        const auto* begin = static_cast<const std::uint8_t*>(data);
        out->insert(out->end(), begin, begin + size);
    };
    const int ok = stbi_write_png_to_func(append, &bytes, image.width, image.height, 3,
                                          image.pixels.data(), image.width * 3);
    if (ok == 0) {
        throw std::runtime_error("stbi_write_png_to_func failed");
    }
    return bytes;
}

bool writeFile(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return false;
    }
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    file.close();
    return !file.fail();
}

}
