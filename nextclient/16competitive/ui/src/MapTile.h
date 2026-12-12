#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <vgui_controls/Panel.h>

#include <competitive16/catalog.h>

namespace competitive16
{
    class CompetitiveClient;

    // One map of a mode's pool: its picture with the name over it and a check mark. A click
    // selects or deselects the map.
    class MapTile : public vgui2::Panel
    {
        DECLARE_CLASS_SIMPLE(MapTile, vgui2::Panel);

        CompetitiveClient& client_;
        QueueMap map_;
        std::wstring name_;
        std::wstring id_;
        bool selected_ = true;
        bool selectable_ = true;
        vgui2::HFont font_{};

        // The picture cropped and scaled to the tile's size; empty until it has arrived.
        std::vector<uint8_t> pixels_;
        int pixels_wide_{};
        int pixels_tall_{};
        int texture_id_ = -1;

    public:
        MapTile(vgui2::Panel* parent, const char* name, CompetitiveClient& client, const QueueMap& map);
        ~MapTile() override;

        const std::string& map_id() const;
        bool for_review() const;
        bool is_selected() const;

        // A card that is not selectable only shows the map.
        void set_selectable(bool selectable);

        void ApplySchemeSettings(vgui2::IScheme* scheme) override;
        void Paint() override;
        void OnMousePressed(vgui2::MouseCode code) override;

    private:
        void FitPicture(int wide, int tall);
        void DrawCentered(const std::wstring& text, int wide, int y, int alpha);
    };
} // namespace competitive16
