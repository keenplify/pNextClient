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
        constexpr int kGroupGap = 12;
        constexpr int kOneRowMaps = 4;
        constexpr int kReviewColumnPercent = 16;
        constexpr int kMinReviewColumnWidth = 110;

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
        regular_label_ = new vgui2::Label(this, "RegularMaps", "#Competitive16_RegularMaps");
        review_label_ = new vgui2::Label(this, "ReviewMaps", "#Competitive16_ReviewMaps");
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
        y += kRowHeight;

        int bottom = tall - kMargin - kFindButtonHeight;
        int button_y = bottom + (kFindButtonHeight - kRowHeight) / 2;
        int grid_wide = std::max(right - kMargin, 1);
        int grid_y = y + kRowHeight;
        int grid_tall = std::max(bottom - kRowGap - grid_y, 1);
        int count = (int)tiles_.size();
        int regular_count = count - review_count_;

        // The launcher's rule: a pool of up to four maps is one row; a larger one puts the regular
        // maps in one row of tall cards and the maps for review in columns of up to three beside it.
        bool one_row = count <= kOneRowMaps;
        int review_columns = one_row || regular_count == 0 ? review_count_ : (review_count_ + 2) / 3;
        int review_rows = review_columns > 0 ? (review_count_ + review_columns - 1) / review_columns : 0;
        int review_wide = 0;

        if (review_count_ > 0 && regular_count > 0 && !one_row)
        {
            review_wide = std::max(grid_wide * kReviewColumnPercent * review_columns / 100,
                kMinReviewColumnWidth * review_columns);
            review_wide = std::min(review_wide, grid_wide / 2);
        }
        else if (review_count_ > 0 && regular_count == 0)
        {
            review_wide = grid_wide;
        }
        else if (review_count_ > 0)
        {
            review_wide = (grid_wide + kTileGap) * review_count_ / count - kTileGap;
        }

        int group_gap = review_wide > 0 && regular_count > 0 ? kGroupGap : 0;
        int regular_wide = grid_wide - review_wide - group_gap;
        int review_x = kMargin + regular_wide + group_gap;

        regular_label_->SetBounds(kMargin, y, kLabelWidth, kRowHeight);
        review_label_->SetBounds(review_x, y, kLabelWidth, kRowHeight);
        selected_label_->SetBounds(right - kLabelWidth, y, kLabelWidth, kRowHeight);

        for (int i = 0; i < regular_count; i++)
        {
            int left = kMargin + (regular_wide + kTileGap) * i / regular_count;
            int next = kMargin + (regular_wide + kTileGap) * (i + 1) / regular_count;

            tiles_[i]->SetBounds(left, grid_y, std::max(next - left - kTileGap, 1), grid_tall);
        }

        for (int i = 0; i < review_count_; i++)
        {
            int column = i % review_columns;
            int row = i / review_columns;
            int left = review_x + (review_wide + kTileGap) * column / review_columns;
            int next = review_x + (review_wide + kTileGap) * (column + 1) / review_columns;
            int top = grid_y + (grid_tall + kTileGap) * row / review_rows;
            int below = grid_y + (grid_tall + kTileGap) * (row + 1) / review_rows;

            tiles_[regular_count + i]->SetBounds(left, top, std::max(next - left - kTileGap, 1),
                std::max(below - top - kTileGap, 1));
        }

        int status_wide = std::max(grid_wide - kFindButtonWidth - kButtonWidth - 2 * kRowGap, 0);

        status_->SetBounds(kMargin, button_y, status_wide, kRowHeight);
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
        review_count_ = 0;

        if (mode_index_ < client_.modes().size())
        {
            const std::vector<QueueMap>& maps = client_.modes()[mode_index_].maps;

            // Like the launcher, a mode starts with its whole pool selected, the maps for review
            // listed after the regular ones.
            for (bool review : {false, true})
            {
                for (size_t i = 0; i < maps.size(); i++)
                {
                    if (maps[i].for_review == review)
                    {
                        std::string name = "Map" + std::to_string(i);

                        tiles_.push_back(new MapTile(this, name.c_str(), client_, maps[i]));
                    }
                }
            }
        }

        for (MapTile* tile : tiles_)
        {
            review_count_ += tile->for_review() ? 1 : 0;
        }

        regular_label_->SetVisible(review_count_ < (int)tiles_.size());
        review_label_->SetVisible(review_count_ > 0);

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
        // A search can be stopped from any mode's tab: one that the backend restored after a
        // reconnect belongs to no tab here.
        bool searching = phase == QueuePhase::Queued;
        bool ready_check =
            phase == QueuePhase::ReadyCheck && !client_.has_accepted() && !client_.launcher_handles_match();
        bool choosing = idle || phase == QueuePhase::Queued;

        find_->SetVisible(choosing);
        find_->SetEnabled(choosing);
        find_->SetText(searching ? "#Competitive16_CancelSearch" : "#Competitive16_FindGame");
        accept_->SetVisible(ready_check);
        decline_->SetVisible(ready_check);
        decline_->SetEnabled(client_.can_decline());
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
