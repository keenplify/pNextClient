#pragma once

#include <string>
#include <vector>

#include "CompetitiveClient.h"
#include "TabPage.h"

namespace vgui2
{
    class Button;
    class ComboBox;
    class Label;
} // namespace vgui2

namespace competitive16
{
    class MapTile;

    // The tab of one game mode: its map pool, the region picker and the search button.
    class ModePage : public TabPage
    {
        DECLARE_CLASS_SIMPLE(ModePage, TabPage);

        CompetitiveClient& client_;
        size_t mode_index_{};

        // What the controls currently show, to rebuild them only on a change.
        int shown_catalog_ = -1;
        int shown_regions_ = -1;
        int shown_selected_ = -1;
        std::wstring shown_status_;

        vgui2::Label* pool_label_{};
        vgui2::Label* selected_label_{};
        vgui2::Label* regular_label_{};
        vgui2::Label* review_label_{};
        vgui2::Label* region_label_{};
        vgui2::ComboBox* region_{};
        vgui2::Label* status_{};
        vgui2::Button* find_{};
        vgui2::Button* accept_{};
        vgui2::Button* decline_{};
        // The regular maps first, then the ones for review.
        std::vector<MapTile*> tiles_;
        int review_count_{};

    public:
        ModePage(vgui2::Panel* parent, CompetitiveClient& client);

        // The page shows client.modes()[index].
        void SetMode(size_t index);

        void PerformLayout() override;
        void OnCommand(const char* command) override;
        void OnTick() override;

    private:
        void RebuildTiles();
        void RebuildRegions();
        void ToggleSearch();
        void UpdateView();
    };
} // namespace competitive16
