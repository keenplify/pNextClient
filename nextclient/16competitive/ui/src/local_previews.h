#pragma once

#include <string>

#include <competitive16/image.h>

namespace competitive16
{
    // The picture this module carries for a stock map (ui/previews). False when it has none.
    bool LoadLocalPreview(const std::string& map_id, int max_side, Image& out);

    // The rank pictures as one sheet: 8 a row from level 1, each 32 pixels a side, drawn from the
    // launcher's own rank artwork.
    bool LoadRankSheet(int max_side, Image& out);
} // namespace competitive16
