#include "ModePage.h"

#include <algorithm>
#include <string_view>

#include <vgui/IVGui.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/ComboBox.h>
#include <vgui_controls/Controls.h>
#include <vgui_controls/Label.h>

#include "MapTile.h"
#include "strings.h"

namespace competitive16
{
    namespace
    {
        constexpr int kTickIntervalMs = 100;

        constexpr int kMargin = 12;
        constexpr int kRowHeight = 24;
        constexpr int kRowGap = 8;
        constexpr int kLabelWidth = 220;
        constexpr int kButtonWidth = 110;
        constexpr int kRegionLabelWidth = 150;
        constexpr int kRegionWidth = 170;
        constexpr int kRegionRows = 8;
        constexpr int kFindButtonWidth = 180;
        constexpr int kFindButtonHeight = 34;
        constexpr int kTileGap = 6;
        constexpr int kMinTileWidth = 84;
        constexpr int kMaxTileWidth = 220;

        constexpr char kRegionNameTokenPrefix[] = "Competitive16_Region_";

        std::wstring RegionName(const std::string& region)
        {
            std::string token = kRegionNameTokenPrefix + region;

            return HasText(token.c_str()) ? std::wstring(Text(token.c_str()))
                                          : std::wstring(region.begin(), region.end());
        }
    } // namespace

    ModePage::ModePage(vgui2::Panel* parent, CompetitiveClient& client) :
        TabPage(parent, "CompetitiveModePage"),
        client_(client)
    {
        pool_label_ = new vgui2::Label(this, "MapPool", "#Competitive16_MapPool");
        selected_label_ = new vgui2::Label(this, "Selected", "");
        region_label_ = new vgui2::Label(this, "RegionLabel", "#Competitive16_Region");
        region_ = new vgui2::ComboBox(this, "Region", kRegionRows, false);
        status_ = new vgui2::Label(this, "Status", "");
        find_ = new vgui2::Button(this, "FindGame", "#Competitive16_FindGame", this, "FindGame");
        accept_ = new vgui2::Button(this, "Accept", "#Competitive16_Accept", this, "Accept");
        decline_ = new vgui2::Button(this, "Decline", "#Competitive16_Decline", this, "Decline");

        selected_label_->SetContentAlignment(vgui2::Label::a_east);
        region_label_->SetContentAlignment(vgui2::Label::a_east);
        find_->SetContentAlignment(vgui2::Label::a_center);
        accept_->SetContentAlignment(vgui2::Label::a_center);

        vgui2::ivgui()->AddTickSignal(GetVPanel(), kTickIntervalMs);
    }

    void ModePage::SetMode(size_t index)
    {
        mode_index_ = index;
        shown_catalog_ = -1;
    }

    void ModePage::PerformLayout()
    {
        BaseClass::PerformLayout();

        int wide, tall;
        GetSize(wide, tall);

        int right = wide - kMargin;
        int y = kMargin;

        // Like the launcher: the pool's heading on the left, the region picker on the right.
        pool_label_->SetBounds(kMargin, y, kLabelWidth, kRowHeight);
        region_->SetBounds(right - kRegionWidth, y, kRegionWidth, kRowHeight);
        region_label_->SetBounds(right - kRegionWidth - kRowGap - kRegionLabelWidth, y, kRegionLabelWidth,
            kRowHeight);
        y += kRowHeight + kRowGap;

        int bottom = tall - kMargin - kFindButtonHeight;
        int button_y = bottom + (kFindButtonHeight - kRowHeight) / 2;
        int grid_wide = std::max(right - kMargin, 1);
        int grid_tall = std::max(bottom - kRowGap - y, 1);
        int count = (int)tiles_.size();

        if (count > 0)
        {
            // One row of tall cards when they fit, more rows when the pool is large.
            int columns = std::clamp((grid_wide + kTileGap) / (kMinTileWidth + kTileGap), 1, count);
            int rows = (count + columns - 1) / columns;
            int tile_wide = std::min((grid_wide - (columns - 1) * kTileGap) / columns, kMaxTileWidth);
            int tile_tall = (grid_tall - (rows - 1) * kTileGap) / rows;

            for (int i = 0; i < count; i++)
            {
                tiles_[i]->SetBounds(kMargin + (i % columns) * (tile_wide + kTileGap),
                    y + (i / columns) * (tile_tall + kTileGap), tile_wide, std::max(tile_tall, 1));
            }
        }

        int status_wide = std::max(grid_wide - kFindButtonWidth - kButtonWidth - kLabelWidth - 3 * kRowGap, 0);

        status_->SetBounds(kMargin, button_y, status_wide, kRowHeight);
        selected_label_->SetBounds(right - kFindButtonWidth - kRowGap - kLabelWidth, button_y, kLabelWidth,
            kRowHeight);
        find_->SetBounds(right - kFindButtonWidth, bottom, kFindButtonWidth, kFindButtonHeight);
        accept_->SetBounds(right - kFindButtonWidth, bottom, kFindButtonWidth, kFindButtonHeight);
        decline_->SetBounds(right - kFindButtonWidth - kRowGap - kButtonWidth, button_y, kButtonWidth, kRowHeight);
    }

