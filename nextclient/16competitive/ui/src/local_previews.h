#pragma once

#include <string>

#include <competitive16/image.h>

namespace competitive16
{
    // The picture this module carries for a stock map (ui/previews). False when it has none.
    bool LoadLocalPreview(const std::string& map_id, int max_side, Image& out);
} // namespace competitive16
