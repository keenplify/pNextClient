#include "MapTile.h"

#include <algorithm>

#include <vgui/IScheme.h>
#include <vgui/ISurfaceNext.h>
#include <vgui/MouseCode.h>
#include <vgui_controls/Controls.h>

#include "CompetitiveClient.h"

namespace competitive16
{
    namespace
    {
        constexpr int kCheckSize = 16;
        constexpr int kCheckMargin = 6;
        constexpr int kCheckInset = 4;
        constexpr int kCaptionPadding = 6;
        constexpr int kDeselectedAlpha = 90;

        // The scrim under the caption, stepped from clear to dark.
        constexpr int kScrimSteps = 8;
        constexpr int kScrimAlpha = 200;
    } // namespace

    MapTile::MapTile(vgui2::Panel* parent, const char* name, const CompetitiveClient& client, const QueueMap& map) :
        BaseClass(parent, name),
        client_(client),
        map_(map),
        name_(map.name.begin(), map.name.end()),
        id_(map.id.begin(), map.id.end())
    {
        // The catalog's names are ASCII by the decoder's rule; the launcher shows them in capitals.
        std::transform(name_.begin(), name_.end(), name_.begin(),
            [](wchar_t c) { return c >= L'a' && c <= L'z' ? (wchar_t)(c - L'a' + L'A') : c; });

        SetPaintBackgroundEnabled(false);
        SetMouseInputEnabled(true);
    }

    MapTile::~MapTile()
    {
        if (texture_id_ != -1)
        {
            vgui2::surface()->DeleteTextureByID(texture_id_);
        }
    }

    const std::string& MapTile::map_id() const
    {
        return map_.id;
    }

    bool MapTile::is_selected() const
    {
        return selected_;
    }

    void MapTile::ApplySchemeSettings(vgui2::IScheme* scheme)
    {
        BaseClass::ApplySchemeSettings(scheme);

        font_ = scheme->GetFont("Default", IsProportional());
    }

    void MapTile::Paint()
    {
        vgui2::ISurfaceNext* surface = vgui2::surface();
        int wide, tall;

        GetSize(wide, tall);

        if (wide <= 0 || tall <= 0)
        {
            return;
        }

        surface->DrawSetColor(24, 30, 22, 255);
        surface->DrawFilledRect(0, 0, wide, tall);

        if (pixels_wide_ != wide || pixels_tall_ != tall)
        {
            FitPicture(wide, tall);
        }

        if (!pixels_.empty())
        {
            if (texture_id_ == -1)
            {
                texture_id_ = surface->CreateNewTextureID(true);
            }

            // Uploading before each draw restores the surface state RGBA drawing needs.
            surface->DrawSetColor(255, 255, 255, selected_ ? 255 : kDeselectedAlpha);
            surface->DrawSetTextureRGBA(texture_id_, pixels_.data(), pixels_wide_, pixels_tall_, 1, false);
            surface->DrawTexturedRect(0, 0, wide, tall);
        }

        int line = font_ != 0 ? surface->GetFontTall(font_) : 0;
        int caption = 2 * line + 3 * kCaptionPadding;
        int scrim = std::min(2 * caption, tall);

        for (int step = 0; step < kScrimSteps; step++)
        {
            int top = tall - scrim + scrim * step / kScrimSteps;
            int bottom = tall - scrim + scrim * (step + 1) / kScrimSteps;

            surface->DrawSetColor(0, 0, 0, kScrimAlpha * (step + 1) / kScrimSteps);
            surface->DrawFilledRect(0, top, wide, bottom);
        }

        int alpha = selected_ ? 255 : 140;

        DrawCentered(name_, wide, tall - caption + kCaptionPadding, alpha);
        DrawCentered(id_, wide, tall - caption + 2 * kCaptionPadding + line, alpha * 2 / 3);

        int check_x = wide - kCheckMargin - kCheckSize;

        surface->DrawSetColor(0, 0, 0, 170);
        surface->DrawFilledRect(check_x, kCheckMargin, check_x + kCheckSize, kCheckMargin + kCheckSize);
        surface->DrawSetColor(220, 220, 200, 255);
        surface->DrawOutlinedRect(check_x, kCheckMargin, check_x + kCheckSize, kCheckMargin + kCheckSize);

        if (selected_)
        {
            surface->DrawSetColor(232, 200, 80, 255);
            surface->DrawFilledRect(check_x + kCheckInset, kCheckMargin + kCheckInset,
                check_x + kCheckSize - kCheckInset, kCheckMargin + kCheckSize - kCheckInset);
        }

        surface->DrawSetColor(0, 0, 0, 255);
        surface->DrawOutlinedRect(0, 0, wide, tall);
    }

    void MapTile::OnMousePressed(vgui2::MouseCode code)
    {
        if (code == vgui2::MOUSE_LEFT && IsEnabled())
        {
            selected_ = !selected_;
            Repaint();
        }
        else
        {
            BaseClass::OnMousePressed(code);
        }
    }

    // Fills the tile with the picture's centre, like the launcher's map cards.
    void MapTile::FitPicture(int wide, int tall)
    {
        const Image* image = map_.preview_path.empty() ? nullptr : client_.FindImage(map_.preview_path);

        if (image == nullptr)
        {
            return;
        }

        // The larger of the two ratios covers the tile; 16.16 fixed point.
        int64_t step = std::min(((int64_t)image->width << 16) / wide, ((int64_t)image->height << 16) / tall);
        int64_t left = (((int64_t)image->width << 16) - step * wide) / 2;
        int64_t top = (((int64_t)image->height << 16) - step * tall) / 2;

        pixels_.resize((size_t)wide * tall * 4);

        for (int y = 0; y < tall; y++)
        {
            int source_y = std::clamp((int)((top + step * y) >> 16), 0, image->height - 1);
            const uint8_t* source_row = image->rgba.data() + (size_t)source_y * image->width * 4;
            uint8_t* row = pixels_.data() + (size_t)y * wide * 4;

            for (int x = 0; x < wide; x++)
            {
                int source_x = std::clamp((int)((left + step * x) >> 16), 0, image->width - 1);

                std::copy_n(source_row + (size_t)source_x * 4, 4, row + (size_t)x * 4);
            }
        }

        pixels_wide_ = wide;
        pixels_tall_ = tall;
    }

    void MapTile::DrawCentered(const std::wstring& text, int wide, int y, int alpha)
    {
        if (font_ == 0 || text.empty())
        {
            return;
        }

        vgui2::ISurfaceNext* surface = vgui2::surface();
        int text_wide, text_tall;

        surface->GetTextSize(font_, text.c_str(), text_wide, text_tall);
        surface->DrawSetTextFont(font_);
        surface->DrawSetTextColor(255, 255, 255, alpha);
        surface->DrawSetTextPos(std::max((wide - text_wide) / 2, 2), y);
        surface->DrawPrintText(text.c_str(), (int)text.size());
    }
} // namespace competitive16