    void ModePage::OnCommand(const char* command)
    {
        std::string_view name = command;

        if (name == "FindGame")
        {
            ToggleSearch();
        }
        else if (name == "Accept")
        {
            client_.RespondReady(true);
        }
        else if (name == "Decline")
        {
            client_.RespondReady(false);
        }
        else
        {
            BaseClass::OnCommand(command);
        }
    }

    void ModePage::OnTick()
    {
        if (shown_catalog_ != client_.catalog_revision())
        {
            RebuildTiles();
        }

        if (shown_regions_ != client_.regions_revision())
        {
            RebuildRegions();
        }

        // The region is one choice shared by every mode's tab.
        int row = region_->GetActiveItem();

        if (IsVisible() && row >= 0 && (size_t)row != client_.region_row())
        {
            client_.set_region_row((size_t)row);
        }
        else if (!IsVisible() && (size_t)row != client_.region_row())
        {
            region_->SilentActivateItemByRow((int)client_.region_row());
        }

        UpdateView();
    }

    void ModePage::RebuildTiles()
    {
        for (MapTile* tile : tiles_)
        {
            tile->MarkForDeletion();
        }

        tiles_.clear();
        shown_catalog_ = client_.catalog_revision();
        shown_selected_ = -1;

        if (mode_index_ < client_.modes().size())
        {
            const std::vector<QueueMap>& maps = client_.modes()[mode_index_].maps;

            for (size_t i = 0; i < maps.size(); i++)
            {
                std::string name = "Map" + std::to_string(i);

                // Like the launcher, a mode starts with its whole pool selected.
                tiles_.push_back(new MapTile(this, name.c_str(), client_, maps[i]));
            }
        }

        InvalidateLayout();
    }

    void ModePage::RebuildRegions()
    {
        shown_regions_ = client_.regions_revision();

        region_->RemoveAll();
        region_->AddItem(Text("Competitive16_RegionAutomatic"), nullptr);

        for (const std::string& region : client_.regions())
        {
            region_->AddItem(RegionName(region).c_str(), nullptr);
        }

        region_->SilentActivateItemByRow((int)client_.region_row());
    }

    void ModePage::ToggleSearch()
    {
        if (client_.phase() == QueuePhase::Queued)
        {
            client_.CancelSearch();

            return;
        }

        std::vector<std::string> map_ids;

        for (MapTile* tile : tiles_)
        {
            if (tile->is_selected())
            {
                map_ids.push_back(tile->map_id());
            }
        }

        client_.FindGame(mode_index_, std::move(map_ids));
    }

    void ModePage::UpdateView()
    {
        QueuePhase phase = client_.phase();
        bool idle = phase == QueuePhase::Idle;
        bool searching_here = phase == QueuePhase::Queued && client_.queued_mode() == (int)mode_index_;
        bool ready_check = phase == QueuePhase::ReadyCheck && !client_.has_accepted();
        bool choosing = idle || phase == QueuePhase::Queued;

        find_->SetVisible(choosing);
        selected_label_->SetVisible(choosing);
        find_->SetEnabled(idle || searching_here);
        find_->SetText(searching_here ? "#Competitive16_CancelSearch" : "#Competitive16_FindGame");
        accept_->SetVisible(ready_check);
        decline_->SetVisible(ready_check);
        region_->SetEnabled(idle);

        int selected = 0;

        // The selection is fixed while a search is running.
        for (MapTile* tile : tiles_)
        {
            tile->SetEnabled(idle);
            selected += tile->is_selected() ? 1 : 0;
        }

        if (selected != shown_selected_)
        {
            std::wstring text = std::to_wstring(selected) + L" / " + std::to_wstring(tiles_.size()) + L" " +
                                Text("Competitive16_Selected");

            shown_selected_ = selected;
            selected_label_->SetText(text.c_str());
        }

        if (client_.status() != shown_status_)
        {
            shown_status_ = client_.status();
            status_->SetText(shown_status_.c_str());
        }
    }
} // namespace competitive16
