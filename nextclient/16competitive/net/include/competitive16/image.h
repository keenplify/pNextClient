#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace competitive16
{
    struct Image
    {
        int width{};
        int height{};

        // width * height pixels of four bytes, red first; empty for no picture.
        std::vector<uint8_t> rgba;
    };

    // Decodes a PNG, JPEG or WebP file with the system's decoders and scales it down to fit
    // max_side pixels a side. False, and an empty picture, when it cannot be decoded. Callable
    // from any thread.
    bool DecodeImage(std::string_view file, int max_side, Image& out);
} // namespace competitive16
