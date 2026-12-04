#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string_view>

#include "share_code.h"

// The crosshair a 1.6 Competitive match server sends for the player's account, in the
// text forms its launcher saves: ten numbers of the first form, or "cs2" and twenty-four
// of the share code's fields.
namespace crosshair
{
    inline constexpr char kServerProfileMessage[] = "16CXOwn";

    // The same forms for the player being watched, after a target byte and a scoped byte.
    inline constexpr char kSpectatedProfileMessage[] = "16CXHair";

    inline constexpr int kServerProfileLegacyFields = 10;
    inline constexpr int kServerProfileCs2Fields = 24;

    // The first form counts half pixels of a screen this tall.
    inline constexpr int kServerProfileLegacyTall = 768;

    inline bool ParseServerProfile(std::string_view text, ShareCodeCrosshair& out)
    {
        const bool cs2 = text.substr(0, 4) == "cs2 ";
        const int count = cs2 ? kServerProfileCs2Fields : kServerProfileLegacyFields;

        if (cs2)
        {
            text.remove_prefix(4);
        }

        int fields[kServerProfileCs2Fields]{};
        size_t pos = 0;

        for (int field = 0; field < count; field++)
        {
            if (field > 0)
            {
                if (pos >= text.size() || text[pos] != ' ')
                    return false;

                pos++;
            }

            const bool negative = pos < text.size() && text[pos] == '-';

            if (negative)
            {
                pos++;
            }

            int digits = 0;
            int value = 0;

            for (; pos < text.size() && text[pos] >= '0' && text[pos] <= '9'; pos++, digits++)
            {
                if (digits == 5)
                    return false;

                value = value * 10 + (text[pos] - '0');
            }

            if (digits == 0)
                return false;

            fields[field] = negative ? -value : value;
        }

        if (pos != text.size())
            return false;

        ShareCodeCrosshair decoded{};
        int screen_tall = kServerProfileLegacyTall;

        decoded.red = std::clamp(fields[0], 0, 255);
        decoded.green = std::clamp(fields[1], 0, 255);
        decoded.blue = std::clamp(fields[2], 0, 255);

        if (cs2)
        {
            decoded.alpha = std::clamp(fields[3], 0, 255);
            decoded.settings.style = fields[8];
            decoded.settings.length = static_cast<float>(fields[9]);
            decoded.settings.gap = static_cast<float>(fields[10]);
            decoded.settings.thickness = static_cast<float>(fields[11]);
            decoded.outline = fields[12] != 0;
            decoded.settings.dot = fields[13] != 0;
            decoded.settings.t_style = fields[14] != 0;
            screen_tall = fields[16];
        }
        else
        {
            decoded.settings.length = static_cast<float>(fields[3] * 2);
            decoded.settings.gap = static_cast<float>(fields[4] * 2);
            decoded.settings.thickness = static_cast<float>(fields[5] * 2);
            decoded.outline = fields[6] != 0;
            decoded.alpha = std::clamp(static_cast<int>(std::lround(static_cast<float>(fields[7]) * 255.0f / 100.0f)), 0, 255);
            decoded.settings.dot = fields[8] != 0;
            decoded.settings.style = fields[9] != 0 ? kCs2StyleDynamicCross : kCs2StyleStaticCross;
        }

        if (decoded.settings.style < 0 || decoded.settings.style >= kCs2StyleCount)
        {
            decoded.settings.style = kCs2StyleStaticCross;
        }

        ShareCodePixelsToUnits(decoded.settings, screen_tall);
        out = decoded;

        return true;
    }
}
